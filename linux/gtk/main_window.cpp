// SPDX-License-Identifier: GPL-3.0-or-later
#include "main_window.h"

#include <gdk/gdkkeysyms.h>
#include <gdkmm/display.h>
#include <gdkmm/monitor.h>
#include <giomm/menu.h>
#include <glibmm/main.h>
#include <glibmm/markup.h>
#include <gtkmm/cssprovider.h>
#include <gtkmm/icontheme.h>
#include <gtkmm/image.h>

#include <algorithm>
#include <variant>

#include "ui_util.h"

namespace {

constexpr int kDefaultWidth = 960;
constexpr int kDefaultHeight = 640;
constexpr int kSidebarWidth = 220;
constexpr int kSidebarMinWidth = 140;
// Below this the window's width goes to the chat, the conversations to a
// button and the view names to icons; back above kWideWidth, so that a drag
// across neither flickers. Both above the wide header bar's least width.
constexpr int kNarrowWidth = 640;
constexpr int kWideWidth = 680;
constexpr unsigned kNoticeSeconds = 6;   // how long a note that went well stays

constexpr char kTitle[] = "Camillia for MeshCore";

}  // namespace

// A conversation in the sidebar: a channel, or a contact, its initials on a
// chip in its colour. Bold, with a count, while it has new messages.
class ConversationRow : public Gtk::ListBoxRow {
public:
    explicit ConversationRow(const corehost::ConversationId &id) : conv(id) {
        get_style_context()->add_class("cam-conv-row");
        if (conv.direct) {
            m_mark.set_from_icon_name("starred-symbolic", Gtk::ICON_SIZE_MENU);
            m_mark.set_tooltip_text("Favorite");
        } else {
            m_mark.set_from_icon_name("network-offline-symbolic", Gtk::ICON_SIZE_MENU);
            m_mark.set_tooltip_text("Not connected");
        }
        m_name.set_xalign(0.0f);
        m_name.set_ellipsize(Pango::ELLIPSIZE_END);
        m_mark.get_style_context()->add_class("cam-dim");
        m_mark.set_no_show_all(true);
        m_badge.get_style_context()->add_class("cam-badge");
        m_badge.set_valign(Gtk::ALIGN_CENTER);
        m_badge.set_no_show_all(true);
        m_box.pack_start(m_name, true, true);
        m_box.pack_start(m_mark, false, false);
        m_box.pack_start(m_badge, false, false);
        add(m_box);
    }

    void setChannel(const corehost::ChannelInfo &c, int order) {
        rank = order;
        global = c.global;
        if (!m_lead) {
            m_lead = std::make_unique<Gtk::Label>(c.global ? "\u25CE" : "#");
            m_lead->get_style_context()->add_class("cam-hash");
            placeLead();
        }
        // "#name" is a hashtag channel's own name; the mark says as much.
        title = c.name;
        shown = !c.global && c.name.size() > 1 && c.name[0] == '#' ? c.name.substr(1) : c.name;
        if (c.global) set_tooltip_text("Over the internet, shared with Camillia for Meshtastic");
        showState(c.unread, c.global && !c.connected);
    }

    void setDirect(const corehost::DirectInfo &d, int order) {
        rank = order;
        if (!m_lead || d.name != title) {
            if (m_lead) m_box.remove(*m_lead);
            m_lead.reset(ui::makeChip(d.id, d.name));
            placeLead();
        }
        title = shown = d.name;
        set_tooltip_text(ui::validUtf8(title + "\n" + (d.type == corehost::NodeType::Unknown
                                                           ? "No longer a contact" : ui::typeName(d.type))));
        showState(d.unread, d.favorite);
    }

    const corehost::ConversationId conv;
    std::string title;      // what it is called
    int         rank = 0;   // its place in its section
    bool        global = false;

private:
    void placeLead() {
        m_lead->set_valign(Gtk::ALIGN_CENTER);
        m_box.pack_start(*m_lead, false, false);
        m_box.reorder_child(*m_lead, 0);
        m_lead->show();
    }

    void showState(int unread, bool mark) {
        const Glib::ustring name = ui::validUtf8(shown);
        if (unread > 0) m_name.set_markup("<b>" + Glib::Markup::escape_text(name) + "</b>");
        else m_name.set_text(name);
        m_mark.set_visible(mark);
        m_badge.set_text(unread > 99 ? "99+" : std::to_string(unread));
        m_badge.set_visible(unread > 0);
    }

