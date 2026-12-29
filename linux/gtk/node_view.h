// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// camillia-mc-gtk's Contacts: every contact, and the nodes heard whose adverts
// were not added, in a table that sorts, searches and filters by type; and
// beside it the one picked, with what can be done with it.
#include <gtkmm/box.h>
#include <gtkmm/button.h>
#include <gtkmm/checkbutton.h>
#include <gtkmm/comboboxtext.h>
#include <gtkmm/flowbox.h>
#include <gtkmm/grid.h>
#include <gtkmm/label.h>
#include <gtkmm/liststore.h>
#include <gtkmm/messagedialog.h>
#include <gtkmm/paned.h>
#include <gtkmm/scrolledwindow.h>
#include <gtkmm/searchentry.h>
#include <gtkmm/treemodelfilter.h>
#include <gtkmm/treemodelsort.h>
#include <gtkmm/treeview.h>

#include <memory>
#include <string>
#include <vector>

#include "core_host.h"

class NodeView : public Gtk::Box {
public:
    NodeView();
    ~NodeView() override;

    void setNodes(const corehost::NodesChanged &n);
    void setNarrow(bool narrow);
    void focusSearch() { m_search.grab_focus(); }
    void focusTable() { m_table.grab_focus(); }

    // Message, and a server's Open.
    sigc::signal<void, uint64_t> &signal_message() { return m_messageSignal; }
    sigc::signal<void, uint64_t> &signal_server() { return m_serverSignal; }
    sigc::signal<void, uint64_t, std::string> &signal_locate() { return m_locateSignal; }

private:
    struct Columns : Gtk::TreeModelColumnRecord {
        Columns() { add(id); add(star); add(name); add(type); add(heard); add(heardText); add(hops); add(route);
                    add(distance); add(distanceText); add(kind); }
        Gtk::TreeModelColumn<guint64>       id;
        Gtk::TreeModelColumn<Glib::ustring> star, name, type, heardText, route, distanceText;
        Gtk::TreeModelColumn<guint>         heard;
        Gtk::TreeModelColumn<int>           hops, kind;
        Gtk::TreeModelColumn<double>        distance;
    };
    void fill(const Gtk::TreeRow &row, const corehost::NodeInfo &n);
    bool wanted(const Gtk::TreeModel::const_iterator &it) const;
    const corehost::NodeInfo *find(uint64_t id) const;
    void onSelected();
    void showDetail();
    void open(const corehost::NodeInfo &n);
    void confirmDelete();
    bool typing(GdkEventKey *e);

    Columns m_col;
    Glib::RefPtr<Gtk::ListStore>       m_store;
    Glib::RefPtr<Gtk::TreeModelFilter> m_filter;
    Glib::RefPtr<Gtk::TreeModelSort>   m_sort;
    corehost::NodesChanged m_nodes;
    uint64_t m_selected = 0;
    bool     m_updating = false;

    Gtk::Box          m_bar{Gtk::ORIENTATION_HORIZONTAL, 6};
    Gtk::SearchEntry  m_search;
    Gtk::ComboBoxText m_show;
    Gtk::Label        m_count;
    Gtk::Paned          m_paned{Gtk::ORIENTATION_HORIZONTAL};
    Gtk::ScrolledWindow m_tableScroll, m_paneScroll;
    Gtk::TreeView       m_table;
    std::vector<Gtk::TreeViewColumn *> m_wide;   // hidden while narrow

    Gtk::Box    m_pane{Gtk::ORIENTATION_VERTICAL, 8};
    Gtk::Label  m_none;
    Gtk::Box    m_detail{Gtk::ORIENTATION_VERTICAL, 8};
    Gtk::Label  m_name, m_type;
    Gtk::FlowBox m_buttons;
    Gtk::Button m_open, m_message, m_locateButton, m_star, m_reset, m_add, m_delete;
    Gtk::Grid   m_fields;
    Gtk::Label  m_key, m_heard, m_route, m_position, m_login;
    Gtk::Label *m_loginTitle = nullptr;
    Gtk::Label  m_telemTitle;
    Gtk::CheckButton m_battery, m_location, m_environment;
    std::unique_ptr<Gtk::MessageDialog> m_confirm;
    sigc::signal<void, uint64_t> m_messageSignal, m_serverSignal;
    sigc::signal<void, uint64_t, std::string> m_locateSignal;
    sigc::connection m_clock;
};
