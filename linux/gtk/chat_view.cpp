// SPDX-License-Identifier: GPL-3.0-or-later
#include "chat_view.h"

#include <gdk/gdkkeysyms.h>
#include <glib-object.h>
#include <glibmm/main.h>
#include <glibmm/markup.h>
#include <gtkmm/clipboard.h>
#include <gtkmm/menuitem.h>
#include <gtkmm/separator.h>
#include <gtkmm/separatormenuitem.h>
#include <gtkmm/window.h>

#include <functional>
#include <unordered_map>
#include <utility>

#include "ui_util.h"

namespace {

using corehost::ChatMessage;
using corehost::SendRequest;
using corehost::SendResult;

// The reactions Message Actions offers, in its order (kTapbackTray in
// src/ui/01_core.inc, CHAT_TAPS in the web config).
const char *const kTapbacks[] = {"\U0001F44D", "\U0001F44E", "\U0000203C",
                                 "\U00002753", "\U0001F602", "\U0001F622"};

// One sender's messages this close together share its name.
constexpr uint32_t kGroupSeconds = 5 * 60;
// The byte counter shows once this little is left.
constexpr size_t kCounterLeft = 50;

using Ack = ChatMessage::Ack;

std::string esc(const std::string &s) {
    return Glib::Markup::escape_text(ui::validUtf8(s)).raw();
}

bool blank(const std::string &s) {
    return s.find_first_not_of(" \t\r\n") == std::string::npos;
}

const char *ackMark(Ack a) {
    switch (a) {
        case Ack::Pending:   return "…";
        case Ack::Delivered: return "✓";
        case Ack::Failed:    return "✕ Not delivered";
        case Ack::None:      break;
    }
    return "";
}

const char *ackTip(Ack a) {
    switch (a) {
        case Ack::Pending:   return "Sent; not confirmed yet";
        case Ack::Delivered: return "Delivered";
        case Ack::Failed:    return "No confirmation came: it may not have arrived";
        case Ack::None:      break;
    }
    return "";
}

void setClass(Gtk::Widget &w, const char *cls, bool on) {
    auto ctx = w.get_style_context();
    if (on) ctx->add_class(cls);
    else ctx->remove_class(cls);
}

// The address of the link at (x, y) in `from`'s coordinates, when that is in
// the label. A label knows the link under the pointer only once it is clicked.
std::string linkAt(Gtk::Label &body, Gtk::Widget &from, double x, double y) {
    int lx = 0, ly = 0;
    if (!from.translate_coordinates(body, (int)x, (int)y, lx, ly)) return {};
    const Gtk::Allocation a = body.get_allocation();
    if (lx < 0 || ly < 0 || lx >= a.get_width() || ly >= a.get_height()) return {};
    // Where the text is drawn, as GtkLabel's own get_layout_index() finds it.
    int ox = 0, oy = 0;
    body.get_layout_offsets(ox, oy);
    int index = 0, trailing = 0;
    if (!body.get_layout()->xy_to_index((lx - (ox - a.get_x())) * PANGO_SCALE,
                                        (ly - (oy - a.get_y())) * PANGO_SCALE, index, trailing)) {
        return {};
    }
    for (const ui::Link &l : ui::findLinks(body.get_text().raw())) {
        if ((size_t)index >= l.start && (size_t)index < l.end) return l.href;
    }
    return {};
}

Gtk::Label *label(const char *cls) {
    auto *l = Gtk::manage(new Gtk::Label());
    l->set_xalign(0.0f);
    if (cls) l->get_style_context()->add_class(cls);
    return l;
}

}  // namespace

// One message, with the date and "New messages" lines that go above it.
class MessageRow : public Gtk::ListBoxRow {
public:
    std::string key;
    std::string sig;
    ChatMessage msg;
    std::string name;     // the sender's
    Gtk::Label *body = nullptr;
};

