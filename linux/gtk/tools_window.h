// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// camillia-mc-gtk's Tools: the packets the radio hears (Live), the last ones'
// SNR and RSSI (Signal), how busy the channel is (Channel Use), and the
// servers in direct range (Discovery). The core sends corehost::ToolsState
// while it is open.
#include <gtkmm/box.h>
#include <gtkmm/button.h>
#include <gtkmm/drawingarea.h>
#include <gtkmm/headerbar.h>
#include <gtkmm/label.h>
#include <gtkmm/liststore.h>
#include <gtkmm/scrolledwindow.h>
#include <gtkmm/spinner.h>
#include <gtkmm/stack.h>
#include <gtkmm/stackswitcher.h>
#include <gtkmm/treeview.h>
#include <gtkmm/window.h>

#include <string>
#include <vector>

#include "core_host.h"

// A line of samples under a title and the latest of them.
class ChartArea : public Gtk::DrawingArea {
public:
    // [least, most]: the scale, which grows when a sample is off it.
    ChartArea(std::string title, std::string unit, double least, double most, double r, double g, double b);
    void setSamples(const std::vector<float> &samples);

private:
    bool on_draw(const Cairo::RefPtr<Cairo::Context> &cr) override;

    const std::string  m_title, m_unit;
    const double       m_least, m_most, m_r, m_g, m_b;
    std::vector<float> m_samples;
};

class ToolsWindow : public Gtk::Window {
public:
    explicit ToolsWindow(Gtk::Window &parent);

    // "live", "signal", "channel", "discovery".
    void open(const std::string &page);
    void setState(const corehost::ToolsState &t);

private:
    struct LiveColumns : Gtk::TreeModelColumnRecord {
        LiveColumns() { add(clock); add(type); add(who); add(route); add(signal); add(bytes); add(color); }
        Gtk::TreeModelColumn<Glib::ustring> clock, type, who, route, signal, color;
        Gtk::TreeModelColumn<int> bytes;
    };
    struct FoundColumns : Gtk::TreeModelColumnRecord {
        FoundColumns() { add(name); add(type); add(them); add(us); add(contact); }
        Gtk::TreeModelColumn<Glib::ustring> name, type, them, us, contact;
    };

    Gtk::HeaderBar     m_header;
    Gtk::StackSwitcher m_switcher;
    Gtk::Stack         m_pages;

    LiveColumns                  m_liveCol;
    Glib::RefPtr<Gtk::ListStore> m_liveStore;
    Gtk::Box            m_live{Gtk::ORIENTATION_VERTICAL, 6};
    Gtk::ScrolledWindow m_liveScroll;
    Gtk::TreeView       m_liveTable;
    Gtk::Label          m_liveNote;
    Gtk::Button         m_clear;
    bool                m_haveLive = false;
    uint32_t            m_liveSeq = 0;

    Gtk::Box   m_signal{Gtk::ORIENTATION_VERTICAL, 10};
    ChartArea  m_snr{"SNR", "dB", -20, 12, 0.35, 0.85, 0.95};
    ChartArea  m_rssi{"RSSI", "dBm", -130, -40, 0.98, 0.75, 0.35};
    Gtk::Box   m_channel{Gtk::ORIENTATION_VERTICAL, 10};
    ChartArea  m_util{"Channel use", "%", 0, 10, 0.45, 0.88, 0.55};
    ChartArea  m_tx{"Airtime sent", "%", 0, 2, 0.98, 0.55, 0.55};
    Gtk::Label m_radio;

    FoundColumns                 m_foundCol;
    Glib::RefPtr<Gtk::ListStore> m_foundStore;
    Gtk::Box            m_discovery{Gtk::ORIENTATION_VERTICAL, 6};
    Gtk::Box            m_scanBar{Gtk::ORIENTATION_HORIZONTAL, 8};
    Gtk::Button         m_scan;
    Gtk::Spinner        m_spinner;
    Gtk::Label          m_scanNote;
    Gtk::ScrolledWindow m_foundScroll;
    Gtk::TreeView       m_foundTable;
};
