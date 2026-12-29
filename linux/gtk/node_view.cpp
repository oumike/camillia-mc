// SPDX-License-Identifier: GPL-3.0-or-later
#include "node_view.h"

#include <glibmm/main.h>

#include <algorithm>
#include <unordered_map>

#include "ui_util.h"

namespace {

using corehost::NodeInfo;
using corehost::NodeType;

enum Show { kAll, kFavorites, kChat, kRepeaters, kRooms, kSensors, kHeardOnly };
constexpr int    kPaneWidth = 300;
constexpr double kFar = 1e12;   // sorts the nodes with no distance last

bool isServer(const NodeInfo &n) { return n.type == NodeType::Repeater || n.type == NodeType::Room; }

void setShown(Gtk::Widget &w, bool on) { w.set_visible(on); }

}  // namespace

NodeView::NodeView() : Gtk::Box(Gtk::ORIENTATION_VERTICAL) {
    m_bar.get_style_context()->add_class("cam-nodes-bar");
    m_search.set_placeholder_text("Name or key");
    m_search.set_hexpand(true);
    for (const char *s : {"All", "Favorites", "Chat", "Repeaters", "Rooms", "Sensors", "Not added"}) m_show.append(s);
    m_show.set_active(kAll);
    m_count.get_style_context()->add_class("cam-dim");
    m_bar.pack_start(m_search, true, true);
    m_bar.pack_start(m_show, false, false);
    m_bar.pack_start(m_count, false, false);
    pack_start(m_bar, false, false);

    m_store = Gtk::ListStore::create(m_col);
    m_filter = Gtk::TreeModelFilter::create(m_store);
    m_filter->set_visible_func(sigc::mem_fun(*this, &NodeView::wanted));
    m_sort = Gtk::TreeModelSort::create(m_filter);
    m_sort->set_sort_column(m_col.heard, Gtk::SORT_DESCENDING);
    m_sort->set_sort_func(m_col.name, [this](const Gtk::TreeModel::iterator &a, const Gtk::TreeModel::iterator &b) {
        return Glib::ustring((*a)[m_col.name]).casefold().compare(Glib::ustring((*b)[m_col.name]).casefold());
    });
    m_table.set_model(m_sort);
    const auto column = [this](const char *title, const Gtk::TreeModelColumn<Glib::ustring> &text,
                               const Gtk::TreeModelColumnBase &by, bool wide) {
        m_table.append_column(title, text);
        Gtk::TreeViewColumn *c = m_table.get_column((int)m_table.get_n_columns() - 1);
        c->set_sort_column(by);
        c->set_resizable(true);
        if (wide) m_wide.push_back(c);
        return c;
    };
    column("", m_col.star, m_col.star, false);
    Gtk::TreeViewColumn *name = column("Name", m_col.name, m_col.name, false);
    name->set_expand(true);
    if (auto *cell = dynamic_cast<Gtk::CellRendererText *>(name->get_first_cell()))
        cell->property_ellipsize() = Pango::ELLIPSIZE_END;
    column("Type", m_col.type, m_col.type, true);
    column("Heard", m_col.heardText, m_col.heard, false);
    column("Route", m_col.route, m_col.hops, true);
    column("Distance", m_col.distanceText, m_col.distance, true);
    m_table.set_enable_search(false);   // typing goes to the search box
    m_table.get_selection()->signal_changed().connect(sigc::mem_fun(*this, &NodeView::onSelected));
    m_table.signal_row_activated().connect([this](const Gtk::TreeModel::Path &, Gtk::TreeViewColumn *) {
        if (const NodeInfo *n = find(m_selected)) open(*n);
    });
    m_table.signal_key_press_event().connect(sigc::mem_fun(*this, &NodeView::typing), false);
    m_tableScroll.set_policy(Gtk::POLICY_AUTOMATIC, Gtk::POLICY_AUTOMATIC);
    m_tableScroll.add(m_table);

    m_none.set_text("Pick a node to see it.");
    m_none.get_style_context()->add_class("cam-dim");
    m_none.set_line_wrap(true);
    m_name.get_style_context()->add_class("cam-node-name");
    m_type.get_style_context()->add_class("cam-dim");
    m_buttons.set_selection_mode(Gtk::SELECTION_NONE);
    m_buttons.set_max_children_per_line(3);
    m_buttons.set_row_spacing(6);
    m_buttons.set_column_spacing(6);
    m_message.set_label("Message");
    m_locateButton.set_label("Locate");
    m_reset.set_label("Reset Path");
    m_reset.set_tooltip_text("Forget the path: the next message floods and learns a new one");
    m_add.set_label("Add to Contacts");
    m_delete.set_label("Delete\u2026");
    for (Gtk::Button *b : {&m_open, &m_message, &m_add}) b->get_style_context()->add_class("suggested-action");
    m_delete.get_style_context()->add_class("destructive-action");
    for (Gtk::Button *b : {&m_open, &m_message, &m_add, &m_locateButton, &m_star, &m_reset, &m_delete}) {
        b->set_no_show_all(true);
        m_buttons.add(*b);
        // Hidden, a button must take its place in the flow with it.
        auto *cell = dynamic_cast<Gtk::FlowBoxChild *>(b->get_parent());
        cell->set_can_focus(false);
        cell->set_no_show_all(true);
        cell->hide();
        b->property_visible().signal_changed().connect([b, cell] { cell->set_visible(b->get_visible()); });
    }
    m_open.signal_clicked().connect([this] { m_serverSignal.emit(m_selected); });
    m_message.signal_clicked().connect([this] { m_messageSignal.emit(m_selected); });
    m_add.signal_clicked().connect([this] { corehost::addHeard(m_selected); });
    m_reset.signal_clicked().connect([this] { corehost::resetPath(m_selected); });
    m_delete.signal_clicked().connect(sigc::mem_fun(*this, &NodeView::confirmDelete));
    m_star.signal_clicked().connect([this] {
        if (const NodeInfo *n = find(m_selected)) corehost::setFavorite(n->id, !n->favorite);
    });
    m_locateButton.signal_clicked().connect([this] {
        if (const NodeInfo *n = find(m_selected)) m_locateSignal.emit(n->id, n->name);
    });

    m_fields.set_column_spacing(12);
    m_fields.set_row_spacing(6);
    int at = 0;
    const auto field = [this, &at](const char *title, Gtk::Label &value) {
        auto *key = Gtk::manage(new Gtk::Label(title));
        key->set_xalign(0.0f);
        key->set_valign(Gtk::ALIGN_START);
        key->get_style_context()->add_class("cam-field-key");
        value.set_xalign(0.0f);
        value.set_line_wrap(true);
        value.set_line_wrap_mode(Pango::WRAP_WORD_CHAR);
        value.set_selectable(true);
        value.set_can_focus(false);
        value.set_hexpand(true);
        m_fields.attach(*key, 0, at);
        m_fields.attach(value, 1, at++);
    };
    field("Heard", m_heard);
    field("Route", m_route);
    field("Position", m_position);
    field("Login", m_login);
    m_loginTitle = dynamic_cast<Gtk::Label *>(m_fields.get_child_at(0, at - 1));
    field("Public key", m_key);

    m_telemTitle.set_text("Telemetry it may request");
    m_telemTitle.get_style_context()->add_class("cam-field-section");
    m_telemTitle.set_tooltip_text("Used where Preferences, Contacts says \"Per contact\"");
    const auto telemetry = [this](Gtk::CheckButton &b, const char *label, corehost::Telemetry what) {
        b.set_label(label);
        b.signal_toggled().connect([this, &b, what] {
            if (!m_updating) corehost::setTelemetry(m_selected, what, b.get_active());
        });
    };
    telemetry(m_battery, "Battery", corehost::Telemetry::Battery);
    telemetry(m_location, "Location", corehost::Telemetry::Location);
    telemetry(m_environment, "Environment", corehost::Telemetry::Environment);

    for (Gtk::Label *l : {&m_name, &m_type, &m_telemTitle}) {
        l->set_xalign(0.0f);
        l->set_line_wrap(true);
        l->set_line_wrap_mode(Pango::WRAP_WORD_CHAR);
    }
    m_detail.pack_start(m_name, false, false);
    m_detail.pack_start(m_type, false, false);
    m_detail.pack_start(m_buttons, false, false);
    m_detail.pack_start(m_fields, false, false);
    for (Gtk::Widget *w : std::initializer_list<Gtk::Widget *>{&m_telemTitle, &m_battery, &m_location, &m_environment})
        m_detail.pack_start(*w, false, false);
    m_detail.show_all();
    m_detail.set_no_show_all(true);
    m_detail.hide();
    m_pane.get_style_context()->add_class("cam-node-pane");
    m_pane.pack_start(m_none, false, false);
    m_pane.pack_start(m_detail, true, true);
    m_paneScroll.set_policy(Gtk::POLICY_NEVER, Gtk::POLICY_AUTOMATIC);
    m_paneScroll.add(m_pane);

    m_paned.pack1(m_tableScroll, true, false);
    m_paned.pack2(m_paneScroll, false, false);
    m_paneScroll.set_size_request(kPaneWidth, -1);
    pack_start(m_paned, true, true);

    m_search.signal_search_changed().connect([this] { m_filter->refilter(); });
    m_show.signal_changed().connect([this] { m_filter->refilter(); });
    // "5 min ago" moves on by itself.
    m_clock = Glib::signal_timeout().connect_seconds(
        [this] {
            for (const auto &row : m_store->children())
                row[m_col.heardText] = ui::agoText(row[m_col.heard]);
            showDetail();
            return true;
        },
        30);
}