    std::string shown;
    Gtk::Box    m_box{Gtk::ORIENTATION_HORIZONTAL, 6};
    std::unique_ptr<Gtk::Label> m_lead;   // "#", or the contact's chip
    Gtk::Label  m_name;
    Gtk::Image  m_mark;    // a favourite, or Global not connected
    Gtk::Label  m_badge;
};

MainWindow::MainWindow() {
    set_title(kTitle);
    m_header.set_show_close_button(true);
    m_header.set_title(kTitle);
    set_titlebar(m_header);

    m_spinner.set_size_request(32, 32);
    m_spinner.start();
    m_bootTitle.set_text("Starting Camillia");
    m_bootTitle.get_style_context()->add_class("cam-boot-title");
    m_bootStep.get_style_context()->add_class("cam-dim");
    m_boot.set_halign(Gtk::ALIGN_CENTER);
    m_boot.set_valign(Gtk::ALIGN_CENTER);
    m_boot.pack_start(m_spinner, false, false);
    m_boot.pack_start(m_bootTitle, false, false);
    m_boot.pack_start(m_bootStep, false, false);

    m_sidebar.set_selection_mode(Gtk::SELECTION_BROWSE);
    // Channels first, then the conversations with contacts, each in the core's
    // order.
    m_sidebar.set_sort_func([](Gtk::ListBoxRow *a, Gtk::ListBoxRow *b) {
        const auto *ra = dynamic_cast<ConversationRow *>(a);
        const auto *rb = dynamic_cast<ConversationRow *>(b);
        if (!ra || !rb) return 0;
        if (ra->conv.direct != rb->conv.direct) return ra->conv.direct ? 1 : -1;
        return ra->rank < rb->rank ? -1 : ra->rank > rb->rank ? 1 : 0;
    });
    m_sidebar.set_header_func([](Gtk::ListBoxRow *row, Gtk::ListBoxRow *before) {
        const auto *r = dynamic_cast<ConversationRow *>(row);
        const auto *b = dynamic_cast<ConversationRow *>(before);
        if (!r) return;
        if (b && b->conv.direct == r->conv.direct) {
            if (row->get_header()) gtk_list_box_row_set_header(row->gobj(), nullptr);
            return;
        }
        const Glib::ustring text = r->conv.direct ? "Contacts" : "Channels";
        if (const auto *now = dynamic_cast<Gtk::Label *>(row->get_header()); now && now->get_text() == text) return;
        auto *title = Gtk::manage(new Gtk::Label(text));
        title->set_xalign(0.0f);
        title->get_style_context()->add_class("cam-section");
        title->show();
        row->set_header(*title);
    });
    m_sidebar.signal_row_selected().connect([this](Gtk::ListBoxRow *row) {
        auto *conv = dynamic_cast<ConversationRow *>(row);
        if (m_updatingSidebar || !conv) return;
        selectConversation(conv->conv, conv->title);
    });
    // A click or Enter, not the arrow keys, which leave the focus to go on.
    m_sidebar.signal_row_activated().connect([this](Gtk::ListBoxRow *) {
        if (m_narrow) {
            m_sidePopover.popdown();
            m_views.set_visible_child(m_paned);
        }
        m_chat.focusComposer();
    });
    // In the narrow window's popover a click picks the row but need not
    // activate it: on to the chat either way, once the list has picked it.
    m_sideClick = Gtk::GestureMultiPress::create(m_sidebar);
    m_sideClick->set_button(GDK_BUTTON_PRIMARY);
    m_sideClick->set_propagation_phase(Gtk::PHASE_CAPTURE);
    m_sideClick->signal_released().connect([this](int, double, double y) {
        if (!m_narrow || !dynamic_cast<ConversationRow *>(m_sidebar.get_row_at_y((int)y))) return;
        Glib::signal_idle().connect_once([this] {
            if (!m_narrow || !m_sidebar.get_selected_row()) return;
            m_sidePopover.popdown();
            m_views.set_visible_child(m_paned);
            m_chat.focusComposer();
        });
    });
    m_sideScroll.set_policy(Gtk::POLICY_NEVER, Gtk::POLICY_AUTOMATIC);
    m_sideScroll.set_size_request(kSidebarMinWidth, -1);
    m_sideScroll.get_style_context()->add_class("sidebar");
    m_sideScroll.get_style_context()->add_class("cam-sidebar");
    m_sideScroll.add(m_sidebar);

    m_paned.pack1(m_sideScroll, false, false);
    m_paned.pack2(m_chat, true, false);
    m_paned.set_position(kSidebarWidth);

    m_views.add(m_home, "home", "Home");
    m_views.add(m_paned, "chats", "Chats");
    m_views.add(m_nodes, "contacts", "Contacts");
    m_views.property_visible_child().signal_changed().connect(sigc::mem_fun(*this, &MainWindow::viewChanged));
    m_home.signal_conversation().connect(sigc::mem_fun(*this, &MainWindow::showConversation));
    m_home.signal_contacts().connect([this] { m_views.set_visible_child(m_nodes); });
    m_home.signal_tool().connect(sigc::mem_fun(*this, &MainWindow::showTools));
    m_nodes.signal_message().connect([this](uint64_t node) {
        corehost::openDirect(node);
        showConversation({true, node});
    });
    m_nodes.signal_server().connect(sigc::mem_fun(*this, &MainWindow::showServer));
    m_nodes.signal_locate().connect(
        [this](uint64_t node, const std::string &name) { mapWindow().locate(node, name); });

    // The conversations, while the window is too narrow to show them.
    m_sideButton.set_label("#");
    m_sideButton.get_style_context()->add_class("cam-hash-button");
    m_sideButton.set_size_request(36, -1);   // the icon buttons' width
    m_sideButton.set_tooltip_text("Conversations");
    m_sideButton.set_popover(m_sidePopover);
    m_sideButton.set_no_show_all(true);   // once the core runs, and only while narrow
    m_sidePopover.set_border_width(0);
    m_header.pack_start(m_sideButton);
    m_switcher.set_stack(m_views);
    // Each view its own rounded button, not one linked bar.
    m_switcher.get_style_context()->remove_class("linked");
    m_switcher.set_spacing(6);
    m_switcher.set_no_show_all(true);   // once the core runs
    m_header.pack_start(m_switcher);
    signal_size_allocate().connect([this](Gtk::Allocation &a) {
        const bool narrow = m_narrow ? a.get_width() < kWideWidth : a.get_width() < kNarrowWidth;
        if (narrow == m_narrow || m_narrowPending) return;
        // Not while GTK is sizing the window.
        m_narrowPending = true;
        Glib::signal_idle().connect_once([this] {
            m_narrowPending = false;
            const int width = get_allocated_width();
            setNarrow(m_narrow ? width < kWideWidth : width < kNarrowWidth);
        });
    });

    auto menu = Gio::Menu::create();
    // What sends, then what opens a window.
    auto send = Gio::Menu::create();
    send->append("_Advert Nearby", "win.advert-near");
    send->append("_Flood Advert", "win.advert-flood");
    menu->append_section(send);
    auto tools = Gio::Menu::create();
    tools->append("_Live", "win.live");
    tools->append("_Signal", "win.signal");
    tools->append("Channel _Use", "win.channel-use");
    tools->append("_Discovery", "win.discovery");
    tools->append("_Node Map", "win.node-map");
    menu->append_section(tools);
    auto prefs = Gio::Menu::create();
    prefs->append("_Preferences", "win.preferences");
    menu->append_section(prefs);
    m_menuButton.set_menu_model(menu);
    m_menuButton.set_image_from_icon_name("open-menu-symbolic", Gtk::ICON_SIZE_BUTTON);
    m_menuButton.set_tooltip_text("Menu");
    m_menuButton.set_no_show_all(true);   // once the core runs
    m_header.pack_end(m_menuButton);
    const auto action = [this](const char *name, sigc::slot<void> run) {
        auto a = add_action(name, std::move(run));
        a->set_enabled(false);
        m_meshActions.push_back(a);
    };
    action("advert-near", [] { corehost::sendAdvert(false); });
    action("advert-flood", [] { corehost::sendAdvert(true); });
    action("live", [this] { showTools("live"); });
    action("signal", [this] { showTools("signal"); });
    action("channel-use", [this] { showTools("channel"); });
    action("discovery", [this] { showTools("discovery"); });
    action("node-map", [this] { mapWindow().showAll(); });
    m_prefsAction = add_action("preferences", sigc::mem_fun(*this, &MainWindow::showPreferences));
    m_prefsAction->set_enabled(false);

    m_notice.set_show_close_button(true);
    m_noticeText.set_xalign(0.0f);
    m_noticeText.set_line_wrap(true);
    m_noticeText.show();
    if (auto *area = dynamic_cast<Gtk::Container *>(m_notice.get_content_area())) area->add(m_noticeText);
    m_notice.signal_response().connect([this](int) { m_notice.hide(); });
    m_notice.set_no_show_all(true);
    m_main.pack_start(m_notice, false, false);
    m_main.pack_start(m_views, true, true);

    m_stack.set_transition_type(Gtk::STACK_TRANSITION_TYPE_CROSSFADE);
    m_stack.add(m_boot, "boot");
    m_stack.add(m_main, "main");
    add(m_stack);

    // Not active: what comes is not being read, so it stays new and asks for
    // attention.
    property_is_active().signal_changed().connect([this] {
        if (is_active()) set_urgency_hint(false);
        sendView();
    });
    // Hidden only on quitting: the rest close with it, Preferences so a typed
    // change is made, as closing it makes it.
    signal_hide().connect([this] {
        if (m_prefs) m_prefs->hide();
        if (m_tools) m_tools->hide();
        if (m_map) m_map->hide();
        if (m_server) m_server->hide();
        if (m_approval) m_approval->hide();
    });
    // Before the widgets: Ctrl+1 from the composer too.
    signal_key_press_event().connect(sigc::mem_fun(*this, &MainWindow::onKey), false);

    int width = kDefaultWidth, height = kDefaultHeight;
    if (auto display = Gdk::Display::get_default()) {
        auto monitor = display->get_primary_monitor();
        if (!monitor && display->get_n_monitors() > 0) monitor = display->get_monitor(0);
        if (monitor) {
            Gdk::Rectangle area;
            monitor->get_workarea(area);
            // The default size is the content's: the header bar comes on top.
            // A hidden widget measures nothing, so it is shown first.
            int headerMin = 0, headerNat = 0;
            m_header.show();
            m_header.get_preferred_height(headerMin, headerNat);
            width = std::min(width, area.get_width() * 9 / 10);
            height = std::min(height, area.get_height() * 9 / 10 - headerNat);
        }
    }
    set_default_size(width, height);
    show_all_children();
}

