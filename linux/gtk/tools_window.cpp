// SPDX-License-Identifier: GPL-3.0-or-later
#include "tools_window.h"

#include <gdk/gdkkeysyms.h>
#include <gdkmm/display.h>
#include <gdkmm/monitor.h>

#include <algorithm>
#include <cmath>

#include "ui_util.h"

namespace {

using corehost::ToolsState;

std::string dB(float v) {
    char buf[16];
    snprintf(buf, sizeof buf, "%.1f dB", (double)v);
    return buf;
}

// A packet's colour, by what it is (PAYLOAD_TYPE_*), readable on the live
// feed's dark canvas.
const char *kindColor(int kind) {
    switch (kind) {
    case 2: return "#8fe3a2";            // a direct message
    case 3: return "#9fb4d8";            // an ACK
    case 4: return "#5fe0e8";            // an advert
    case 5: case 6: return "#ffd27a";    // a channel's
    case 8: return "#c7a6ff";            // a path
    default: return "#d9e8ff";
    }
}

void column(Gtk::TreeView &view, const char *title, const Gtk::TreeModelColumnBase &text,
            const Gtk::TreeModelColumnBase *color, bool expand) {
    auto *cell = Gtk::manage(new Gtk::CellRendererText);
    auto *col = Gtk::manage(new Gtk::TreeViewColumn(title, *cell));
    col->add_attribute(*cell, "text", text);
    if (color) col->add_attribute(*cell, "foreground", *color);
    if (expand) cell->property_ellipsize() = Pango::ELLIPSIZE_END;
    col->set_expand(expand);
    col->set_resizable(true);
    view.append_column(*col);
}

}  // namespace

ChartArea::ChartArea(std::string title, std::string unit, double least, double most, double r, double g, double b)
    : m_title(std::move(title)), m_unit(std::move(unit)), m_least(least), m_most(most), m_r(r), m_g(g), m_b(b) {
    set_size_request(240, 110);
    set_vexpand(true);
}

void ChartArea::setSamples(const std::vector<float> &samples) {
    if (samples == m_samples) return;
    m_samples = samples;
    queue_draw();
}

bool ChartArea::on_draw(const Cairo::RefPtr<Cairo::Context> &cr) {
    const double w = get_allocated_width(), h = get_allocated_height();
    cr->set_source_rgb(0.055, 0.157, 0.357);   // the LVGL charts' canvas
    cr->paint();
    double lo = m_least, hi = m_most;
    for (float v : m_samples) {
        lo = std::min(lo, (double)v);
        hi = std::max(hi, (double)v);
    }
    const auto text = [&](const std::string &s, double x, double y, bool right) {
        auto layout = create_pango_layout(s);
        int tw = 0, th = 0;
        layout->get_pixel_size(tw, th);
        cr->move_to(right ? x - tw : x, y);
        layout->show_in_cairo_context(cr);
        return th;
    };
    const auto value = [this](double v) {
        char buf[32];
        snprintf(buf, sizeof buf, "%.1f %s", v, m_unit.c_str());
        return std::string(buf);
    };
    cr->set_source_rgb(0.85, 0.91, 1.0);
    const double top = 8 + text(m_title, 10, 6, false) + 4;
    text(m_samples.empty() ? "No samples yet" : value(m_samples.back()), w - 10, 6, true);
    const double left = 70, right = w - 10, bottom = h - 10;
    if (right <= left || bottom <= top) return true;
    cr->set_line_width(1);
    for (int i = 0; i <= 2; i++) {
        const double y = std::floor(top + (bottom - top) * i / 2) + 0.5;
        cr->set_source_rgba(0.65, 0.78, 1.0, 0.25);
        cr->move_to(left, y);
        cr->line_to(right, y);
        cr->stroke();
        cr->set_source_rgba(0.65, 0.78, 1.0, 0.9);
        char buf[16];
        snprintf(buf, sizeof buf, "%.4g", hi - (hi - lo) * i / 2);
        text(buf, left - 8, std::min(y - 8, h - 18), true);
    }
    if (m_samples.empty()) return true;
    const double step = (right - left) / (ToolsState::kSamples - 1);
    const double x0 = right - step * (double)(m_samples.size() - 1);
    const auto yOf = [&](float v) { return bottom - ((double)v - lo) / (hi - lo) * (bottom - top); };
    cr->set_source_rgb(m_r, m_g, m_b);
    cr->set_line_width(2);
    for (size_t i = 0; i < m_samples.size(); i++) {
        const double x = x0 + step * (double)i;
        if (i) cr->line_to(x, yOf(m_samples[i]));
        else cr->move_to(x, yOf(m_samples[i]));
    }
    cr->stroke();
    cr->arc(right, yOf(m_samples.back()), 3, 0, 2 * M_PI);
    cr->fill();
    return true;
}