NodeView::~NodeView() {
    m_clock.disconnect();
}

void NodeView::fill(const Gtk::TreeRow &row, const NodeInfo &n) {
    // Set only where it changes: a row told of a change is sorted and drawn
    // again.
    const auto set = [&row](const auto &column, const auto &value) {
        if (row[column] != value) row[column] = value;
    };
    set(m_col.id, (guint64)n.id);
    set(m_col.star, Glib::ustring(n.favorite ? "\u2605" : n.contact ? "" : "+"));
    set(m_col.name, ui::validUtf8(n.name));
    set(m_col.type, Glib::ustring(ui::typeName(n.type)));
    set(m_col.heard, (guint)n.heard);
    set(m_col.heardText, Glib::ustring(ui::agoText(n.heard)));
    set(m_col.hops, n.hops < 0 ? 999 : n.hops);
    set(m_col.route, ui::validUtf8(n.route));
    set(m_col.distance, n.distanceM < 0 ? kFar : n.distanceM);
    set(m_col.distanceText, Glib::ustring(ui::distanceText(n.distanceM, m_nodes.imperial)));
    set(m_col.kind, (int)n.type | (n.contact ? 0 : 0x100) | (n.favorite ? 0x200 : 0));
}

void NodeView::setNodes(const corehost::NodesChanged &n) {
    m_nodes = n;
    m_updating = true;
    std::unordered_map<uint64_t, const NodeInfo *> left;
    for (const NodeInfo &i : m_nodes.nodes) left.emplace(i.id, &i);
    for (auto it = m_store->children().begin(); it != m_store->children().end();) {
        const auto found = left.find((*it)[m_col.id]);
        if (found == left.end()) {
            it = m_store->erase(it);
        } else {
            fill(*it, *found->second);
            left.erase(found);
            ++it;
        }
    }
    for (const NodeInfo &i : m_nodes.nodes) {
        if (left.count(i.id)) fill(*m_store->append(), i);
    }
    m_updating = false;
    const size_t contacts = std::count_if(m_nodes.nodes.begin(), m_nodes.nodes.end(),
                                          [](const NodeInfo &i) { return i.contact; });
    m_count.set_text(std::to_string(contacts) + (contacts == 1 ? " contact" : " contacts"));
    onSelected();
}