MainWindow::~MainWindow() {
    m_noticeTimer.disconnect();
    m_rows.clear();
}

void MainWindow::apply(const corehost::CoreEvent &ev) {
    if (const auto *b = std::get_if<corehost::BootStep>(&ev)) {
        m_bootStep.set_text(ui::validUtf8(b->text));
    } else if (const auto *s = std::get_if<corehost::Started>(&ev)) {
        m_started = true;
        m_self = s->self;
        m_radioReady = s->radioReady;
        m_chat.setRadioReady(m_radioReady);
        showSubtitle();
        m_spinner.stop();
        for (auto &a : m_meshActions) a->set_enabled(m_radioReady);
        m_switcher.show();
        m_menuButton.show();
        m_sideButton.set_visible(m_narrow);
        // Home first, as the LVGL apps start on it.
        m_views.set_visible_child(m_home);
        m_stack.set_visible_child(m_main);
        if (!m_radioReady) {
            showNotice("The radio did not start. Check that the Cap LoRa-1262 is fitted and that no other program is "
                       "using it, then start Camillia again.", true);
        }
    } else if (const auto *c = std::get_if<corehost::ChannelsChanged>(&ev)) {
        m_channels = c->channels;
        m_home.setChannels(m_channels);
        m_notifier.setChannels(m_channels);
        syncSidebar();
        showAttention();
    } else if (const auto *d = std::get_if<corehost::DirectsChanged>(&ev)) {
        m_directs = d->directs;
        m_home.setDirects(m_directs);
        m_notifier.setDirects(m_directs);
        syncSidebar();
        showAttention();
    } else if (const auto *h = std::get_if<corehost::ChatHistory>(&ev)) {
        m_chat.setHistory(*h, is_active() && chatsShown());
    } else if (const auto *r = std::get_if<corehost::SendResult>(&ev)) {
        m_chat.setSendResult(*r);
    } else if (const auto *t = std::get_if<corehost::TextReceived>(&ev)) {
        if (!is_active()) {
            set_urgency_hint(true);
            m_notifier.add(*t);
        }
    } else if (const auto *l = std::get_if<corehost::NodesChanged>(&ev)) {
        m_lastNodes = *l;
        m_nodes.setNodes(m_lastNodes);
        if (m_map) m_map->setNodes(m_lastNodes);
        if (m_started) showSubtitle();
    } else if (const auto *s = std::get_if<corehost::ServerState>(&ev)) {
        if (m_server) m_server->setState(*s);
    } else if (const auto *n = std::get_if<corehost::Notice>(&ev)) {
        showNotice(n->text, n->error);
    } else if (const auto *c = std::get_if<corehost::SettingsChanged>(&ev)) {
        m_settings = c->settings;
        m_prefsAction->set_enabled(true);
        if (m_prefs) m_prefs->setSettings(m_settings);
    } else if (const auto *r = std::get_if<corehost::SettingResult>(&ev)) {
        if (m_prefs) m_prefs->showResult(*r);
    } else if (const auto *c = std::get_if<corehost::ChannelSettingsChanged>(&ev)) {
        m_channelSettings = *c;
        if (m_prefs) m_prefs->setChannels(m_channelSettings);
    } else if (const auto *r = std::get_if<corehost::ChannelResult>(&ev)) {
        if (m_prefs) m_prefs->showChannelResult(*r);
    } else if (const auto *t = std::get_if<corehost::MapTile>(&ev)) {
        if (m_map) m_map->setTile(*t);
    } else if (const auto *t = std::get_if<corehost::ThemeChanged>(&ev)) {
        ui::applyTheme(*t);
    } else if (const auto *w = std::get_if<corehost::WebApproval>(&ev)) {
        showApproval(w->ip);
    } else if (const auto *h = std::get_if<corehost::HomeState>(&ev)) {
        m_home.setState(*h);
        if (h->name != m_self && !h->name.empty()) {
            m_self = h->name;
            if (m_started) showSubtitle();
        }
    } else if (const auto *t = std::get_if<corehost::ToolsState>(&ev)) {
        if (m_tools) m_tools->setState(*t);
    }
}

