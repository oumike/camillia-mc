// SPDX-License-Identifier: GPL-3.0-or-later
#include "home_view.h"

#include <glibmm/markup.h>

#include "ui_util.h"

namespace {

constexpr size_t kUnreadRows = 6;

std::string esc(const std::string &s) {
    return Glib::Markup::escape_text(ui::validUtf8(s)).raw();
}

std::string line(const char *what, const std::string &value, const char *color = nullptr) {
    std::string v = esc(value);
    if (color) v = std::string("<span foreground=\"") + color + "\">" + v + "</span>";
    return std::string("<span alpha=\"60%\">") + what + "</span>  " + v;
}

std::string percent(float v) {
    if (v < 0) return "measuring";
    char buf[16];
    snprintf(buf, sizeof buf, "%.1f%%", (double)v);
    return buf;
}

constexpr char kGood[] = "#2ec27e";
constexpr char kBad[] = "#e5534b";

}  // namespace

HomeView::HomeView() {
    set_policy(Gtk::POLICY_NEVER, Gtk::POLICY_AUTOMATIC);
    m_page.get_style_context()->add_class("cam-home");
    m_name.get_style_context()->add_class("cam-home-wordmark");
    m_key.get_style_context()->add_class("cam-dim");
    m_key.set_selectable(true);
    m_key.set_can_focus(false);
    m_key.set_ellipsize(Pango::ELLIPSIZE_END);
    m_key.set_tooltip_text("This node's public key");
    for (Gtk::Label *l : {&m_name, &m_key, &m_radio, &m_mesh, &m_links}) l->set_xalign(0.0f);
    m_name.set_ellipsize(Pango::ELLIPSIZE_END);
    m_page.pack_start(m_name, false, false);
    m_page.pack_start(m_key, false, false);
    m_cards.set_selection_mode(Gtk::SELECTION_NONE);
    m_cards.set_homogeneous(true);
    m_cards.set_min_children_per_line(1);
    m_cards.set_max_children_per_line(2);
    m_cards.set_row_spacing(10);
    m_cards.set_column_spacing(10);
    m_page.pack_start(m_cards, false, false);

    Gtk::Box &news = card("New messages");
    news.pack_start(m_unread, true, true);

    Gtk::Box &mesh = card("Mesh");
    mesh.pack_start(m_mesh, true, true);
    m_contacts.set_label("Contacts");
    m_contacts.signal_clicked().connect([this] { m_contactsSignal.emit(); });
    m_live.set_label("Live");
    m_live.set_tooltip_text("The packets the radio hears");
    m_live.signal_clicked().connect([this] { m_tool.emit("live"); });
    auto *meshButtons = Gtk::manage(new Gtk::Box(Gtk::ORIENTATION_HORIZONTAL, 6));
    meshButtons->pack_start(m_contacts, false, false);
    meshButtons->pack_start(m_live, false, false);
    mesh.pack_start(*meshButtons, false, false);

    Gtk::Box &radio = card("Radio");
    radio.pack_start(m_radio, true, true);
    m_near.set_label("Advert Nearby");
    m_near.set_tooltip_text("Tell the nodes in direct range about this one");
    m_near.signal_clicked().connect([] { corehost::sendAdvert(false); });
    m_flood.set_label("Flood Advert");
    m_flood.set_tooltip_text("Tell the whole mesh, through its repeaters");
    m_flood.signal_clicked().connect([] { corehost::sendAdvert(true); });
    auto *adverts = Gtk::manage(new Gtk::Box(Gtk::ORIENTATION_HORIZONTAL, 6));
    adverts->pack_start(m_near, false, false);
    adverts->pack_start(m_flood, false, false);
    radio.pack_start(*adverts, false, false);

    card("Connections").pack_start(m_links, true, true);
    for (Gtk::Label *l : {&m_radio, &m_mesh, &m_links}) {
        l->set_line_wrap(true);
        l->set_yalign(0.0f);
    }
    add(m_page);
    showUnread();
}

Gtk::Box &HomeView::card(const char *title) {
    auto *box = Gtk::manage(new Gtk::Box(Gtk::ORIENTATION_VERTICAL, 8));
    box->get_style_context()->add_class("cam-home-card");
    auto *heading = Gtk::manage(new Gtk::Label(title));
    heading->set_xalign(0.0f);
    heading->get_style_context()->add_class("cam-home-heading");
    box->pack_start(*heading, false, false);
    m_cards.add(*box);
    box->get_parent()->set_can_focus(false);
    return *box;
}

void HomeView::setState(const corehost::HomeState &h) {
    m_name.set_text(ui::validUtf8(h.name.empty() ? "Camillia for MeshCore" : h.name));
    if (m_key.get_text() != h.key) m_key.set_text(h.key);
    m_radio.set_markup(h.radioReady ? line("Preset", h.preset) + "\n" + line("Settings", h.radio)
                                    : line("Radio", "did not start", kBad));
    m_near.set_sensitive(h.radioReady);
    m_flood.set_sensitive(h.radioReady);
    m_mesh.set_markup(line("Contacts", std::to_string(h.contacts)) + "\n" +
                      line("Repeaters", std::to_string(h.repeaters)) + "\n" +
                      line("Channel use", percent(h.chUtil)) + "\n" + line("Airtime sent", percent(h.airTx)));
    m_links.set_markup(
        line("Network", h.network ? "connected" : "not connected", h.network ? kGood : nullptr) + "\n" +
        (!h.globalOn         ? line("Global", "off")
         : h.globalConnected ? line("Global", "connected", kGood)
                             : line("Global", "not connected", kBad)) + "\n" +
        line("GPS", h.gps) + "\n" + line("Location", h.sharing ? "shared in adverts" : "not shared") + "\n" +
        line("Web config", h.webConfig.empty() ? "off" : h.webConfig) + "\n" + line("Version", h.version));
}

void HomeView::setChannels(const std::vector<corehost::ChannelInfo> &c) {
    m_channels = c;
    showUnread();
}

void HomeView::setDirects(const std::vector<corehost::DirectInfo> &d) {
    m_directs = d;
    showUnread();
}

void HomeView::showUnread() {
    for (Gtk::Widget *w : m_unread.get_children()) m_unread.remove(*w);
    size_t shown = 0, more = 0;
    const auto row = [&](corehost::ConversationId conv, const std::string &name, int unread) {
        if (unread <= 0) return;
        if (shown == kUnreadRows) {
            more++;
            return;
        }
        shown++;
        auto *button = Gtk::manage(new Gtk::Button);
        auto *text = Gtk::manage(new Gtk::Label);
        text->set_markup("<b>" + esc(name) + "</b>  " + std::to_string(unread) + " new");
        text->set_xalign(0.0f);
        text->set_ellipsize(Pango::ELLIPSIZE_END);
        button->add(*text);
        button->signal_clicked().connect([this, conv] { m_conversation.emit(conv); });
        m_unread.pack_start(*button, false, false);
    };
    for (const auto &d : m_directs) row({true, d.id}, d.name, d.unread);
    for (const auto &c : m_channels) row({false, (uint64_t)c.index}, c.name, c.unread);
    if (!shown || more) {
        auto *note = Gtk::manage(new Gtk::Label(shown ? std::to_string(more) + " more in Chats" : "You are up to date."));
        note->set_xalign(0.0f);
        note->get_style_context()->add_class("cam-dim");
        m_unread.pack_start(*note, false, false);
    }
    m_unread.show_all();
}
