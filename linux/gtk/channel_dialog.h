// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// camillia-mc-gtk's channel editor: one channel's kind, name and key, or a new
// one's, saved whole (corehost::saveChannel()) and closed once the core has
// saved it.
#include <gtkmm/button.h>
#include <gtkmm/comboboxtext.h>
#include <gtkmm/dialog.h>
#include <gtkmm/entry.h>
#include <gtkmm/grid.h>
#include <gtkmm/label.h>
#include <gtkmm/messagedialog.h>

#include <memory>
#include <string>

#include "core_host.h"

class ChannelDialog : public Gtk::Dialog {
public:
    ChannelDialog(Gtk::Window &parent, const corehost::ChannelSetting &channel);

    int slot() const { return m_channel.slot; }
    // What came of the save or the delete: closed, or why not.
    void result(const std::string &error);

private:
    corehost::ChannelSetting entered() const;
    void refresh();
    void save();
    void confirmDelete();
    void newKey();

    const corehost::ChannelSetting m_channel;   // as opened
    bool              m_waiting = false;
    Gtk::Grid         m_grid;
    Gtk::ComboBoxText m_kind;
    Gtk::Entry        m_name;
    Gtk::Label        m_keyLabel;
    Gtk::Entry        m_key;
    Gtk::Label        m_note;
    Gtk::Label        m_error;
    Gtk::Button       m_delete;
    Gtk::Button      *m_save = nullptr;
    std::unique_ptr<Gtk::MessageDialog> m_confirm;
};