void MainWindow::setNarrow(bool narrow) {
    if (narrow == m_narrow) return;
    m_narrow = narrow;
    if (narrow) {
        m_sidePosition = m_paned.get_position();
        m_paned.remove(m_sideScroll);
        m_sideScroll.set_size_request(260, 360);
        m_sidePopover.add(m_sideScroll);
        m_sideScroll.show();
    } else {
        m_sidePopover.popdown();
        m_sidePopover.remove();
        m_sideScroll.set_size_request(kSidebarMinWidth, -1);
        m_paned.pack1(m_sideScroll, false, false);
        m_paned.set_position(m_sidePosition);
        m_sideScroll.show();
    }
    m_sideButton.set_visible(narrow && m_started);
    m_nodes.setNarrow(narrow);
    // The first the icon theme has of each; none, and the view keeps its name.
    const auto icon = [](std::initializer_list<const char *> names) -> const char * {
        auto theme = Gtk::IconTheme::get_default();
        for (const char *name : names)
            if (theme && theme->has_icon(name)) return name;
        return nullptr;
    };
    const std::pair<Gtk::Widget *, const char *> views[] = {
        {&m_home, narrow ? icon({"go-home-symbolic", "user-home-symbolic"}) : nullptr},
        {&m_paned, narrow ? icon({"user-available-symbolic", "mail-unread-symbolic"}) : nullptr},
        {&m_nodes, narrow ? icon({"avatar-default-symbolic", "system-users-symbolic"}) : nullptr},
    };
    for (const auto &[view, name] : views)
        gtk_container_child_set(GTK_CONTAINER(m_views.gobj()), view->gobj(), "icon-name", name, nullptr);
}