struct ChatView::Item {
    const ChatMessage *msg = nullptr;
    std::string key;      // the same for the message in every history
    std::string sig;      // changes when anything it shows does
    std::string name;
    std::string color;
    bool        header = false;    // the sender's name over the bubble
    bool        grouped = false;   // close under the sender's previous one
    std::string day;               // a date line above; empty for none
    bool        divider = false;
};

ChatView::ChatView() : Gtk::Box(Gtk::ORIENTATION_VERTICAL) {
    m_list.set_selection_mode(Gtk::SELECTION_NONE);
    // Few messages sit at the bottom, over the composer, as more will.
    m_list.set_valign(Gtk::ALIGN_END);
    m_list.set_margin_bottom(8);
    m_empty.set_text("No messages yet");
    m_empty.get_style_context()->add_class("cam-dim");
    m_empty.set_margin_top(24);
    m_empty.set_margin_bottom(24);
    m_empty.set_no_show_all(true);   // shown once there is a history to be empty
    m_list.set_placeholder(m_empty);
    m_scroll.set_policy(Gtk::POLICY_NEVER, Gtk::POLICY_AUTOMATIC);
    m_scroll.set_vexpand(true);
    m_scroll.get_style_context()->add_class("cam-chat");
    m_scroll.add(m_list);

    auto adj = m_scroll.get_vadjustment();
    adj->signal_value_changed().connect([this] {
        auto a = m_scroll.get_vadjustment();
        m_stick = a->get_value() + a->get_page_size() >= a->get_upper() - 8;
    });
    adj->signal_changed().connect([this] {
        if (m_stick) scrollToBottom();
    });

    // A message's menu, from anywhere on it. Ahead of the text's own: its text
    // can be selected, and a selectable label has a menu of its own.
    m_press = Gtk::GestureMultiPress::create(m_list);
    m_press->set_button(GDK_BUTTON_SECONDARY);
    m_press->set_propagation_phase(Gtk::PHASE_CAPTURE);
    m_press->signal_pressed().connect([this](int, double x, double y) {
        auto *row = dynamic_cast<MessageRow *>(m_list.get_row_at_y((int)y));
        if (!row) return;
        const GdkEvent *trigger = m_press->get_last_event(m_press->get_current_sequence());
        m_press->set_state(Gtk::EVENT_SEQUENCE_CLAIMED);
        popupMenu(*row, trigger, row->body ? linkAt(*row->body, m_list, x, y) : std::string());
    });

    m_error.set_message_type(Gtk::MESSAGE_ERROR);
    m_error.set_show_close_button(true);
    m_errorText.set_xalign(0.0f);
    m_errorText.set_line_wrap(true);
    m_errorText.show();
    if (auto *area = dynamic_cast<Gtk::Container *>(m_error.get_content_area())) area->add(m_errorText);
    m_error.signal_response().connect([this](int) { m_error.hide(); });
    m_error.set_no_show_all(true);

    m_composer.get_style_context()->add_class("cam-composer");
    m_entry.set_hexpand(true);
    g_object_set(m_entry.gobj(), "show-emoji-icon", TRUE, nullptr);
    m_entry.signal_activate().connect(sigc::mem_fun(*this, &ChatView::onSend));
    m_entry.signal_changed().connect(sigc::mem_fun(*this, &ChatView::updateComposer));
    m_counter.get_style_context()->add_class("cam-counter");
    m_counter.set_tooltip_text("A letter outside English takes two bytes or more, "
                               "an emoji four.");
    m_counter.set_no_show_all(true);
    m_send.set_label("Send");
    m_send.get_style_context()->add_class("suggested-action");
    m_send.signal_clicked().connect(sigc::mem_fun(*this, &ChatView::onSend));
    m_composer.pack_start(m_entry, true, true);
    m_composer.pack_start(m_counter, false, false);
    m_composer.pack_start(m_send, false, false);

    pack_start(m_scroll, true, true);
    pack_start(m_error, false, false);
    pack_start(*Gtk::manage(new Gtk::Separator()), false, false);
    pack_start(m_composer, false, false);

    // A theme change between light and dark recolours the names.
    signal_style_updated().connect([this] {
        if (ui::darkTheme(*this) != m_dark) rebuild();
    });
    updateComposer();
}