bool NodeView::wanted(const Gtk::TreeModel::const_iterator &it) const {
    const auto &row = *it;
    const int kind = row[m_col.kind];
    const int type = kind & 0xFF;
    switch (m_show.get_active_row_number()) {
    case kFavorites: if (!(kind & 0x200)) return false; break;
    case kChat:      if (type != (int)NodeType::Chat) return false; break;
    case kRepeaters: if (type != (int)NodeType::Repeater) return false; break;
    case kRooms:     if (type != (int)NodeType::Room) return false; break;
    case kSensors:   if (type != (int)NodeType::Sensor) return false; break;
    case kHeardOnly: if (!(kind & 0x100)) return false; break;
    default: break;
    }
    const Glib::ustring text = m_search.get_text().casefold();
    if (text.empty()) return true;
    if (Glib::ustring(row[m_col.name]).casefold().find(text) != Glib::ustring::npos) return true;
    char hex[16];
    snprintf(hex, sizeof hex, "%012llx", (unsigned long long)row.get_value(m_col.id));
    return std::string(hex).compare(0, text.bytes(), text.raw()) == 0;
}

const NodeInfo *NodeView::find(uint64_t id) const {
    const auto it = std::find_if(m_nodes.nodes.begin(), m_nodes.nodes.end(),
                                 [id](const NodeInfo &n) { return n.id == id; });
    return it == m_nodes.nodes.end() ? nullptr : &*it;
}