void MainWindow::showNotice(const std::string &text, bool error) {
    m_noticeTimer.disconnect();
    m_noticeText.set_text(ui::validUtf8(text));
    m_notice.set_message_type(error ? Gtk::MESSAGE_ERROR : Gtk::MESSAGE_INFO);
    m_notice.show();
    if (error) return;
    m_noticeTimer = Glib::signal_timeout().connect_seconds(
        [this] {
            m_notice.hide();
            return false;
        },
        kNoticeSeconds);
}

void MainWindow::showPreferences() {
    if (!m_prefs) {
        m_prefs = std::make_unique<PrefsWindow>(*this);
        // In the app, so the app's shortcuts (Ctrl+Q) work there. Not
        // add_window(), which takes a window out again when it is hidden.
        m_prefs->set_application(get_application());
        m_prefs->setSettings(m_settings);
        m_prefs->setChannels(m_channelSettings);
    }
    m_prefs->present();
}

void MainWindow::showTools(const std::string &page) {
    if (!m_tools) {
        m_tools = std::make_unique<ToolsWindow>(*this);
        m_tools->set_application(get_application());
    }
    m_tools->open(page);
}

// One window for both, as the device has one map screen, kept told of the
// nodes once made.
MapWindow &MainWindow::mapWindow() {
    if (!m_map) {
        m_map = std::make_unique<MapWindow>(*this);
        m_map->set_application(get_application());
        m_map->setNodes(m_lastNodes);
    }
    return *m_map;
}

