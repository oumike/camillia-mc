// SPDX-License-Identifier: GPL-3.0-or-later
#include "server_window.h"

#include <gdk/gdkkeysyms.h>
#include <gdkmm/display.h>
#include <gdkmm/monitor.h>
#include <glibmm/main.h>

#include <algorithm>

#include "ui_util.h"

namespace {

using corehost::NodeType;

constexpr int kPasswordChars = 15;    // MeshCore's
constexpr int kCommandChars = 160;    // a direct message's

}  // namespace

ServerWindow::ServerWindow(Gtk::Window &parent) {
    set_transient_for(parent);
    m_header.set_show_close_button(true);
    m_refresh.set_image_from_icon_name("view-refresh-symbolic", Gtk::ICON_SIZE_BUTTON);
    m_refresh.set_tooltip_text("Ask for the status again");
    m_refresh.signal_clicked().connect([this] { corehost::refreshServer(m_node); });
    m_header.pack_end(m_refresh);
    set_titlebar(m_header);

    m_password.set_visibility(false);
    m_password.set_max_length(kPasswordChars);
    m_password.set_placeholder_text("Password; empty for guest");
    m_password.signal_activate().connect(sigc::mem_fun(*this, &ServerWindow::login));
    m_loginButton.signal_clicked().connect(sigc::mem_fun(*this, &ServerWindow::login));
    m_loginBox.pack_start(m_password, true, true);
    m_loginBox.pack_start(m_loginButton, false, false);
    m_error.set_xalign(0.0f);
    m_error.set_line_wrap(true);
    m_error.get_style_context()->add_class("cam-pref-error");
    m_error.set_no_show_all(true);

    m_log.set_editable(false);
    m_log.set_cursor_visible(false);
    m_log.set_wrap_mode(Gtk::WRAP_WORD_CHAR);
    m_log.set_left_margin(8);
    m_log.set_right_margin(8);
    m_log.set_top_margin(6);
    m_log.set_bottom_margin(6);
    m_log.get_style_context()->add_class("cam-term");
    m_mineTag = m_log.get_buffer()->create_tag();
    m_mineTag->property_foreground() = "#7fd1ff";
    m_clockTag = m_log.get_buffer()->create_tag();
    m_clockTag->property_foreground() = "#8a8aa0";
    m_logScroll.set_policy(Gtk::POLICY_AUTOMATIC, Gtk::POLICY_AUTOMATIC);
    m_logScroll.add(m_log);
    m_command.set_max_length(kCommandChars);
    m_command.get_style_context()->add_class("cam-term-entry");
    m_command.signal_activate().connect(sigc::mem_fun(*this, &ServerWindow::sendCommand));
    m_command.signal_key_press_event().connect(sigc::mem_fun(*this, &ServerWindow::onEntryKey), false);
    m_send.set_label("Send");
    m_send.signal_clicked().connect(sigc::mem_fun(*this, &ServerWindow::sendCommand));
    m_commandBox.pack_start(m_command, true, true);
    m_commandBox.pack_start(m_send, false, false);
    m_terminal.pack_start(m_logScroll, true, true);
    m_terminal.pack_start(m_commandBox, false, false);
    m_terminal.show_all();
    m_terminal.set_no_show_all(true);

    m_statusTitle.set_text("Status");
    m_neighboursTitle.set_text("Neighbours");
    for (Gtk::Label *l : {&m_statusTitle, &m_neighboursTitle}) l->get_style_context()->add_class("cam-field-section");
    for (Gtk::Label *l : {&m_status, &m_neighbours}) {
        l->set_selectable(true);
        l->set_can_focus(false);
        l->set_line_wrap(true);
        l->get_style_context()->add_class("cam-term-report");
    }
    for (Gtk::Label *l : {&m_statusTitle, &m_status, &m_neighboursTitle, &m_neighbours}) {
        l->set_xalign(0.0f);
        m_report.pack_start(*l, false, false);
    }
    m_report.set_margin_start(10);
    m_reportScroll.set_policy(Gtk::POLICY_NEVER, Gtk::POLICY_AUTOMATIC);
    m_reportScroll.set_size_request(230, -1);
    m_reportScroll.add(m_report);

    m_paned.pack1(m_terminal, true, false);
    m_paned.pack2(m_reportScroll, false, false);
    m_page.get_style_context()->add_class("cam-term-page");
    m_page.pack_start(m_loginBox, false, false);
    m_page.pack_start(m_error, false, false);
    m_page.pack_start(m_paned, true, true);
    add(m_page);

    signal_delete_event().connect([this](GdkEventAny *) {
        hide();
        return true;
    });
    signal_hide().connect([this] {
        m_password.set_text("");
        corehost::openServer(0);
    });
    signal_key_press_event().connect([this](GdkEventKey *e) {
        if (e->keyval != GDK_KEY_Escape) return false;
        hide();
        return true;
    });
    int width = 760, height = 480;
    if (auto display = Gdk::Display::get_default()) {
        auto monitor = display->get_primary_monitor();
        if (!monitor && display->get_n_monitors() > 0) monitor = display->get_monitor(0);
        if (monitor) {
            Gdk::Rectangle area;
            monitor->get_workarea(area);
            width = std::min(width, area.get_width() * 9 / 10);
            height = std::min(height, area.get_height() * 3 / 4);
        }
    }
    set_default_size(width, height);
    show_all_children();
}

