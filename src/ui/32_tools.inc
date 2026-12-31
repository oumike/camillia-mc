// SPDX-License-Identifier: GPL-3.0-or-later
// Part of main_lvgl.cpp: Tools -- a grid of radio tools (Channel util, Signal,
// Discovery) and the screens they open.
// Included in order from main_lvgl.cpp as one translation unit; not built on its own.

// ── Sampling ─────────────────────────────────────────────────────────────────
// The charts plot what the radio did while they were closed too, so sampling
// runs from the UI tick whatever is on screen.
static constexpr uint32_t kToolsUtilSampleMs = 10000;
static constexpr uint32_t kToolsSignalPollMs = 1000;

static void chartPushSample(ChartHist &h, float value) {
    if (h.count < ChartHist::CAP) {
        h.v[(h.head + h.count) % ChartHist::CAP] = value;
        h.count++;
    } else {
        h.v[h.head] = value;
        h.head = (h.head + 1) % ChartHist::CAP;
    }
    h.lastVal = value;
    h.hasLast = true;
    h.seq++;
}

// index 0 = oldest, count-1 = newest.
static float chartSampleAt(const ChartHist &h, int index) {
    if (index < 0 || index >= h.count) return 0.0f;
    return h.v[(h.head + index) % ChartHist::CAP];
}

static void toolsSampleTick() {
    static bool primed = false;
    static uint32_t utilAt = 0, pollAt = 0;
    static uint32_t prevTx = 0, prevRx = 0, prevRecv = 0;
    const uint32_t now = millis();
    if (primed && now - pollAt < kToolsSignalPollMs) return;
    pollAt = now;

    McRadioStats st;
    the_mesh.radioStats(st);
    if (!primed) {
        primed = true;
        utilAt = now;
        prevTx = st.txAirMs;
        prevRx = st.rxAirMs;
        prevRecv = st.pktsRecv;
        return;
    }
    if (st.pktsRecv != prevRecv) {
        prevRecv = st.pktsRecv;
        chartPushSample(s_snrHist, st.lastSnr);
        chartPushSample(s_rssiHist, st.lastRssi);
    }
    const uint32_t dt = now - utilAt;
    if (dt >= kToolsUtilSampleMs) {
        chartPushSample(s_chUtilHist, mcAirPct(prevRx + prevTx, st.rxAirMs + st.txAirMs, dt));
        chartPushSample(s_airUtilHist, mcAirPct(prevTx, st.txAirMs, dt));
        prevTx = st.txAirMs;
        prevRx = st.rxAirMs;
        utilAt = now;
    }
}

// ── Shared screen pieces ─────────────────────────────────────────────────────
// Quick settings is a tool on the boards with no swipe to open it by.
#define TOOLS_HAS_QUICK (defined(DEVICE_TLORA_PAGER_TFT) || defined(DEVICE_M9))
static lv_obj_t *s_toolsBtns[5] = {};
static int s_toolsSel = 0;
static lv_obj_t *s_signalInfoLabel = nullptr;
static uint32_t s_signalInfoAt = 0;

static lv_obj_t *s_discoveryList = nullptr;
static lv_obj_t *s_discoveryStatus = nullptr;
static int s_discoverySel = 0;
static uint32_t s_discoveryRenderedSeq = 0;
static uint32_t s_discoveryStartedMs = 0;
static bool s_discoverySendFailed = false;
// Repeaters answer after a random delay of a few seconds.
static constexpr uint32_t kDiscoveryListenMs = 12000;