void MainWindow::showServer(uint64_t node) {
    std::string name;
    for (const auto &n : m_lastNodes.nodes)
        if (n.id == node) name = n.name;
    if (!m_server) {
        m_server = std::make_unique<ServerWindow>(*this);
        m_server->set_application(get_application());
    }
    m_server->open(node, name);
}

// A browser waits until it is allowed here, as on the device's screen.
void MainWindow::showApproval(const std::string &ip) {
    if (m_approval) m_approval->hide();
    if (ip.empty()) return;
    m_approval = std::make_unique<Gtk::MessageDialog>(*this, ui::validUtf8("Allow " + ip + " to use web config?"), false,
                                                      Gtk::MESSAGE_QUESTION, Gtk::BUTTONS_NONE, false);
    m_approval->set_title("Web Config");
    m_approval->set_secondary_text("Its browser can then read the messages and change the settings. Allow it only if it "
                                   "is yours.");
    m_approval->add_button("_Deny", Gtk::RESPONSE_REJECT);
    m_approval->add_button("Allow _Once", Gtk::RESPONSE_OK);
    m_approval->add_button("Al_ways Allow", Gtk::RESPONSE_YES);
    m_approval->set_default_response(Gtk::RESPONSE_REJECT);
    m_approval->signal_response().connect([this](int response) {
        m_approval->hide();
        corehost::decideWeb(response == Gtk::RESPONSE_OK    ? corehost::WebDecision::Allow
                            : response == Gtk::RESPONSE_YES ? corehost::WebDecision::Always
                                                            : corehost::WebDecision::Deny);
    });
    if (!is_active()) set_urgency_hint(true);
    m_approval->present();
}

bool MainWindow::chatsShown() {
    return m_views.get_visible_child() == &m_paned;
}

void MainWindow::viewChanged() {
    Gtk::Widget *view = m_views.get_visible_child();
    showTitle();
    // The conversation, out of sight, counts what comes unread.
    sendView();
    if (view == &m_paned && !m_chatsSeen) {
        m_chatsSeen = true;
        m_chat.focusComposer();
    } else if (view == &m_nodes && !m_nodesSeen) {
        m_nodesSeen = true;
        m_nodes.focusTable();   // not the search, which is first in line
    }
}

void MainWindow::sendView() {
    if (!m_haveConv) return;
    const bool reading = is_active() && chatsShown();
    corehost::setView(m_conv, reading);
    if (reading) m_notifier.read(m_conv);
}

void MainWindow::showTitle() {
    if (m_views.get_visible_child() == &m_home) m_header.set_title(kTitle);
    else if (!chatsShown()) m_header.set_title("Contacts");
    else m_header.set_title(m_haveConv ? ui::validUtf8(m_convTitle) : Glib::ustring(kTitle));
}

// The Chats button's dot, which shows while another view is: a message not
// read yet.
void MainWindow::showAttention() {
    bool unread = false;
    for (const auto &c : m_channels) unread = unread || c.unread > 0;
    for (const auto &d : m_directs) unread = unread || d.unread > 0;
    gtk_container_child_set(GTK_CONTAINER(m_views.gobj()), GTK_WIDGET(m_paned.gobj()), "needs-attention",
                            (gboolean)unread, nullptr);
}

bool MainWindow::onKey(GdkEventKey *e) {
    if (!m_started || (e->state & gtk_accelerator_get_default_mod_mask()) != GDK_CONTROL_MASK) return false;
    switch (e->keyval) {
    case GDK_KEY_1:
    case GDK_KEY_KP_1:
        m_views.set_visible_child(m_home);
        return true;
    case GDK_KEY_2:
    case GDK_KEY_KP_2:
        m_views.set_visible_child(m_paned);
        return true;
    case GDK_KEY_3:
    case GDK_KEY_KP_3:
        m_views.set_visible_child(m_nodes);
        return true;
    case GDK_KEY_f:
    case GDK_KEY_F:
        if (m_views.get_visible_child() != &m_nodes) return false;
        m_nodes.focusSearch();
        return true;
    default:
        return false;
    }
}