void ServerWindow::open(uint64_t node, const std::string &name) {
    if (node != m_node) {
        m_state = {};
        m_history.clear();
        m_at = 0;
        m_password.set_text("");
        m_command.set_text("");
        m_log.get_buffer()->set_text("");
    }
    m_node = node;
    if (m_state.name.empty()) m_state.name = name;
    refresh();
    present();
    corehost::openServer(node);
}

void ServerWindow::setState(const corehost::ServerState &s) {
    if (s.id != m_node) return;
    const bool loggedIn = s.login && s.login != m_state.login;
    const bool lines = !(s.lines == m_state.lines);
    m_state = s;
    if (lines) {
        auto buffer = m_log.get_buffer();
        buffer->set_text("");
        for (const auto &l : s.lines) {
            if (!l.clock.empty()) buffer->insert_with_tag(buffer->end(), l.clock + " ", m_clockTag);
            const Glib::ustring text = ui::validUtf8(l.text) + "\n";
            if (l.mine) buffer->insert_with_tag(buffer->end(), "> " + text, m_mineTag);
            else buffer->insert(buffer->end(), text);
        }
        // Once it has been laid out.
        Glib::signal_idle().connect_once([this] {
            auto adj = m_logScroll.get_vadjustment();
            adj->set_value(adj->get_upper() - adj->get_page_size());
        });
    }
    if (loggedIn) m_password.set_text("");
    refresh();
    if (loggedIn && s.login == 2 && s.type == NodeType::Repeater) m_command.grab_focus();
}

void ServerWindow::refresh() {
    set_title(ui::validUtf8(m_state.name));
    m_header.set_title(ui::validUtf8(m_state.name));
    m_header.set_subtitle(std::string(ui::typeName(m_state.type)) +
                          (m_state.login == 2 ? ", logged in as admin" : m_state.login ? ", logged in as guest"
                                                                                       : ", not logged in"));
    m_loginButton.set_label(m_state.loggingIn ? "Logging In\u2026" : m_state.login ? "Log In Again" : "Log In");
    m_loginButton.set_sensitive(!m_state.loggingIn);
    m_password.set_sensitive(!m_state.loggingIn);
    m_error.set_text(ui::validUtf8(m_state.error));
    m_error.set_visible(!m_state.error.empty());
    m_refresh.set_sensitive(m_state.login != 0);

    const bool repeater = m_state.type == NodeType::Repeater;
    m_terminal.set_visible(repeater);
    const bool admin = m_state.login == 2;
    m_command.set_sensitive(admin);
    m_send.set_sensitive(admin);
    m_command.set_placeholder_text(admin ? "A command, such as \"ver\" or \"neighbors\""
                                         : "Commands need the admin password");
    m_status.set_text(ui::validUtf8(!m_state.status.empty() ? m_state.status
                                    : m_state.login         ? "\u2013"
                                                            : "Log in to see it."));
    m_neighboursTitle.set_visible(repeater);
    m_neighbours.set_visible(repeater);
    m_neighbours.set_text(ui::validUtf8(m_state.neighbours.empty() ? "\u2013" : m_state.neighbours));
}

void ServerWindow::login() {
    if (!m_node || m_state.loggingIn) return;
    corehost::login(m_node, m_password.get_text().raw());
}

void ServerWindow::sendCommand() {
    const std::string line = m_command.get_text().raw();
    if (line.find_first_not_of(' ') == std::string::npos || m_state.login != 2) return;
    if (m_history.empty() || m_history.back() != line) m_history.push_back(line);
    m_at = m_history.size();
    corehost::sendCommand(m_node, line);
    m_command.set_text("");
}

// Up and Down go through what was typed before.
bool ServerWindow::onEntryKey(GdkEventKey *e) {
    if (e->keyval == GDK_KEY_Up && m_at > 0) m_at--;
    else if (e->keyval == GDK_KEY_Down && m_at < m_history.size()) m_at++;
    else return e->keyval == GDK_KEY_Up || e->keyval == GDK_KEY_Down;
    m_command.set_text(m_at < m_history.size() ? ui::validUtf8(m_history[m_at]) : Glib::ustring());
    m_command.set_position(-1);
    return true;
}