ChatView::~ChatView() {
    m_rows.clear();
}

void ChatView::showConversation(const corehost::ConversationId &conv, const std::string &name,
                                bool global) {
    m_global = global;
    if (m_haveConv && conv == m_conv) {
        m_name = name;
        setRadioReady(m_radioReady);
        return;
    }
    if (m_haveConv) m_drafts[m_conv] = m_entry.get_text().raw();
    m_conv = conv;
    m_haveConv = true;
    m_name = name;
    m_history = {};
    m_haveHistory = false;
    m_dividerDecided = false;
    m_dividerKey.clear();
    m_stick = true;
    for (auto &row : m_rows) m_list.remove(*row);
    m_rows.clear();
    m_empty.hide();   // until the history says so
    m_error.hide();
    m_entry.set_text(m_drafts[conv]);
    setRadioReady(m_radioReady);
}

void ChatView::setHistory(const corehost::ChatHistory &h, bool active) {
    if (!m_haveConv || h.conv != m_conv) return;
    m_history = h;
    m_haveHistory = true;
    m_empty.show();
    showItems(buildItems(active));
    updateComposer();
}

void ChatView::rebuild() {
    if (m_haveHistory) showItems(buildItems(true));
}

std::vector<ChatView::Item> ChatView::buildItems(bool active) {
    const std::vector<ChatMessage> &msgs = m_history.messages;
    std::vector<Item> items(msgs.size());
    m_dark = ui::darkTheme(*this);

    for (size_t i = 0; i < msgs.size(); i++) {
        const ChatMessage &m = msgs[i];
        Item &it = items[i];
        it.msg = &m;
        it.key = std::to_string(m.seq);
        it.name = m.mine ? "You" : m.sender.empty() ? "Unknown" : m.sender;
        it.color = ui::nameColor(m.sender, m_dark);
    }

    if (!m_dividerDecided || (!active && m_dividerKey.empty())) {
        for (const Item &it : items) {
            if (it.msg->fresh && !it.msg->mine) {
                m_dividerKey = it.key;
                break;
            }
        }
        m_dividerDecided = true;
    }

    time_t lastDay = 0;
    const ChatMessage *prev = nullptr;
    for (Item &it : items) {
        const ChatMessage &m = *it.msg;
        if (ui::validTime(m.epoch)) {
            if (!lastDay || !ui::sameDay(lastDay, (time_t)m.epoch)) it.day = ui::dayText((time_t)m.epoch);
            lastDay = (time_t)m.epoch;
        }
        it.divider = !m_dividerKey.empty() && it.key == m_dividerKey;
        it.grouped = prev && it.day.empty() && !it.divider && prev->mine == m.mine &&
                     (m.mine || m.sender == prev->sender) && ui::validTime(m.epoch) && ui::validTime(prev->epoch) &&
                     m.epoch >= prev->epoch && m.epoch - prev->epoch < kGroupSeconds;
        // A conversation with a person needs no names, but a room's posts do.
        it.header = !m.mine && !it.grouped && (!m_conv.direct || (!m.sender.empty() && m.sender != m_name));
        prev = &m;
        it.sig = signature(it);
    }
    return items;
}