void MainWindow::showSubtitle() {
    std::string text = m_self;
    if (m_radioReady) {
        const auto contacts = std::count_if(m_lastNodes.nodes.begin(), m_lastNodes.nodes.end(),
                                            [](const corehost::NodeInfo &n) { return n.contact; });
        text += " \u00b7 " + std::to_string(contacts) + (contacts == 1 ? " contact" : " contacts");
    } else {
        text = "The radio did not start";
    }
    m_header.set_subtitle(ui::validUtf8(text));
}

void MainWindow::syncSidebar() {
    m_updatingSidebar = true;
    std::vector<ConversationRow *> listed;
    auto rowFor = [this, &listed](const corehost::ConversationId &id, const auto &set) {
        for (auto &row : m_rows) {
            if (row->conv == id) {
                set(*row);
                listed.push_back(row.get());
                return;
            }
        }
        auto row = std::make_unique<ConversationRow>(id);
        set(*row);   // before it is sorted in
        row->show_all();
        m_sidebar.add(*row);
        listed.push_back(row.get());
        m_rows.push_back(std::move(row));
    };
    for (size_t i = 0; i < m_channels.size(); i++) {
        const corehost::ChannelInfo &c = m_channels[i];
        rowFor({false, (uint64_t)c.index}, [&c, i](ConversationRow &r) { r.setChannel(c, (int)i); });
    }
    for (size_t i = 0; i < m_directs.size(); i++) {
        const corehost::DirectInfo &d = m_directs[i];
        rowFor({true, d.id}, [&d, i](ConversationRow &r) { r.setDirect(d, (int)i); });
    }
    for (auto it = m_rows.begin(); it != m_rows.end();) {
        if (std::find(listed.begin(), listed.end(), it->get()) == listed.end()) {
            m_sidebar.remove(**it);
            it = m_rows.erase(it);
        } else {
            ++it;
        }
    }
    m_sidebar.invalidate_sort();
    m_sidebar.invalidate_headers();
    m_updatingSidebar = false;

    if (m_wantConv) {
        const corehost::ConversationId want = m_wanted;
        for (const auto &row : m_rows) {
            if (row->conv != want) continue;
            showConversation(want);
            return;
        }
    }
    // The one shown, under a new name or gone; at the start, the first that
    // stays on the mesh.
    for (const auto &row : m_rows) {
        if (!m_haveConv || row->conv != m_conv) continue;
        if (row->title != m_convTitle) selectConversation(row->conv, row->title);
        return;
    }
    ConversationRow *first = nullptr;
    for (const auto &row : m_rows) {
        if (!row->conv.direct && (!first || first->global || (!row->global && row->rank < first->rank))) first = row.get();
    }
    if (!first) return;
    if (m_sidebar.get_selected_row() == first) selectConversation(first->conv, first->title);
    else m_sidebar.select_row(*first);
}

void MainWindow::selectConversation(const corehost::ConversationId &conv, const std::string &name) {
    bool global = false;
    for (const auto &c : m_channels) global = global || (!conv.direct && c.global && (uint64_t)c.index == conv.id);
    m_wantConv = false;
    m_conv = conv;
    m_haveConv = true;
    m_convTitle = name;
    m_chat.showConversation(conv, name, global);
    showTitle();
    sendView();
}

// Listed or not: one just opened from Contacts is on its way.
void MainWindow::showConversation(const corehost::ConversationId &conv) {
    m_views.set_visible_child(m_paned);
    for (const auto &row : m_rows) {
        if (row->conv != conv) continue;
        m_wantConv = false;
        if (m_sidebar.get_selected_row() == row.get()) selectConversation(row->conv, row->title);
        else m_sidebar.select_row(*row);
        m_chat.focusComposer();
        return;
    }
    m_wantConv = true;
    m_wanted = conv;
}

void MainWindow::openConversation(const corehost::ConversationId &conv) {
    present();
    if (m_started) showConversation(conv);
}

void MainWindow::withdrawNotifications() {
    m_notifier.withdrawAll();
}
