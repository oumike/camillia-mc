// SPDX-License-Identifier: GPL-3.0-or-later
#include "channel_dialog.h"

#include <errno.h>
#include <sys/random.h>

#include <glibmm/base64.h>

#include "ui_util.h"

namespace {

using corehost::ChannelSetting;
using Kind = ChannelSetting::Kind;

constexpr size_t kKeyBytes = 16;
constexpr int    kNameChars = 31;

std::string randomKey() {
    std::string key(kKeyBytes, '\0');
    size_t got = 0;
    while (got < key.size()) {
        const ssize_t r = getrandom(&key[got], key.size() - got, 0);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) return {};
        got += (size_t)r;
    }
    return Glib::Base64::encode(key);
}

}  // namespace

ChannelDialog::ChannelDialog(Gtk::Window &parent, const ChannelSetting &channel)
    : Gtk::Dialog(channel.slot < 0 ? "New Channel" : "Edit Channel", parent,
                  Gtk::DIALOG_MODAL | Gtk::DIALOG_USE_HEADER_BAR),
      m_channel(channel) {
    add_button("_Cancel", Gtk::RESPONSE_CANCEL);
    m_save = add_button("_Save", Gtk::RESPONSE_ACCEPT);
    m_save->get_style_context()->add_class("suggested-action");
    set_default_response(Gtk::RESPONSE_ACCEPT);
    set_resizable(false);

    m_kind.append("Public");
    m_kind.append("Hashtag");
    m_kind.append("Private");
    // Most new channels are hashtag ones, which need no key.
    m_kind.set_active((int)(channel.slot < 0 ? Kind::Hashtag : channel.kind));
    m_name.set_max_length(kNameChars);   // characters; the core checks the bytes
    m_name.set_width_chars(34);
    m_name.set_activates_default(true);
    m_name.set_text(ui::validUtf8(channel.name));
    m_key.set_width_chars(34);
    m_key.set_activates_default(true);
    m_key.set_text(channel.kind == Kind::Private ? channel.key : std::string());
    m_key.set_placeholder_text("Hex or base64");
    m_key.set_icon_from_icon_name("view-refresh-symbolic", Gtk::ENTRY_ICON_SECONDARY);
    m_key.set_icon_tooltip_text("New random key", Gtk::ENTRY_ICON_SECONDARY);
    m_key.signal_icon_release().connect([this](Gtk::EntryIconPosition, const GdkEventButton *) { newKey(); });

    m_grid.set_row_spacing(10);
    m_grid.set_column_spacing(12);
    m_grid.set_border_width(18);
    const auto caption = [](Gtk::Label &l, const char *text) -> Gtk::Label & {
        l.set_text(text);
        l.set_xalign(1.0f);
        l.get_style_context()->add_class("cam-dim");
        return l;
    };
    m_grid.attach(caption(*Gtk::manage(new Gtk::Label), "Kind"), 0, 0);
    m_grid.attach(m_kind, 1, 0);
    m_grid.attach(caption(*Gtk::manage(new Gtk::Label), "Name"), 0, 1);
    m_grid.attach(m_name, 1, 1);
    m_grid.attach(caption(m_keyLabel, "Key"), 0, 2);
    m_grid.attach(m_key, 1, 2);
    for (Gtk::Label *l : {&m_note, &m_error}) {
        l->set_xalign(0.0f);
        l->set_line_wrap(true);
        l->set_width_chars(34);
        l->set_max_width_chars(34);
    }
    m_note.get_style_context()->add_class("cam-pref-subtitle");
    m_error.get_style_context()->add_class("cam-pref-error");
    m_error.set_no_show_all(true);
    m_grid.attach(m_note, 1, 3);
    m_grid.attach(m_error, 1, 4);
    if (channel.slot >= 0) {
        m_delete.set_label("Delete Channel\u2026");
        m_delete.set_halign(Gtk::ALIGN_START);
        m_delete.get_style_context()->add_class("destructive-action");
        m_delete.signal_clicked().connect(sigc::mem_fun(*this, &ChannelDialog::confirmDelete));
        m_grid.attach(m_delete, 1, 5);
    }
    get_content_area()->pack_start(m_grid, true, true);

    for (Gtk::Entry *e : {&m_name, &m_key}) {
        e->signal_changed().connect([this] {
            m_error.hide();
            refresh();
        });
    }
    m_kind.signal_changed().connect([this] {
        m_error.hide();
        if (m_kind.get_active_row_number() == (int)Kind::Private && m_key.get_text().empty()) newKey();
        refresh();
    });
    signal_response().connect([this](int response) {
        if (response == Gtk::RESPONSE_ACCEPT) save();
        else hide();
    });
    // Closed, it is only hidden: its owner drops it.
    signal_delete_event().connect([this](GdkEventAny *) {
        hide();
        return true;
    });
    m_grid.show_all();
    refresh();
    if (channel.slot < 0) m_name.grab_focus();
}