std::string ChatView::signature(const Item &it) {
    const ChatMessage &m = *it.msg;
    std::string s;
    auto add = [&s](const std::string &v) {
        s += v;
        s += '\x1f';
    };
    add(it.name);
    add(it.color);
    add(it.day);
    add(std::string{it.header ? 'h' : '-', it.grouped ? 'g' : '-', it.divider ? 'd' : '-', m.mine ? 'm' : '-'});
    add(m.clock);
    add(std::to_string(m.epoch) + "/" + std::to_string((int)m.ack) + "/" + std::to_string(m.hops) + "/" +
        std::to_string(m.repeats));
    add(m.text);
    for (const auto &r : m.repeaters) add(r);
    s += '\x1e';
    for (const auto &r : m.reactions) add(r.emoji + std::to_string(r.count));
    return s;
}

// Keeps the rows that still show the same thing, so an update moves nothing
// on screen but what changed, and a selection in a message survives it.
void ChatView::showItems(const std::vector<Item> &items) {
    std::unordered_map<std::string, const Item *> wanted;
    for (const Item &it : items) wanted.emplace(it.key, &it);

    std::vector<std::unique_ptr<MessageRow>> kept;
    for (auto &row : m_rows) {
        const auto found = wanted.find(row->key);
        if (found == wanted.end() || found->second->sig != row->sig) {
            m_list.remove(*row);
        } else {
            kept.push_back(std::move(row));
        }
    }
    m_rows.clear();

    std::unordered_map<std::string, size_t> keptAt;
    for (size_t k = 0; k < kept.size(); k++) keptAt.emplace(kept[k]->key, k);
    size_t next = 0;
    for (size_t i = 0; i < items.size(); i++) {
        while (next < kept.size() && !kept[next]) next++;
        if (next < kept.size() && kept[next]->key == items[i].key) {
            m_rows.push_back(std::move(kept[next++]));
            continue;
        }
        // Not next: new, or further down, out of order, to be made again here.
        const auto found = keptAt.find(items[i].key);
        if (found != keptAt.end() && kept[found->second]) {
            m_list.remove(*kept[found->second]);
            kept[found->second].reset();
        }
        auto row = buildRow(items[i]);
        row->show_all();
        m_list.insert(*row, (int)i);
        m_rows.push_back(std::move(row));
    }
    for (; next < kept.size(); next++) {
        if (kept[next]) m_list.remove(*kept[next]);
    }
}

