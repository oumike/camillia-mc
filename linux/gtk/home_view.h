// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// camillia-mc-gtk's Home: this node, what is new, the mesh and the
// connections, as the LVGL dashboard sums them up. Its buttons open the rest.
#include <gtkmm/box.h>
#include <gtkmm/button.h>
#include <gtkmm/flowbox.h>
#include <gtkmm/label.h>
#include <gtkmm/scrolledwindow.h>

#include <string>
#include <vector>

#include "core_host.h"

class HomeView : public Gtk::ScrolledWindow {
public:
    HomeView();

    void setState(const corehost::HomeState &h);
    void setChannels(const std::vector<corehost::ChannelInfo> &c);
    void setDirects(const std::vector<corehost::DirectInfo> &d);

    sigc::signal<void, corehost::ConversationId> &signal_conversation() { return m_conversation; }
    sigc::signal<void> &signal_contacts() { return m_contactsSignal; }
    sigc::signal<void, std::string> &signal_tool() { return m_tool; }

private:
    Gtk::Box &card(const char *title);
    void showUnread();

    Gtk::Box     m_page{Gtk::ORIENTATION_VERTICAL, 12};
    Gtk::Label   m_name, m_key;
    Gtk::FlowBox m_cards;
    Gtk::Label   m_radio;
    Gtk::Button  m_near, m_flood;
    Gtk::Box     m_unread{Gtk::ORIENTATION_VERTICAL, 4};
    Gtk::Label   m_mesh;
    Gtk::Button  m_contacts, m_live;
    Gtk::Label   m_links;
    std::vector<corehost::ChannelInfo> m_channels;
    std::vector<corehost::DirectInfo>  m_directs;
    sigc::signal<void, corehost::ConversationId> m_conversation;
    sigc::signal<void> m_contactsSignal;
    sigc::signal<void, std::string> m_tool;
};