ToolsWindow::ToolsWindow(Gtk::Window &parent) {
    set_title("Tools");
    set_transient_for(parent);
    m_header.set_show_close_button(true);
    m_switcher.set_stack(m_pages);
    m_header.set_custom_title(m_switcher);
    set_titlebar(m_header);

    m_liveStore = Gtk::ListStore::create(m_liveCol);
    m_liveTable.set_model(m_liveStore);
    m_liveTable.set_enable_search(false);
    m_liveTable.get_style_context()->add_class("cam-live");
    column(m_liveTable, "Time", m_liveCol.clock, &m_liveCol.color, false);
    column(m_liveTable, "Packet", m_liveCol.type, &m_liveCol.color, false);
    column(m_liveTable, "From", m_liveCol.who, &m_liveCol.color, true);
    column(m_liveTable, "Route", m_liveCol.route, &m_liveCol.color, false);
    column(m_liveTable, "Signal", m_liveCol.signal, &m_liveCol.color, false);
    column(m_liveTable, "Bytes", m_liveCol.bytes, &m_liveCol.color, false);
    m_liveScroll.set_policy(Gtk::POLICY_AUTOMATIC, Gtk::POLICY_AUTOMATIC);
    m_liveScroll.add(m_liveTable);
    m_clear.set_label("Clear");
    m_clear.signal_clicked().connect([] { corehost::clearLive(); });
    m_liveNote.get_style_context()->add_class("cam-dim");
    m_liveNote.set_xalign(0.0f);
    auto *liveBar = Gtk::manage(new Gtk::Box(Gtk::ORIENTATION_HORIZONTAL, 8));
    liveBar->pack_start(m_liveNote, true, true);
    liveBar->pack_end(m_clear, false, false);
    m_live.pack_start(m_liveScroll, true, true);
    m_live.pack_start(*liveBar, false, false);

    m_signal.pack_start(m_snr, true, true);
    m_signal.pack_start(m_rssi, true, true);
    m_radio.set_xalign(0.0f);
    m_radio.set_line_wrap(true);
    m_radio.set_selectable(true);
    m_radio.set_can_focus(false);
    m_radio.get_style_context()->add_class("cam-dim");
    m_channel.pack_start(m_util, true, true);
    m_channel.pack_start(m_tx, true, true);
    m_channel.pack_start(m_radio, false, false);

    m_scan.set_label("Scan");
    m_scan.get_style_context()->add_class("suggested-action");
    m_scan.signal_clicked().connect([] { corehost::discover(); });
    m_scanNote.set_xalign(0.0f);
    m_scanNote.set_line_wrap(true);
    m_scanNote.get_style_context()->add_class("cam-dim");
    m_scanBar.pack_start(m_scan, false, false);
    m_scanBar.pack_start(m_spinner, false, false);
    m_scanBar.pack_start(m_scanNote, true, true);
    m_foundStore = Gtk::ListStore::create(m_foundCol);
    m_foundTable.set_model(m_foundStore);
    m_foundTable.set_enable_search(false);
    column(m_foundTable, "Name", m_foundCol.name, nullptr, true);
    column(m_foundTable, "Type", m_foundCol.type, nullptr, false);
    column(m_foundTable, "Hears us", m_foundCol.them, nullptr, false);
    column(m_foundTable, "We hear it", m_foundCol.us, nullptr, false);
    column(m_foundTable, "Contact", m_foundCol.contact, nullptr, false);
    m_foundScroll.set_policy(Gtk::POLICY_AUTOMATIC, Gtk::POLICY_AUTOMATIC);
    m_foundScroll.add(m_foundTable);
    m_discovery.pack_start(m_scanBar, false, false);
    m_discovery.pack_start(m_foundScroll, true, true);

    for (Gtk::Box *page : {&m_live, &m_signal, &m_channel, &m_discovery})
        page->get_style_context()->add_class("cam-tools-page");
    m_pages.add(m_live, "live", "Live");
    m_pages.add(m_signal, "signal", "Signal");
    m_pages.add(m_channel, "channel", "Channel Use");
    m_pages.add(m_discovery, "discovery", "Discovery");
    add(m_pages);

    signal_delete_event().connect([this](GdkEventAny *) {
        hide();
        return true;
    });
    signal_hide().connect([] { corehost::closeTools(); });
    signal_key_press_event().connect([this](GdkEventKey *e) {
        if (e->keyval != GDK_KEY_Escape) return false;
        hide();
        return true;
    });
    int width = 760, height = 460;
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

void ToolsWindow::open(const std::string &page) {
    m_haveLive = false;
    corehost::openTools();
    m_pages.set_visible_child(page);
    present();
}

void ToolsWindow::setState(const ToolsState &t) {
    m_snr.setSamples(t.snr);
    m_rssi.setSamples(t.rssi);
    m_util.setSamples(t.chUtil);
    m_tx.setSamples(t.airTx);
    if (m_radio.get_text() != t.radio) m_radio.set_text(t.radio);

    if (!m_haveLive || t.liveSeq != m_liveSeq) {
        m_haveLive = true;
        m_liveSeq = t.liveSeq;
        m_liveStore->clear();
        for (const ToolsState::Packet &p : t.live) {
            auto row = *m_liveStore->append();
            row[m_liveCol.clock] = p.clock;
            row[m_liveCol.type] = p.type;
            row[m_liveCol.who] = ui::validUtf8(p.who.empty() ? "\u2013" : p.who);
            row[m_liveCol.route] = std::string(p.flood ? "Flood" : "Direct") +
                                   (p.hops ? ", " + std::to_string(p.hops) + (p.hops == 1 ? " hop" : " hops") : "");
            row[m_liveCol.signal] = std::to_string(p.rssi) + " dBm, " + dB(p.snr);
            row[m_liveCol.bytes] = p.bytes;
            row[m_liveCol.color] = kindColor(p.kind);
        }
        m_liveNote.set_text(t.live.empty() ? "Nothing heard yet." : "The last " + std::to_string(t.live.size()) +
                                                                        " packets, newest first.");
    }

    if (t.scanning) m_spinner.start();
    else m_spinner.stop();
    m_scan.set_sensitive(!t.scanning);
    m_scanNote.set_text(t.scanFailed   ? "The radio could not send the request."
                        : t.scanning   ? "Listening for answers\u2026"
                        : !t.scanned   ? "Asks the repeaters, rooms and sensors in direct range to answer."
                        : t.found.empty() ? "No one answered."
                                          : std::to_string(t.found.size()) + " answered.");
    m_foundStore->clear();
    for (const ToolsState::Found &f : t.found) {
        auto row = *m_foundStore->append();
        row[m_foundCol.name] = ui::validUtf8(f.name);
        row[m_foundCol.type] = ui::typeName(f.type);
        row[m_foundCol.them] = dB(f.snrThem);
        row[m_foundCol.us] = dB(f.snrUs);
        row[m_foundCol.contact] = f.contact ? "Yes" : "No";
    }
}