std::unique_ptr<MessageRow> ChatView::buildRow(const Item &it) {
    const ChatMessage &m = *it.msg;
    auto row = std::make_unique<MessageRow>();
    row->key = it.key;
    row->sig = it.sig;
    row->msg = m;
    row->name = it.name;
    row->set_activatable(false);
    row->set_selectable(false);
    MessageRow *self = row.get();
    row->signal_popup_menu().connect([this, self] {
        popupMenu(*self, nullptr, {});
        return true;
    });

    auto *outer = Gtk::manage(new Gtk::Box(Gtk::ORIENTATION_VERTICAL));
    row->add(*outer);
    if (!it.day.empty()) {
        auto *day = label("cam-day");
        day->set_text(ui::validUtf8(it.day));
        day->set_xalign(0.5f);
        outer->pack_start(*day, Gtk::PACK_SHRINK);
    }
    if (it.divider) {
        auto *line = Gtk::manage(new Gtk::Box(Gtk::ORIENTATION_HORIZONTAL, 8));
        line->get_style_context()->add_class("cam-divider");
        auto *before = Gtk::manage(new Gtk::Separator());
        auto *after = Gtk::manage(new Gtk::Separator());
        before->set_valign(Gtk::ALIGN_CENTER);
        after->set_valign(Gtk::ALIGN_CENTER);
        auto *text = Gtk::manage(new Gtk::Label("New messages"));
        line->pack_start(*before, true, true);
        line->pack_start(*text, false, false);
        line->pack_start(*after, true, true);
        outer->pack_start(*line, Gtk::PACK_SHRINK);
    }
    const std::string when = ui::validTime(m.epoch) ? ui::fullTime((time_t)m.epoch, m.clock) : m.clock;

    auto *line = Gtk::manage(new Gtk::Box(Gtk::ORIENTATION_HORIZONTAL));
    line->get_style_context()->add_class("cam-msg");
    if (it.grouped) line->get_style_context()->add_class("cam-grouped");
    outer->pack_start(*line, Gtk::PACK_SHRINK);

    auto *bubble = Gtk::manage(new Gtk::Box(Gtk::ORIENTATION_VERTICAL, 2));
    bubble->get_style_context()->add_class("cam-bubble");
    if (m.mine) bubble->get_style_context()->add_class("cam-mine");
    // Its own width, up to the row's, on its side.
    bubble->set_hexpand(true);
    bubble->set_halign(m.mine ? Gtk::ALIGN_END : Gtk::ALIGN_START);
    if (m.mine) bubble->set_margin_start(48);
    else bubble->set_margin_end(48);
    line->pack_start(*bubble, true, true);

    if (it.header) {
        auto *sender = label("cam-sender");
        sender->set_markup("<b><span foreground=\"" + it.color + "\">" + esc(it.name) + "</span></b>");
        sender->set_ellipsize(Pango::ELLIPSIZE_END);
        bubble->pack_start(*sender, Gtk::PACK_SHRINK);
    }

    auto *body = label(nullptr);
    body->set_markup(ui::linkify(ui::validUtf8(m.text)));
    body->set_line_wrap(true);
    body->set_line_wrap_mode(Pango::WRAP_WORD_CHAR);
    body->set_max_width_chars(64);
    body->set_selectable(true);
    body->set_track_visited_links(false);
    // From the keyboard: the link the text cursor is in.
    body->signal_popup_menu().connect(
        [this, self] {
            popupMenu(*self, nullptr, self->body ? self->body->get_current_uri().raw() : std::string());
            return true;
        },
        false);
    bubble->pack_start(*body, Gtk::PACK_SHRINK);
    row->body = body;

    if (!m.reactions.empty()) {
        auto *chips = Gtk::manage(new Gtk::Box(Gtk::ORIENTATION_HORIZONTAL));
        for (const auto &r : m.reactions) {
            auto *chip = label("cam-reaction");
            chip->set_text(ui::validUtf8(r.count > 1 ? r.emoji + " " + std::to_string(r.count) : r.emoji));
            chips->pack_start(*chip, Gtk::PACK_SHRINK);
        }
        bubble->pack_start(*chips, Gtk::PACK_SHRINK);
    }

    std::string meta = m.clock;
    std::string tip = when;
    const auto say = [&meta, &tip](const std::string &mark, const std::string &what) {
        if (!mark.empty()) meta += (meta.empty() ? "" : "  ") + mark;
        tip += (tip.empty() ? "" : "\n") + what;
    };
    if (!m.mine && m.hops >= 0) {
        say("", m.hops == 0 ? "Heard directly" : "Came over " + std::to_string(m.hops) + (m.hops == 1 ? " hop" : " hops"));
    }
    if (m.repeats > 0) {
        std::string who = "Passed on by " + std::to_string(m.repeats) + (m.repeats == 1 ? " repeater" : " repeaters");
        for (size_t r = 0; r < m.repeaters.size(); r++) who += (r ? ", " : ": ") + m.repeaters[r];
        say("↻" + std::to_string(m.repeats), who);
    }
    if (m.mine && *ackMark(m.ack)) say(ackMark(m.ack), ackTip(m.ack));
    if (!meta.empty()) {
        auto *metaLabel = label("cam-meta");
        metaLabel->set_text(ui::validUtf8(meta));
        metaLabel->set_halign(Gtk::ALIGN_END);
        if (m.mine && m.ack == Ack::Failed) metaLabel->get_style_context()->add_class("cam-error");
        if (!tip.empty()) metaLabel->set_tooltip_text(ui::validUtf8(tip));
        bubble->pack_start(*metaLabel, Gtk::PACK_SHRINK);
    }
    return row;
}