static lv_obj_t *toolsScreen() {
    lv_obj_t *m = lv_obj_create(s_rootScreen);
    lv_obj_set_size(m, lv_disp_get_hor_res(NULL), lv_disp_get_ver_res(NULL));
    lv_obj_align(m, LV_ALIGN_CENTER, 0, 0);
    lv_obj_clear_flag(m, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(m, lv_color_hex(0x0E285B), 0);
    lv_obj_set_style_bg_opa(m, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(m, 0, 0);
    lv_obj_set_style_radius(m, 0, 0);
    lv_obj_set_style_pad_all(m, 4, 0);
    lv_obj_set_style_pad_row(m, 4, 0);
    lv_obj_set_flex_flow(m, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(m, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    return m;
}

static lv_obj_t *toolsHint(lv_obj_t *m, const char *text) {
    lv_obj_t *hint = lv_label_create(m);
    lv_obj_set_width(hint, lv_pct(100));
    lv_obj_set_style_text_font(hint, &lv_font_montserrat_10, 0);
    lv_obj_set_style_text_color(hint, lv_color_hex(0xA7C7FF), 0);
    lv_label_set_long_mode(hint, LV_LABEL_LONG_DOT);
    lv_label_set_text(hint, text);
    return hint;
}

static void toolsFinishScreen(lv_obj_t *m) {
#if UI_TOUCH_NAV_BAR
    appendHeltecBottomNav(m, HELTEC_NAV_TOOLS);
#else
    (void)m;
#endif
}

// ── Charts (ported from camillia-mt) ─────────────────────────────────────────
static int16_t chartClampInt(float v, int16_t lo, int16_t hi) {
    if (v < (float)lo) return lo;
    if (v > (float)hi) return hi;
    return (int16_t)lroundf(v);
}

// LVGL 9 has no chart axis labels, so a standalone lv_scale sits beside the
// plot with its tick text up front. lv_scale draws vertical ticks bottom-up,
// so labels[0] is the range minimum.
static lv_obj_t *makeChartYScale(lv_obj_t *parent, lv_scale_mode_t mode,
                                 int32_t width, int32_t rangeMin, int32_t rangeMax,
                                 const char **labels) {
    lv_obj_t *scale = lv_scale_create(parent);
    lv_obj_remove_style_all(scale);
    lv_obj_set_width(scale, width);
    lv_obj_set_height(scale, lv_pct(100));
    lv_obj_clear_flag(scale, LV_OBJ_FLAG_SCROLLABLE);
    lv_scale_set_mode(scale, mode);
    lv_scale_set_range(scale, rangeMin, rangeMax);
    lv_scale_set_total_tick_count(scale, 9);
    lv_scale_set_major_tick_every(scale, 2);
    lv_scale_set_label_show(scale, true);
    lv_scale_set_text_src(scale, labels);
    lv_obj_set_style_line_color(scale, lv_color_hex(0x335D9D), LV_PART_MAIN);
    lv_obj_set_style_line_width(scale, 1, LV_PART_MAIN);
    lv_obj_set_style_line_color(scale, lv_color_hex(0x335D9D), LV_PART_ITEMS);
    lv_obj_set_style_line_width(scale, 1, LV_PART_ITEMS);
    lv_obj_set_style_length(scale, 2, LV_PART_ITEMS);
    lv_obj_set_style_line_color(scale, lv_color_hex(0xA7C7FF), LV_PART_INDICATOR);
    lv_obj_set_style_line_width(scale, 1, LV_PART_INDICATOR);
    lv_obj_set_style_length(scale, 4, LV_PART_INDICATOR);
    lv_obj_set_style_text_font(scale, &lv_font_montserrat_10, LV_PART_INDICATOR);
    lv_obj_set_style_text_color(scale, lv_color_hex(0xA7C7FF), LV_PART_INDICATOR);
    lv_obj_set_style_pad_left(scale, 3, LV_PART_INDICATOR);
    lv_obj_set_style_pad_right(scale, 3, LV_PART_INDICATOR);
    return scale;
}

// The scale is the chart's sibling: inset it by the chart's border and
// padding so its ticks line up with the grid.
static void syncChartScalePads(lv_obj_t *scale, lv_obj_t *chart) {
    if (!scale || !chart) return;
    const int32_t border = lv_obj_get_style_border_width(chart, LV_PART_MAIN);
    lv_obj_set_style_pad_top(scale, lv_obj_get_style_pad_top(chart, LV_PART_MAIN) + border,
                             LV_PART_MAIN);
    lv_obj_set_style_pad_bottom(scale, lv_obj_get_style_pad_bottom(chart, LV_PART_MAIN) + border,
                                LV_PART_MAIN);
}

static lv_obj_t *makeChartRow(lv_obj_t *parent) {
    lv_obj_t *row = lv_obj_create(parent);
    lv_obj_remove_style_all(row);
    lv_obj_set_width(row, lv_pct(100));
    lv_obj_set_flex_grow(row, 1);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    return row;
}

#if !HAS_UI_THEMES
// Without colours the first series is a solid line and the second a dashed one.
static void stylePaperChartSeries(lv_event_t *e) {
    lv_draw_task_t *task = lv_event_get_draw_task(e);
    if (!task || lv_draw_task_get_type(task) != LV_DRAW_TASK_TYPE_LINE) return;
    lv_draw_line_dsc_t *line = (lv_draw_line_dsc_t *)lv_draw_task_get_draw_dsc(task);
    if (!line || line->base.part != LV_PART_ITEMS) return;
    const bool first = line->base.id1 == 0;
    line->color = paperInk();
    line->width = first ? 2 : 1;
    line->dash_width = first ? 0 : 4;
    line->dash_gap = first ? 0 : 3;
}
#endif

static lv_obj_t *makeToolsChart(lv_obj_t *row) {
    lv_obj_t *c = lv_chart_create(row);
    lv_obj_set_height(c, lv_pct(100));
    lv_obj_set_flex_grow(c, 1);
    lv_chart_set_type(c, LV_CHART_TYPE_LINE);
    lv_chart_set_point_count(c, ChartHist::CAP);
    lv_chart_set_div_line_count(c, 5, 6);
    lv_chart_set_update_mode(c, LV_CHART_UPDATE_MODE_SHIFT);
    lv_obj_set_style_size(c, 0, 0, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(c, lv_color_hex(0x0F2A5C), 0);
    lv_obj_set_style_bg_opa(c, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(c, lv_color_hex(0x335D9D), 0);
    lv_obj_set_style_border_width(c, 1, 0);
    lv_obj_set_style_line_color(c, lv_color_hex(0x335D9D), LV_PART_MAIN);
    lv_obj_set_style_line_opa(c, LV_OPA_40, LV_PART_MAIN);
#if !HAS_UI_THEMES
    lv_obj_set_style_line_width(c, 1, LV_PART_MAIN);
    lv_obj_set_style_line_dash_width(c, 1, LV_PART_MAIN);   // a dotted grid
    lv_obj_set_style_line_dash_gap(c, 3, LV_PART_MAIN);
    lv_obj_add_event_cb(c, stylePaperChartSeries, LV_EVENT_DRAW_TASK_ADDED, nullptr);
    lv_obj_add_flag(c, LV_OBJ_FLAG_SEND_DRAW_TASK_EVENTS);
#endif
    return c;
}

// Newest sample on the right.
static void chartFillSeries(lv_obj_t *chart, lv_chart_series_t *series, const ChartHist &h,
                            int16_t lo, int16_t hi) {
    if (!series) return;
    const int offset = ChartHist::CAP - h.count;
    for (int i = 0; i < ChartHist::CAP; i++) {
        const int idx = i - offset;
        lv_chart_set_value_by_id(chart, series, i,
                                 idx >= 0 ? chartClampInt(chartSampleAt(h, idx), lo, hi)
                                          : LV_CHART_POINT_NONE);
    }
}

static void chartStats(const ChartHist &h, float &avg, float &mn, float &mx) {
    float sum = 0.0f;
    mn = 1000.0f;
    mx = -1000.0f;
    for (int i = 0; i < h.count; i++) {
        const float s = chartSampleAt(h, i);
        sum += s;
        if (s < mn) mn = s;
        if (s > mx) mx = s;
    }
    if (h.count == 0) mn = mx = 0.0f;
    avg = h.count > 0 ? sum / h.count : 0.0f;
}

static void refreshChUtilChart(bool force) {
    if (!s_chUtilChartModal || !lvObjValid(s_chUtilChart)) return;
    if (!force && s_chUtilRenderedSeq == s_chUtilHist.seq &&
        s_airUtilRenderedSeq == s_airUtilHist.seq) {
        return;
    }
    chartFillSeries(s_chUtilChart, s_chUtilSeries, s_chUtilHist, 0, 100);
    chartFillSeries(s_chUtilChart, s_airUtilSeries, s_airUtilHist, 0, 100);
    lv_chart_refresh(s_chUtilChart);
    s_chUtilRenderedSeq = s_chUtilHist.seq;
    s_airUtilRenderedSeq = s_airUtilHist.seq;

    if (!lvObjValid(s_chUtilStatsLabel)) return;
    char chCur[16] = "--", airCur[16] = "--";
    if (s_chUtilHist.hasLast) snprintf(chCur, sizeof(chCur), "%.1f%%", (double)s_chUtilHist.lastVal);
    if (s_airUtilHist.hasLast) snprintf(airCur, sizeof(airCur), "%.1f%%", (double)s_airUtilHist.lastVal);
    float chAvg, chMin, chMax, airAvg, airMin, airMax;
    chartStats(s_chUtilHist, chAvg, chMin, chMax);
    chartStats(s_airUtilHist, airAvg, airMin, airMax);
    char text[160];
    snprintf(text, sizeof(text),
             TR("ChUtil  cur %s  avg %.1f%%  max %.1f%%   n=%d\n"
                "AirTx   cur %s  avg %.1f%%  max %.1f%%   n=%d"),
             chCur, (double)chAvg, (double)chMax, s_chUtilHist.count,
             airCur, (double)airAvg, (double)airMax, s_airUtilHist.count);
    lv_label_set_text(s_chUtilStatsLabel, text);
}

static void closeChUtilChartModal() {
    if (!s_chUtilChartModal) return;
    lvObjDeleteSafe(s_chUtilChartModal);
    s_chUtilChartModal = nullptr;
    s_chUtilChart = nullptr;
    s_chUtilSeries = nullptr;
    s_airUtilSeries = nullptr;
    s_chUtilStatsLabel = nullptr;
}

static void openChUtilChartModal() {
    if (!s_rootScreen || s_chUtilChartModal) return;
    lv_obj_t *m = toolsScreen();
    s_chUtilChartModal = m;
    buildScreenHeader(m, TR("Channel utilization (%)"));

    static const char *kChUtilYLabels[] = {"0%", "25%", "50%", "75%", "100%", nullptr};
    lv_obj_t *row = makeChartRow(m);
    lv_obj_t *yScale = makeChartYScale(row, LV_SCALE_MODE_VERTICAL_LEFT, 40, 0, 100, kChUtilYLabels);
    s_chUtilChart = makeToolsChart(row);
    lv_chart_set_range(s_chUtilChart, LV_CHART_AXIS_PRIMARY_Y, 0, 100);
    syncChartScalePads(yScale, s_chUtilChart);
    s_chUtilSeries = lv_chart_add_series(s_chUtilChart, lv_color_hex(0x4FD1C5), LV_CHART_AXIS_PRIMARY_Y);
    s_airUtilSeries = lv_chart_add_series(s_chUtilChart, lv_color_hex(0xF6AD55), LV_CHART_AXIS_PRIMARY_Y);

    s_chUtilStatsLabel = lv_label_create(m);
    lv_obj_set_width(s_chUtilStatsLabel, lv_pct(100));
    lv_label_set_long_mode(s_chUtilStatsLabel, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_font(s_chUtilStatsLabel, &lv_font_montserrat_10, 0);
    lv_obj_set_style_text_color(s_chUtilStatsLabel, lv_color_hex(0xD9E8FF), 0);

    char hint[80];
#if UI_TOUCH_ONLY_PROFILE
    snprintf(hint, sizeof(hint), "%s", TR("teal=ChUtil  orange=AirTx  (every 10 s)"));
#elif !HAS_UI_THEMES
    snprintf(hint, sizeof(hint), TR("%s=Back  solid=ChUtil  dash=AirTx"), modalCloseKeyLabel());
#else
    snprintf(hint, sizeof(hint), TR("%s=Back  teal=ChUtil  orange=AirTx  (every 10 s)"),
             modalCloseKeyLabel());
#endif
    toolsHint(m, hint);
    toolsFinishScreen(m);
    refreshChUtilChart(true);
}

static void refreshSignalInfo() {
    if (!lvObjValid(s_signalInfoLabel)) return;
    McRadioStats st;
    the_mesh.radioStats(st);
    char text[200];
    snprintf(text, sizeof(text),
             TR("Noise floor %d dBm   last %.0f dBm / %.1f dB\n"
                "Packets rx %lu  tx %lu  errors %lu\n"
                "Flood rx %lu tx %lu   Direct rx %lu tx %lu"),
             (int)st.noiseFloor, (double)st.lastRssi, (double)st.lastSnr,
             (unsigned long)st.pktsRecv, (unsigned long)st.pktsSent, (unsigned long)st.recvErrors,
             (unsigned long)st.recvFlood, (unsigned long)st.sentFlood,
             (unsigned long)st.recvDirect, (unsigned long)st.sentDirect);
    lv_label_set_text(s_signalInfoLabel, text);
    s_signalInfoAt = millis();
}

static void refreshSnrRssiChart(bool force) {
    if (!s_snrChartModal || !lvObjValid(s_snrChart)) return;
    if (force || millis() - s_signalInfoAt >= kToolsSignalPollMs) refreshSignalInfo();
    if (!force && s_snrRenderedSeq == s_snrHist.seq && s_rssiRenderedSeq == s_rssiHist.seq) return;
    chartFillSeries(s_snrChart, s_snrSeries, s_snrHist, -25, 15);
    chartFillSeries(s_snrChart, s_rssiSeries, s_rssiHist, -130, -30);
    lv_chart_refresh(s_snrChart);
    s_snrRenderedSeq = s_snrHist.seq;
    s_rssiRenderedSeq = s_rssiHist.seq;

    if (!lvObjValid(s_snrStatsLabel)) return;
    char snrCur[16] = "--", rssiCur[16] = "--";
    if (s_snrHist.hasLast) snprintf(snrCur, sizeof(snrCur), "%.1fdB", (double)s_snrHist.lastVal);
    if (s_rssiHist.hasLast) snprintf(rssiCur, sizeof(rssiCur), "%.0fdBm", (double)s_rssiHist.lastVal);
    float snrAvg, snrMin, snrMax, rssiAvg, rssiMin, rssiMax;
    chartStats(s_snrHist, snrAvg, snrMin, snrMax);
    chartStats(s_rssiHist, rssiAvg, rssiMin, rssiMax);
    char text[160];
    snprintf(text, sizeof(text),
             TR("SNR   cur %s  avg %.1fdB  min %.1f  max %.1f   n=%d\n"
                "RSSI  cur %s  avg %.0fdBm min %.0f  max %.0f   n=%d"),
             snrCur, (double)snrAvg, (double)snrMin, (double)snrMax, s_snrHist.count,
             rssiCur, (double)rssiAvg, (double)rssiMin, (double)rssiMax, s_rssiHist.count);
    lv_label_set_text(s_snrStatsLabel, text);
}

static void closeSnrRssiChartModal() {
    if (!s_snrChartModal) return;
    lvObjDeleteSafe(s_snrChartModal);
    s_snrChartModal = nullptr;
    s_snrChart = nullptr;
    s_snrSeries = nullptr;
    s_rssiSeries = nullptr;
    s_snrStatsLabel = nullptr;
    s_signalInfoLabel = nullptr;
}

static void openSnrRssiChartModal() {
    if (!s_rootScreen || s_snrChartModal) return;
    lv_obj_t *m = toolsScreen();
    s_snrChartModal = m;
    buildScreenHeader(m, TR("Signal: SNR (dB) / RSSI (dBm)"));

    static const char *kSnrYLabels[] = {"-25", "-15", "-5", "5", "15", nullptr};
    static const char *kRssiYLabels[] = {"-130", "-105", "-80", "-55", "-30", nullptr};
    lv_obj_t *row = makeChartRow(m);
    lv_obj_t *snrScale = makeChartYScale(row, LV_SCALE_MODE_VERTICAL_LEFT, 34, -25, 15, kSnrYLabels);
    s_snrChart = makeToolsChart(row);
    lv_chart_set_range(s_snrChart, LV_CHART_AXIS_PRIMARY_Y, -25, 15);
    lv_chart_set_range(s_snrChart, LV_CHART_AXIS_SECONDARY_Y, -130, -30);
    lv_obj_t *rssiScale = makeChartYScale(row, LV_SCALE_MODE_VERTICAL_RIGHT, 40, -130, -30, kRssiYLabels);
    syncChartScalePads(snrScale, s_snrChart);
    syncChartScalePads(rssiScale, s_snrChart);
    s_snrSeries = lv_chart_add_series(s_snrChart, lv_color_hex(0x68D391), LV_CHART_AXIS_PRIMARY_Y);
    s_rssiSeries = lv_chart_add_series(s_snrChart, lv_color_hex(0xF687B3), LV_CHART_AXIS_SECONDARY_Y);

    for (lv_obj_t **l : {&s_snrStatsLabel, &s_signalInfoLabel}) {
        *l = lv_label_create(m);
        lv_obj_set_width(*l, lv_pct(100));
        lv_label_set_long_mode(*l, LV_LABEL_LONG_WRAP);
        lv_obj_set_style_text_font(*l, &lv_font_montserrat_10, 0);
        lv_obj_set_style_text_color(*l, lv_color_hex(0xD9E8FF), 0);
    }

    char hint[80];
#if UI_TOUCH_ONLY_PROFILE
    snprintf(hint, sizeof(hint), "%s", TR("green=SNR  pink=RSSI  (per packet)"));
#elif !HAS_UI_THEMES
    snprintf(hint, sizeof(hint), TR("%s=Back  solid=SNR  dash=RSSI"), modalCloseKeyLabel());
#else
    snprintf(hint, sizeof(hint), TR("%s=Back  green=SNR  pink=RSSI  (per packet)"),
             modalCloseKeyLabel());
#endif
    toolsHint(m, hint);
    toolsFinishScreen(m);
    refreshSnrRssiChart(true);
}

// ── Discovery ────────────────────────────────────────────────────────────────
// Who answers a zero-hop "who's there" right now: the repeaters in direct
// range, with how well each side hears the other.
static void openContactByPrefix(const uint8_t prefix[6]);

static void discoveryKickoff() {
    s_discoverySendFailed = !the_mesh.startDiscovery();
    s_discoveryStartedMs = millis();
    s_discoverySel = 0;
}

static void paintDiscoveryRows() {
    if (!lvObjValid(s_discoveryList)) return;
    const int n = (int)lv_obj_get_child_count(s_discoveryList);
    for (int i = 0; i < n; i++) {
        lv_obj_t *row = lv_obj_get_child(s_discoveryList, i);
        paintContactRow(row, i == s_discoverySel);
        if (i == s_discoverySel) lv_obj_scroll_to_view(row, LV_ANIM_OFF);
    }
}

static void onDiscoveryRowPressed(lv_event_t *e);

static void refreshDiscoveryStatus() {
    if (!lvObjValid(s_discoveryStatus)) return;
    const int n = the_mesh.discoveredCount();
    char text[64];
    if (s_discoverySendFailed) {
        snprintf(text, sizeof(text), "%s", TR("Could not send the request. D to retry."));
    } else if (millis() - s_discoveryStartedMs < kDiscoveryListenMs) {
        snprintf(text, sizeof(text), TR("Listening... %d heard"), n);
    } else {
        snprintf(text, sizeof(text), TR("%d heard. D to scan again."), n);
    }
    lv_label_set_text(s_discoveryStatus, text);
}

static void rebuildDiscoveryList() {
    if (!lvObjValid(s_discoveryList)) return;
    lv_obj_clean(s_discoveryList);
    const int n = the_mesh.discoveredCount();
    if (s_discoverySel >= n) s_discoverySel = n > 0 ? n - 1 : 0;
    for (int i = 0; i < n; i++) {
        McDiscovered d;
        if (!the_mesh.discoveredAt(i, d)) break;
        ContactInfo ci;
        char name[40];
        if (the_mesh.contactByPrefix(d.prefix, ci) && ci.name[0]) {
            snprintf(name, sizeof(name), "%s", ci.name);
        } else {
            snprintf(name, sizeof(name), "%02X%02X%02X%02X", d.prefix[0], d.prefix[1], d.prefix[2],
                     d.prefix[3]);
        }
        lv_obj_t *row = lv_obj_create(s_discoveryList);
        lv_obj_set_width(row, lv_pct(100));
        lv_obj_set_height(row, LV_SIZE_CONTENT);
        lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_style_radius(row, 4, 0);
        lv_obj_set_style_pad_all(row, 3, 0);
        lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(row, onDiscoveryRowPressed, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        paintContactRow(row, i == s_discoverySel);
        lv_obj_t *l = lv_label_create(row);
        lv_obj_set_width(l, lv_pct(100));
        lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_font(l, emojiFont(&lv_font_montserrat_12), 0);
        lv_obj_set_style_text_color(l, lv_color_hex(0xE8F1FF), 0);
        lv_label_set_text_fmt(l, TR("%s %s   them %.1f dB / us %.1f dB"), contactTypeIcon(d.type), name,
                              d.snrThemX4 / 4.0, d.snrUsX4 / 4.0);
    }
    paintDiscoveryRows();
}

static void closeDiscoveryModal() {
    if (!s_discoveryModal) return;
    lvObjDeleteSafe(s_discoveryModal);
    s_discoveryModal = nullptr;
    s_discoveryList = nullptr;
    s_discoveryStatus = nullptr;
}

static void openDiscoveryModal() {
    if (!s_rootScreen || s_discoveryModal) return;
    lv_obj_t *m = toolsScreen();
    s_discoveryModal = m;
    buildScreenHeader(m, TR("Discovery"));
#if UI_TOUCH_ONLY_PROFILE
    secondaryHeaderBtn(buildSecondaryHeader(m), TR("Scan again"), [](lv_event_t *) {
        discoveryKickoff();
        refreshToolsScreens();
    });
#endif

    s_discoveryStatus = lv_label_create(m);
    lv_obj_set_width(s_discoveryStatus, lv_pct(100));
    lv_obj_set_style_text_font(s_discoveryStatus, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(s_discoveryStatus, lv_color_hex(0xD9E8FF), 0);

    s_discoveryList = lv_obj_create(m);
    lv_obj_set_width(s_discoveryList, lv_pct(100));
    lv_obj_set_flex_grow(s_discoveryList, 1);
    setupVScroll(s_discoveryList);
    lv_obj_set_style_bg_opa(s_discoveryList, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(s_discoveryList, 0, 0);
    lv_obj_set_style_pad_all(s_discoveryList, 1, 0);
    lv_obj_set_style_pad_row(s_discoveryList, 3, 0);
    lv_obj_set_flex_flow(s_discoveryList, LV_FLEX_FLOW_COLUMN);

#if !UI_TOUCH_ONLY_PROFILE
    char hint[80];
    snprintf(hint, sizeof(hint), TR("Enter=Contact  D=Scan again  %s=Back"), modalCloseKeyLabel());
    toolsHint(m, hint);
#endif
    toolsFinishScreen(m);

    discoveryKickoff();
    s_discoveryRenderedSeq = the_mesh.discoverySeq();
    rebuildDiscoveryList();
    refreshDiscoveryStatus();
}

static void discoveryOpenSelected() {
    McDiscovered d;
    ContactInfo ci;
    if (!the_mesh.discoveredAt(s_discoverySel, d) || !the_mesh.contactByPrefix(d.prefix, ci)) {
        return;
    }
    openContactByPrefix(d.prefix);
}

static void onDiscoveryRowPressed(lv_event_t *e) {
    s_discoverySel = (int)(intptr_t)lv_event_get_user_data(e);
    paintDiscoveryRows();
    discoveryOpenSelected();
}

// Contacts over Discovery, on the given contact; backing out of it returns here.
static void openContactByPrefix(const uint8_t prefix[6]) {
    if (!s_nodesModal) openNodesModal();
    if (!s_nodesModal) return;
    refreshNodesModal(true);
    for (int i = 0; i < s_contactsCount; i++) {
        if (memcmp(s_contacts[i].prefix, prefix, 6) == 0) {
            contactsSelect(i);
            openContactInfo();
            return;
        }
    }
}

// ── Live ─────────────────────────────────────────────────────────────────────
// Every packet the radio hears, newest first, as camillia-mt's Live feed:
// time, type, who (sender or channel where it can be told), route and signal.
static lv_obj_t *s_liveFeedList = nullptr;
static uint32_t s_liveFeedRenderedSeq = 0;

// MeshCore's on-air payload types (Packet.h); the UI does not include it.
enum : uint8_t {
    LIVE_REQ = 0x00, LIVE_RESPONSE, LIVE_TXT_MSG, LIVE_ACK, LIVE_ADVERT, LIVE_GRP_TXT,
    LIVE_GRP_DATA, LIVE_ANON_REQ, LIVE_PATH, LIVE_TRACE, LIVE_MULTIPART, LIVE_CONTROL,
    LIVE_RAW_CUSTOM = 0x0F,
};

static const char *livePayloadName(uint8_t type) {
    switch (type) {
        case LIVE_REQ:        return "REQ";
        case LIVE_RESPONSE:   return "RESP";
        case LIVE_TXT_MSG:    return "DM";
        case LIVE_ACK:        return "ACK";
        case LIVE_ADVERT:     return "ADVERT";
        case LIVE_GRP_TXT:    return "CHAN";
        case LIVE_GRP_DATA:   return "CHDATA";
        case LIVE_ANON_REQ:   return "ANON";
        case LIVE_PATH:       return "PATH";
        case LIVE_TRACE:      return "TRACE";
        case LIVE_MULTIPART:  return "MULTI";
        case LIVE_CONTROL:    return "CTRL";
        case LIVE_RAW_CUSTOM: return "RAW";
        default:                      return "?";
    }
}

static uint32_t livePayloadColor(uint8_t type) {
    const bool light = s_cfg.uiMode == UI_MODE_LIGHT;
    switch (type) {
        case LIVE_ADVERT:   return light ? 0x00707A : 0x5FE0E8;
        case LIVE_TXT_MSG:  return light ? 0x2C7A3B : 0x84E07A;
        case LIVE_GRP_TXT:
        case LIVE_GRP_DATA: return light ? 0x8A6A00 : 0xF5D76E;
        case LIVE_ACK:      return light ? 0x606060 : 0x9AA5B8;
        default:                    return light ? 0x1F4E9A : 0xA7C7FF;
    }
}

static void refreshLiveView(bool force) {
    if (!lvObjValid(s_liveFeedModal) || !lvObjValid(s_liveFeedList)) return;
    const uint32_t seq = the_mesh.liveSeq();
    if (!force && seq == s_liveFeedRenderedSeq) return;
    s_liveFeedRenderedSeq = seq;

    const int32_t prevY = lv_obj_get_scroll_y(s_liveFeedList);
    const bool stickToTop = force || prevY <= 2;
    lv_obj_clean(s_liveFeedList);
    const lv_font_t *font = scaledChatFont(kChannelChatFont);
    const uint32_t nowMs = millis();
    const time_t nowT = time(nullptr);
    const int n = the_mesh.liveCount();
    int shown = 0;
    for (int i = 0; i < n; i++) {
        McLivePkt e;
        if (!the_mesh.liveAt(i, e)) break;
        // Each label costs LVGL pool memory; stop short rather than assert.
        lv_mem_monitor_t mem;
        lv_mem_monitor(&mem);
        if (mem.free_biggest_size < 3072) break;

        char when[12];
        const time_t t = nowT - (time_t)((nowMs - e.ms) / 1000);
        struct tm tmv;
        localtime_r(&t, &tmv);
        strftime(when, sizeof(when), "%H:%M:%S", &tmv);
        char route[16];
        if (e.flood) snprintf(route, sizeof(route), TR("flood %uh"), (unsigned)e.hops);
        else         snprintf(route, sizeof(route), "%s", TR("direct"));
        char line[128];
        snprintf(line, sizeof(line), "%s  %s%s%s  %s  %.1fdB %ddBm",
                 when, livePayloadName(e.type), e.who[0] ? "  " : "", e.who, route,
                 e.snrX4 / 4.0, (int)e.rssi);

        lv_obj_t *l = lv_label_create(s_liveFeedList);
        lv_obj_set_width(l, lv_pct(100));
        lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
        lv_obj_set_style_text_font(l, font, 0);
        lv_obj_set_style_text_color(l, lv_color_hex(livePayloadColor(e.type)), 0);
        setLabelTextEmojiSafe(l, line);
        shown++;
    }
    if (shown == 0) {
        lv_obj_t *l = lv_label_create(s_liveFeedList);
        lv_obj_set_style_text_font(l, font, 0);
        lv_obj_set_style_text_color(l, lv_color_hex(0xD9E8FF), 0);
        lv_label_set_text(l, TR("No live traffic yet"));
    }
    lv_obj_update_layout(s_liveFeedList);
    lv_obj_scroll_to_y(s_liveFeedList, stickToTop ? 0 : prevY, LV_ANIM_OFF);
}

static void closeLiveFeedModal() {
    if (!s_liveFeedModal) return;
    lvObjDeleteSafe(s_liveFeedModal);
    s_liveFeedModal = nullptr;
    s_liveFeedList = nullptr;
}

static void liveFeedClear() {
    the_mesh.liveClear();
    refreshLiveView(true);
}

static void openLiveFeedModal() {
    if (!s_rootScreen || s_liveFeedModal) return;
    lv_obj_t *m = toolsScreen();
    s_liveFeedModal = m;
    buildScreenHeader(m, TR("Live"));
#if UI_TOUCH_ONLY_PROFILE
    secondaryHeaderBtn(buildSecondaryHeader(m), TR("Clear"),
                       [](lv_event_t *) { liveFeedClear(); });
#endif
    s_liveFeedList = lv_obj_create(m);
    lv_obj_set_width(s_liveFeedList, lv_pct(100));
    lv_obj_set_flex_grow(s_liveFeedList, 1);
    setupVScroll(s_liveFeedList);
    lv_obj_set_style_bg_opa(s_liveFeedList, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(s_liveFeedList, 0, 0);
    lv_obj_set_style_pad_all(s_liveFeedList, 1, 0);
    lv_obj_set_style_pad_row(s_liveFeedList, 2, 0);
    lv_obj_set_flex_flow(s_liveFeedList, LV_FLEX_FLOW_COLUMN);
#if !UI_TOUCH_ONLY_PROFILE
    char hint[80];
    snprintf(hint, sizeof(hint), TR("Arrows=Scroll  X=Clear  %s=Back"), modalCloseKeyLabel());
    toolsHint(m, hint);
#endif
    toolsFinishScreen(m);
    refreshLiveView(true);
}

// ── The grid ─────────────────────────────────────────────────────────────────
enum : int {
    TOOL_CHUTIL = 0, TOOL_SIGNAL, TOOL_DISCOVERY, TOOL_LIVE,
#if TOOLS_HAS_QUICK
    TOOL_QUICK,
#endif
    TOOL_COUNT
};

static void toolsOpen(int tool) {
    switch (tool) {
        case TOOL_CHUTIL:    openChUtilChartModal(); break;
        case TOOL_SIGNAL:    openSnrRssiChartModal(); break;
        case TOOL_DISCOVERY: openDiscoveryModal(); break;
        case TOOL_LIVE:      openLiveFeedModal(); break;
#if TOOLS_HAS_QUICK
        case TOOL_QUICK:     openQuickSettings(); break;
#endif
        default: break;
    }
}

static void paintToolsGrid() {
    for (int i = 0; i < TOOL_COUNT; i++) paintContactRow(s_toolsBtns[i], i == s_toolsSel);
}

static void onToolsBtnPressed(lv_event_t *e) {
    s_toolsSel = (int)(intptr_t)lv_event_get_user_data(e);
    paintToolsGrid();
    toolsOpen(s_toolsSel);
}

static void closeToolsModal() {
    if (!s_toolsModal) return;
    lvObjDeleteSafe(s_toolsModal);
    s_toolsModal = nullptr;
    for (lv_obj_t *&b : s_toolsBtns) b = nullptr;
}

static void openToolsModal() {
    if (!s_rootScreen || s_toolsModal) return;
    if (s_composeModal) closeComposePrompt();
    lv_obj_t *m = toolsScreen();
    s_toolsModal = m;
    buildScreenHeader(m, TR("Tools"));

    lv_obj_t *grid = lv_obj_create(m);
    lv_obj_remove_style_all(grid);
    lv_obj_set_width(grid, lv_pct(100));
    lv_obj_set_flex_grow(grid, 1);
    lv_obj_set_style_pad_all(grid, 4, 0);
    lv_obj_set_style_pad_row(grid, 8, 0);
    lv_obj_set_style_pad_column(grid, 8, 0);
    lv_obj_set_flex_flow(grid, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(grid, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);

    struct ToolDef { const char *sym; const char *label; };
    const ToolDef defs[TOOL_COUNT] = {
        {LV_SYMBOL_LOOP, TR("(U) Chan. Utils")},
        {LV_SYMBOL_WIFI, TR("(S) Signal")},
        {LV_SYMBOL_EYE_OPEN, TR("(D) Discovery")},
        {LV_SYMBOL_LIST, TR("(L) Live")},
#if TOOLS_HAS_QUICK
        {LV_SYMBOL_SETTINGS, TR("(Q) Quick settings")},
#endif
    };
    const int btnW = (navContentW() - 8 - 8 - 8) / 2;
    for (int i = 0; i < TOOL_COUNT; i++) {
        lv_obj_t *b = lv_btn_create(grid);
        s_toolsBtns[i] = b;
        lv_obj_set_size(b, btnW, TOOL_COUNT > 4 ? 44 : 52);
        lv_obj_set_style_radius(b, 6, 0);
        lv_obj_set_style_shadow_width(b, 0, 0);
        lv_obj_add_event_cb(b, onToolsBtnPressed, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        lv_obj_t *l = lv_label_create(b);
        lv_obj_set_style_text_font(l, btnW < 130 ? &lv_font_montserrat_12 : &lv_font_montserrat_14, 0);
        lv_obj_set_style_text_color(l, lv_color_hex(0xE8F1FF), 0);
        lv_label_set_text_fmt(l, btnW < 130 ? "%s\n%s" : "%s  %s", defs[i].sym, defs[i].label);
        lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_center(l);
    }
    if (s_toolsSel < 0 || s_toolsSel >= TOOL_COUNT) s_toolsSel = 0;
    paintToolsGrid();

#if !UI_TOUCH_ONLY_PROFILE
    char hint[80];
    snprintf(hint, sizeof(hint), TR("Arrows=Move  Enter=Open  U/S/D/L  %s=Back"), modalCloseKeyLabel());
    toolsHint(m, hint);
#endif
    toolsFinishScreen(m);
}

// The tools' own screens, and the grid too when `closeGrid`.
static void closeToolScreens(bool closeGrid) {
    closeChUtilChartModal();
    closeSnrRssiChartModal();
    closeDiscoveryModal();
    closeLiveFeedModal();
    if (closeGrid) closeToolsModal();
}

static void refreshToolsScreens() {
    if (s_chUtilChartModal) refreshChUtilChart(false);
    if (s_snrChartModal) refreshSnrRssiChart(false);
    if (s_liveFeedModal) refreshLiveView(false);
    if (s_discoveryModal) {
        const uint32_t seq = the_mesh.discoverySeq();
        if (seq != s_discoveryRenderedSeq) {
            s_discoveryRenderedSeq = seq;
            rebuildDiscoveryList();
        }
        refreshDiscoveryStatus();
    }
}

// Keys for the grid and its tools. Contacts opened from Discovery sits over
// them and is handled first. True when taken.
static bool handleToolsKey(int k) {
    const bool up = k == KEY_SCROLL_UP || k == KEY_PREV_CHAN;
    const bool dn = k == KEY_SCROLL_DN || k == KEY_NEXT_CHAN;
    if (s_chUtilChartModal || s_snrChartModal) {
        if (isModalCloseKey(k)) {
            closeChUtilChartModal();
            closeSnrRssiChartModal();
        }
        return true;
    }
    if (s_liveFeedModal) {
        if (isModalCloseKey(k)) {
            closeLiveFeedModal();
        } else if (k == 'x' || k == 'X') {
            liveFeedClear();
        } else if ((up || dn) && lvObjValid(s_liveFeedList)) {
            lv_obj_scroll_by_bounded(s_liveFeedList, 0, up ? 40 : -40, LV_ANIM_OFF);
        }
        return true;
    }
    if (s_discoveryModal) {
        const int n = the_mesh.discoveredCount();
        if (isModalCloseKey(k)) {
            closeDiscoveryModal();
        } else if (k == 'd' || k == 'D') {
            discoveryKickoff();
            refreshToolsScreens();
        } else if ((up || dn) && n > 0) {
            s_discoverySel = up ? (s_discoverySel > 0 ? s_discoverySel - 1 : 0)
                                : (s_discoverySel + 1 < n ? s_discoverySel + 1 : n - 1);
            paintDiscoveryRows();
        } else if (k == KEY_ENTER || k == KEY_ROLLER) {
            if (n > 0) discoveryOpenSelected();
            else {
                discoveryKickoff();
                refreshToolsScreens();
            }
        }
        return true;
    }
    if (!s_toolsModal) return false;
#if defined(DEVICE_TLORA_PAGER_TFT)
    // One axis: the wheel steps button to button.
    if (k == KEY_SCROLL_UP)      k = KEY_PREV_CHAN;
    else if (k == KEY_SCROLL_DN) k = KEY_NEXT_CHAN;
#endif
    if (isModalCloseKey(k)) {
        closeToolsModal();
    } else if (k == KEY_PREV_CHAN || k == KEY_NEXT_CHAN) {
        s_toolsSel = (s_toolsSel + (k == KEY_NEXT_CHAN ? 1 : TOOL_COUNT - 1)) % TOOL_COUNT;
        paintToolsGrid();
    } else if (k == KEY_SCROLL_UP || k == KEY_SCROLL_DN) {
        // Two columns: up/down moves a row.
        const int next = s_toolsSel + (k == KEY_SCROLL_DN ? 2 : -2);
        if (next >= 0 && next < TOOL_COUNT) s_toolsSel = next;
        paintToolsGrid();
    } else if (k == KEY_ENTER || k == KEY_ROLLER) {
        toolsOpen(s_toolsSel);
    } else if (k == 'u' || k == 'U') {
        toolsOpen(TOOL_CHUTIL);
    } else if (k == 's' || k == 'S') {
        toolsOpen(TOOL_SIGNAL);
    } else if (k == 'd' || k == 'D') {
        toolsOpen(TOOL_DISCOVERY);
    } else if (k == 'l' || k == 'L') {
        toolsOpen(TOOL_LIVE);
#if TOOLS_HAS_QUICK
    } else if (k == 'q' || k == 'Q') {
        toolsOpen(TOOL_QUICK);
#endif
    }
    return true;
}