ChannelSetting ChannelDialog::entered() const {
    ChannelSetting c;
    c.slot = m_channel.slot;
    c.kind = (Kind)m_kind.get_active_row_number();
    c.name = m_name.get_text().raw();
    if (c.kind == Kind::Private) c.key = m_key.get_text().raw();
    return c;
}

void ChannelDialog::refresh() {
    const ChannelSetting c = entered();
    const bool priv = c.kind == Kind::Private;
    m_keyLabel.set_visible(priv);
    m_key.set_visible(priv);
    m_note.set_text(c.kind == Kind::Public    ? "MeshCore's own open channel, on every stock node."
                    : c.kind == Kind::Hashtag ? "Its key comes from its name: anyone who knows the name can join."
                                              : "Only nodes with this key can read it. A channel's key in hex or "
                                                "base64, 16 or 32 bytes.");
    const bool changed = c.slot < 0 || c.kind != m_channel.kind || c.name != m_channel.name ||
                         (priv && c.key != m_channel.key);
    m_save->set_sensitive(!m_waiting && changed && (c.kind == Kind::Public || !c.name.empty()));
    m_delete.set_sensitive(!m_waiting);
}

void ChannelDialog::newKey() {
    const std::string key = randomKey();
    if (key.empty()) {
        m_error.set_text("No new key: the system gave no random bytes.");
        m_error.show();
        return;
    }
    m_key.set_text(key);
}

void ChannelDialog::save() {
    if (m_waiting) return;
    m_waiting = true;
    refresh();
    corehost::saveChannel(entered());
}

void ChannelDialog::confirmDelete() {
    m_confirm = std::make_unique<Gtk::MessageDialog>(*this, ui::validUtf8("Delete " + m_channel.name + "?"), false,
                                                     Gtk::MESSAGE_WARNING, Gtk::BUTTONS_NONE, true);
    m_confirm->set_secondary_text("Its messages go with it. A private channel needs its key to join again.");
    m_confirm->add_button("_Cancel", Gtk::RESPONSE_CANCEL);
    m_confirm->add_button("_Delete", Gtk::RESPONSE_ACCEPT)->get_style_context()->add_class("destructive-action");
    m_confirm->set_default_response(Gtk::RESPONSE_CANCEL);
    m_confirm->signal_response().connect([this](int response) {
        m_confirm->hide();
        if (response != Gtk::RESPONSE_ACCEPT || m_waiting) return;
        m_waiting = true;
        refresh();
        corehost::deleteChannel(m_channel.slot);
    });
    m_confirm->show();
}

void ChannelDialog::result(const std::string &error) {
    if (!m_waiting) return;
    m_waiting = false;
    if (error.empty()) {
        hide();
        return;
    }
    m_error.set_text(ui::validUtf8(error));
    m_error.show();
    refresh();
}