void ChatView::popupMenu(const MessageRow &row, const GdkEvent *trigger, const std::string &link) {
    m_menu = std::make_unique<Gtk::Menu>();
    m_menu->attach_to_widget(*this);
    auto add = [this](Gtk::Menu &menu, const std::string &text, std::function<void()> fn) {
        auto *item = Gtk::manage(new Gtk::MenuItem(text, true));
        item->signal_activate().connect(std::move(fn));
        menu.append(*item);
    };

    // The selection in the message when there is one, else all of it.
    Glib::ustring copy = ui::validUtf8(row.msg.text);
    int start = 0, end = 0;
    if (row.body && row.body->get_selection_bounds(start, end) && end > start) {
        copy = row.body->get_text().substr(start, end - start);
    }
    add(*m_menu, "_Copy", [copy] { Gtk::Clipboard::get()->set_text(copy); });
    if (!link.empty()) {
        const Glib::ustring uri = ui::validUtf8(link);
        add(*m_menu, "Copy _Link", [uri] { Gtk::Clipboard::get()->set_text(uri); });
    }

    const ChatMessage &m = row.msg;
    // MeshCore has no replies: a channel's names who it answers, "@[name]",
    // as the LVGL app's does. Only Global carries reactions.
    if (!m.mine && !m_conv.direct && !m.sender.empty()) {
        m_menu->append(*Gtk::manage(new Gtk::SeparatorMenuItem()));
        add(*m_menu, "_Reply", [this, name = m.sender] { startReply(name); });
    }
    if (m.globalId) {
        const uint32_t gid = m.globalId;
        auto *reactItem = Gtk::manage(new Gtk::MenuItem("R_eact", true));
        auto *reactions = Gtk::manage(new Gtk::Menu());
        for (const char *emoji : kTapbacks) add(*reactions, emoji, [this, gid, emoji] { react(gid, emoji); });
        reactions->append(*Gtk::manage(new Gtk::SeparatorMenuItem()));
        add(*reactions, "_Other…", [this, gid] { reactOther(gid); });
        reactItem->set_submenu(*reactions);
        m_menu->append(*reactItem);
    }
    m_menu->show_all();
    if (trigger) {
        m_menu->popup_at_pointer(trigger);
    } else {
        m_menu->popup_at_widget(const_cast<MessageRow *>(&row), Gdk::GRAVITY_CENTER,
                                Gdk::GRAVITY_NORTH_WEST, nullptr);
    }
}

void ChatView::startReply(const std::string &name) {
    const Glib::ustring to = ui::validUtf8("@[" + name + "] ");
    if (m_entry.get_text().find(to) != 0) m_entry.set_text(to + m_entry.get_text());
    focusComposer();
    m_entry.set_position(-1);
}

void ChatView::react(uint32_t globalId, const std::string &emoji) {
    if (!m_haveConv || m_inFlight || !canSend()) return;
    SendRequest req;
    req.id = ++m_nextSendId;
    req.conv = m_conv;
    req.text = emoji;
    req.reactTo = globalId;
    submit(std::move(req));
}