void NodeView::onSelected() {
    if (m_updating) return;
    const auto it = m_table.get_selection()->get_selected();
    m_selected = it ? (uint64_t)(guint64)(*it)[m_col.id] : 0;
    showDetail();
}

void NodeView::showDetail() {
    const NodeInfo *n = m_selected ? find(m_selected) : nullptr;
    setShown(m_none, !n);
    setShown(m_detail, n != nullptr);
    if (!n) return;
    m_updating = true;
    const auto set = [](Gtk::Label &l, const std::string &text) {
        const Glib::ustring t = ui::validUtf8(text);
        if (l.get_text() != t) l.set_text(t);   // a selection in it survives
    };
    set(m_name, n->name);
    set(m_type, std::string(ui::typeName(n->type)) + (n->contact ? "" : ", not in your contacts"));
    set(m_key, n->key);
    set(m_heard, ui::validTime(n->heard) ? ui::agoText(n->heard) + "\n" + ui::fullTime((time_t)n->heard, "") : "\u2013");
    set(m_route, n->route + (n->path.empty() ? "" : " (" + n->path + ")"));
    std::string position = "Not shared";
    if (n->hasPosition) {
        char buf[48];
        snprintf(buf, sizeof buf, "%.5f, %.5f", n->latE6 / 1e6, n->lonE6 / 1e6);
        position = buf;
        if (n->distanceM >= 0) position += "\n" + ui::distanceText(n->distanceM, m_nodes.imperial) + " away";
    }
    set(m_position, position);
    set(m_login, n->login == 2 ? "Admin" : n->login == 1 ? "Guest" : "Not logged in");

    setShown(m_login, isServer(*n));
    setShown(*m_loginTitle, isServer(*n));

    m_open.set_label(n->login ? "Open" : "Log In\u2026");
    setShown(m_open, n->contact && isServer(*n));
    setShown(m_message, n->contact && n->type != NodeType::Repeater);
    setShown(m_add, !n->contact);
    setShown(m_locateButton, n->hasPosition);
    m_star.set_label(n->favorite ? "Remove Favorite" : "Favorite");
    setShown(m_star, n->contact);
    setShown(m_reset, n->contact && n->hops >= 0);
    setShown(m_delete, n->contact);
    for (Gtk::Widget *w : std::initializer_list<Gtk::Widget *>{&m_telemTitle, &m_battery, &m_location, &m_environment})
        setShown(*w, n->contact && !isServer(*n));
    m_battery.set_active(n->telemBattery);
    m_location.set_active(n->telemLocation);
    m_environment.set_active(n->telemEnvironment);
    m_updating = false;
}

void NodeView::open(const NodeInfo &n) {
    if (!n.contact) return;
    if (n.type == NodeType::Repeater || (n.type == NodeType::Room && !n.login)) m_serverSignal.emit(n.id);
    else m_messageSignal.emit(n.id);
}

void NodeView::confirmDelete() {
    const NodeInfo *n = find(m_selected);
    auto *window = dynamic_cast<Gtk::Window *>(get_toplevel());
    if (!n || !window) return;
    m_confirm = std::make_unique<Gtk::MessageDialog>(*window, ui::validUtf8("Delete " + n->name + "?"), false,
                                                     Gtk::MESSAGE_WARNING, Gtk::BUTTONS_NONE, true);
    m_confirm->set_secondary_text("It can be added again once its next advert is heard.");
    m_confirm->add_button("_Cancel", Gtk::RESPONSE_CANCEL);
    m_confirm->add_button("_Delete", Gtk::RESPONSE_ACCEPT)->get_style_context()->add_class("destructive-action");
    m_confirm->set_default_response(Gtk::RESPONSE_CANCEL);
    m_confirm->signal_response().connect([this, id = n->id](int response) {
        m_confirm->hide();
        if (response == Gtk::RESPONSE_ACCEPT) corehost::deleteContact(id);
    });
    m_confirm->show();
}

bool NodeView::typing(GdkEventKey *e) {
    return ui::typeIntoSearch(m_search, e);
}

void NodeView::setNarrow(bool narrow) {
    m_paned.set_orientation(narrow ? Gtk::ORIENTATION_VERTICAL : Gtk::ORIENTATION_HORIZONTAL);
    m_paneScroll.set_size_request(narrow ? -1 : kPaneWidth, narrow ? 200 : -1);
    for (Gtk::TreeViewColumn *c : m_wide) c->set_visible(!narrow);
}
