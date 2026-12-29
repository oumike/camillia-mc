// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// camillia-mc-gtk's window, after a boot screen while the core starts: Home
// (HomeView); Chats, the channels and the conversations with contacts down the
// side and the one picked beside them; and Contacts (NodeView), switched
// between in the header bar. Its menu sends an advert and opens the Tools
// (ToolsWindow), the Node Map (MapWindow) and Preferences (PrefsWindow); a
// server's contact opens its window (ServerWindow). From camillia-mt's.
#include <giomm/simpleaction.h>
#include <gtkmm/applicationwindow.h>
#include <gtkmm/box.h>
#include <gtkmm/gesturemultipress.h>
#include <gtkmm/headerbar.h>
#include <gtkmm/infobar.h>
#include <gtkmm/label.h>
#include <gtkmm/listbox.h>
#include <gtkmm/menubutton.h>
#include <gtkmm/messagedialog.h>
#include <gtkmm/paned.h>
#include <gtkmm/popover.h>
#include <gtkmm/scrolledwindow.h>
#include <gtkmm/spinner.h>
#include <gtkmm/stack.h>
#include <gtkmm/stackswitcher.h>

#include <memory>
#include <string>
#include <vector>

#include "chat_view.h"
#include "core_host.h"
#include "home_view.h"
#include "map_window.h"
#include "node_view.h"
#include "notifier.h"
#include "prefs_window.h"
#include "server_window.h"
#include "tools_window.h"

class ConversationRow;

class MainWindow : public Gtk::ApplicationWindow {
public:
    MainWindow();
    ~MainWindow() override;
    // An event from the core, on the GTK main thread.
    void apply(const corehost::CoreEvent &ev);
    // A conversation, brought up from a notification's Open.
    void openConversation(const corehost::ConversationId &conv);
    // As the app ends.
    void withdrawNotifications();

private:
    bool chatsShown();
    void viewChanged();
    // The conversation as being read, or not, to the core and the notifications.
    void sendView();
    void showTitle();
    void showSubtitle();
    void showAttention();
    bool onKey(GdkEventKey *e);
    // The sidebar made to match m_channels and m_directs.
    void syncSidebar();
    void selectConversation(const corehost::ConversationId &conv, const std::string &name);
    void showConversation(const corehost::ConversationId &conv);
    void showPreferences();
    void showTools(const std::string &page);
    void showServer(uint64_t node);
    void showApproval(const std::string &ip);
    // Made when first opened, with the nodes as they are.
    MapWindow &mapWindow();
    // A note under the header bar, over every view: one that went well goes by
    // itself; an error stays until closed.
    void showNotice(const std::string &text, bool error);
    // The conversations to the header bar's button, or back beside the chat.
    void setNarrow(bool narrow);

    Gtk::HeaderBar     m_header;
    Gtk::StackSwitcher m_switcher;
    Gtk::MenuButton    m_menuButton;
    Gtk::MenuButton    m_sideButton;   // the conversations, while narrow
    Gtk::Popover       m_sidePopover;
    std::vector<Glib::RefPtr<Gio::SimpleAction>> m_meshActions;   // enabled once the radio runs
    Glib::RefPtr<Gio::SimpleAction> m_prefsAction;                // once there are settings
    Gtk::Stack     m_stack;
    Gtk::Box       m_boot{Gtk::ORIENTATION_VERTICAL, 12};
    Gtk::Spinner   m_spinner;
    Gtk::Label     m_bootTitle;
    Gtk::Label     m_bootStep;
    Gtk::Box       m_main{Gtk::ORIENTATION_VERTICAL};   // m_notice over m_views
    Gtk::InfoBar   m_notice;
    Gtk::Label     m_noticeText;
    sigc::connection m_noticeTimer;
    Gtk::Stack     m_views;   // Home, Chats (m_paned) and Contacts
    Gtk::Paned     m_paned{Gtk::ORIENTATION_HORIZONTAL};
    Gtk::ScrolledWindow m_sideScroll;
    Gtk::ListBox   m_sidebar;
    Glib::RefPtr<Gtk::GestureMultiPress> m_sideClick;   // a conversation picked in the narrow popover
    ChatView       m_chat;
    NodeView       m_nodes;
    HomeView       m_home;

    bool        m_started = false;
    bool        m_narrow = false;   // m_sideScroll in m_sidePopover, not m_paned
    bool        m_narrowPending = false;
    int         m_sidePosition = 220;
    bool        m_chatsSeen = false;
    bool        m_nodesSeen = false;
    std::string m_self;
    bool        m_radioReady = false;
    corehost::NodesChanged   m_lastNodes;   // as last sent
    corehost::ConversationId m_conv;
    bool                     m_haveConv = false;
    std::string              m_convTitle;   // the header bar's, in Chats
    bool                     m_wantConv = false;   // shown once it is listed
    corehost::ConversationId m_wanted;
    std::vector<corehost::ChannelInfo> m_channels;   // as last sent
    std::vector<corehost::DirectInfo>  m_directs;    // as last sent
    bool m_updatingSidebar = false;
    // The sidebar's rows, owned here like ChatView's.
    std::vector<std::unique_ptr<ConversationRow>> m_rows;
    std::vector<corehost::Setting>   m_settings;          // as last sent
    corehost::ChannelSettingsChanged m_channelSettings;   // as last sent
    std::unique_ptr<PrefsWindow>  m_prefs;    // each made when first opened
    std::unique_ptr<ToolsWindow>  m_tools;
    std::unique_ptr<MapWindow>    m_map;
    std::unique_ptr<ServerWindow> m_server;
    std::unique_ptr<Gtk::MessageDialog> m_approval;
    Notifier m_notifier;
};