// Any emoji, from GTK's chooser, as the reaction.
void ChatView::reactOther(uint32_t globalId) {
    auto *window = dynamic_cast<Gtk::Window *>(get_toplevel());
    m_otherReaction = std::make_unique<Gtk::Dialog>("React", true);
    Gtk::Dialog &dialog = *m_otherReaction;
    if (window) dialog.set_transient_for(*window);
    // GTK3 draws the chooser popover inside this window, so it must fit.
    dialog.set_default_size(440, 480);
    dialog.add_button("_Cancel", Gtk::RESPONSE_CANCEL);
    dialog.add_button("_React", Gtk::RESPONSE_OK)->get_style_context()->add_class("suggested-action");
    dialog.set_default_response(Gtk::RESPONSE_OK);
    auto *entry = Gtk::manage(new Gtk::Entry());
    g_object_set(entry->gobj(), "show-emoji-icon", TRUE, nullptr);
    entry->set_activates_default(true);
    entry->set_placeholder_text("An emoji");
    entry->set_margin_start(12);
    entry->set_margin_end(12);
    entry->set_margin_top(12);
    entry->set_margin_bottom(6);
    dialog.get_content_area()->pack_start(*entry, false, false);
    auto ok = [entry] {
        const std::string text = entry->get_text().raw();
        return !text.empty() && text.size() <= 16;
    };
    dialog.set_response_sensitive(Gtk::RESPONSE_OK, false);
    entry->signal_changed().connect([&dialog, ok] { dialog.set_response_sensitive(Gtk::RESPONSE_OK, ok()); });
    dialog.signal_response().connect([this, globalId, entry, ok](int response) {
        if (response == Gtk::RESPONSE_OK && ok()) react(globalId, entry->get_text().raw());
        Glib::signal_idle().connect_once([this] { m_otherReaction.reset(); });
    });
    dialog.show_all();
    // Straight to the chooser: the entry is only there to hold its pick.
    g_signal_emit_by_name(entry->gobj(), "insert-emoji");
}

void ChatView::onSend() {
    if (!m_haveConv || m_inFlight || !canSend()) return;
    const std::string text = m_entry.get_text().raw();
    if (blank(text) || text.size() > m_history.cap) return;
    SendRequest req;
    req.id = ++m_nextSendId;
    req.conv = m_conv;
    req.text = text;
    submit(std::move(req));
}

void ChatView::submit(SendRequest req) {
    m_inFlight = true;
    m_pending = req;
    m_error.hide();
    m_stick = true;
    scrollToBottom();
    updateComposer();
    corehost::send(std::move(req));
}

void ChatView::setSendResult(const SendResult &r) {
    if (!m_inFlight || r.id != m_pending.id) return;
    m_inFlight = false;
    const bool tapback = m_pending.reactTo != 0;
    if (r.conv != m_conv) {
        // Sent from a conversation since left: what it was is in its draft.
        const auto draft = m_drafts.find(r.conv);
        if (r.error.empty() && !tapback && draft != m_drafts.end() &&
            draft->second == m_pending.text) {
            m_drafts.erase(draft);
        }
        updateComposer();
        return;
    }
    if (r.error.empty()) {
        // Unless more was typed while it went.
        if (!tapback && m_entry.get_text().raw() == m_pending.text) m_entry.set_text("");
        // Answering is reading: the line has done its job.
        if (!m_dividerKey.empty()) {
            m_dividerKey.clear();
            rebuild();
        }
    } else {
        showError(r.error);
    }
    updateComposer();
}

void ChatView::showError(const std::string &text) {
    m_errorText.set_text(ui::validUtf8(text));
    m_error.show();
}

void ChatView::setRadioReady(bool ready) {
    m_radioReady = ready;
    m_entry.set_placeholder_text(ui::validUtf8(canSend() ? "Message " + m_name
                                                     : "The radio did not start: nothing can be sent"));
    updateComposer();
}

void ChatView::updateComposer() {
    const std::string text = m_entry.get_text().raw();
    const size_t cap = m_history.cap;   // 0 until the history says
    const bool over = cap && text.size() > cap;
    m_counter.set_text(std::to_string(text.size()) + " / " + std::to_string(cap));
    m_counter.set_visible(cap && text.size() + kCounterLeft >= cap);
    setClass(m_counter, "cam-over", over);
    m_entry.set_sensitive(m_haveConv && canSend());
    m_send.set_sensitive(m_haveConv && cap && canSend() && !m_inFlight && !blank(text) && !over);
}

void ChatView::scrollToBottom() {
    auto adj = m_scroll.get_vadjustment();
    adj->set_value(adj->get_upper() - adj->get_page_size());
}

void ChatView::focusComposer() {
    if (m_entry.is_sensitive()) m_entry.grab_focus_without_selecting();
}
