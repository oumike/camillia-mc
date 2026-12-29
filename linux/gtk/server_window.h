// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// camillia-mc-gtk's window on a repeater or room server: the login, its
// status, a repeater's neighbours, and a repeater's terminal, which the
// sidebar leaves out as the LVGL app does.
#include <gtkmm/box.h>
#include <gtkmm/button.h>
#include <gtkmm/entry.h>
#include <gtkmm/headerbar.h>
#include <gtkmm/label.h>
#include <gtkmm/paned.h>
#include <gtkmm/scrolledwindow.h>
#include <gtkmm/textview.h>
#include <gtkmm/window.h>

#include <string>
#include <vector>

#include "core_host.h"

class ServerWindow : public Gtk::Window {
public:
    explicit ServerWindow(Gtk::Window &parent);

    void open(uint64_t node, const std::string &name);
    void setState(const corehost::ServerState &s);

private:
    void login();
    void sendCommand();
    bool onEntryKey(GdkEventKey *e);
    void refresh();

    corehost::ServerState    m_state;
    uint64_t                 m_node = 0;
    std::vector<std::string> m_history;   // the commands typed, oldest first
    size_t                   m_at = 0;

    Gtk::HeaderBar m_header;
    Gtk::Button    m_refresh;
    Gtk::Box       m_page{Gtk::ORIENTATION_VERTICAL, 10};
    Gtk::Box       m_loginBox{Gtk::ORIENTATION_HORIZONTAL, 6};
    Gtk::Entry     m_password;
    Gtk::Button    m_loginButton;
    Gtk::Label     m_error;
    Gtk::Paned     m_paned{Gtk::ORIENTATION_HORIZONTAL};
    Gtk::Box       m_terminal{Gtk::ORIENTATION_VERTICAL, 6};
    Gtk::ScrolledWindow m_logScroll;
    Gtk::TextView  m_log;
    Gtk::Box       m_commandBox{Gtk::ORIENTATION_HORIZONTAL, 6};
    Gtk::Entry     m_command;
    Gtk::Button    m_send;
    Gtk::ScrolledWindow m_reportScroll;
    Gtk::Box       m_report{Gtk::ORIENTATION_VERTICAL, 6};
    Gtk::Label     m_statusTitle, m_status, m_neighboursTitle, m_neighbours;
    Glib::RefPtr<Gtk::TextTag> m_mineTag, m_clockTag;
};
