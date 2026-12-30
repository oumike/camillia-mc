// SPDX-License-Identifier: GPL-3.0-or-later
// Adapted from camillia-mt (same author, GPL-3.0).
// Part of main_lvgl.cpp: the channel chat view, rendered from McMesh history.
// Included in order from main_lvgl.cpp as one translation unit; not built on its own.

// ── Date markers ─────────────────────────────────────────────────────────────
// A divider with the date ("--- June 24th 2026 ---") above the first message of
// each local calendar day. A message sent without a set clock has a timestamp
// near 0 and gets no marker.
static uint32_t chatDateBucket(uint32_t epoch) {
    if (epoch < 1700000000) return 0;
    time_t t = (time_t)epoch;
    struct tm tmv;
    localtime_r(&t, &tmv);
    // year*512 + yday is a cheap unique key per local calendar day.
    return (uint32_t)((tmv.tm_year + 1900) * 512 + tmv.tm_yday);
}

// Empty when the timestamp is not a usable time.
static void formatChatClock(uint32_t epoch, char *out, size_t len) {
    if (!out || len == 0) return;
    out[0] = '\0';
    if (epoch < 1700000000) return;
    time_t t = (time_t)epoch;
    struct tm tmv;
    localtime_r(&t, &tmv);
    liveFormatClock(tmv, out, len);
}

static void formatChatDateLabel(uint32_t epoch, char *out, size_t len) {
    if (!out || len == 0) return;
    out[0] = '\0';
    if (epoch < 1700000000) return;
    time_t t = (time_t)epoch;
    struct tm tmv;
    localtime_r(&t, &tmv);
    static const char *kMonths[12] = {
        TR("January"), TR("February"), TR("March"), TR("April"), TR("May"), TR("June"),
        TR("July"), TR("August"), TR("September"), TR("October"), TR("November"), TR("December")
    };
    int day = tmv.tm_mday;
    const char *suf = "th";
    int mod100 = day % 100;
    int mod10 = day % 10;
    if (!(mod100 >= 11 && mod100 <= 13)) {
        if (mod10 == 1) suf = "st";
        else if (mod10 == 2) suf = "nd";
        else if (mod10 == 3) suf = "rd";
    }
    int monIdx = tmv.tm_mon;
    if (monIdx < 0 || monIdx > 11) monIdx = 0;
    // Other languages put the day first with no ordinal suffix.
    if (i18nGetLang() != LANG_EN) {
        snprintf(out, len, TR("%d %s %d"), day, kMonths[monIdx], 1900 + tmv.tm_year);
        return;
    }
    snprintf(out, len, "%s %d%s %d", kMonths[monIdx], day, suf, 1900 + tmv.tm_year);
}

static void insertChatDateMarker(lv_obj_t *parent, uint32_t epoch, const lv_font_t *font) {
    if (!parent || !font) return;
    char dateBuf[40];
    formatChatDateLabel(epoch, dateBuf, sizeof(dateBuf));
    if (!dateBuf[0]) return;

    lv_obj_t *row = lv_obj_create(parent);
    lv_obj_remove_style_all(row);
    lv_obj_set_width(row, lv_pct(100));
    lv_obj_set_height(row, LV_SIZE_CONTENT);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_pad_top(row, 3, 0);
    lv_obj_set_style_pad_bottom(row, 3, 0);
    lv_obj_set_style_pad_column(row, 4, 0);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    for (int side = 0; side < 2; side++) {
        if (side == 1) {
            lv_obj_t *lbl = lv_label_create(row);
            lv_obj_set_style_text_font(lbl, font, 0);
            lv_obj_set_style_text_color(lbl, lv_color_hex(0xA7C7FF), 0);
            lv_label_set_text(lbl, dateBuf);
        }
        lv_obj_t *rule = lv_obj_create(row);
        lv_obj_remove_style_all(rule);
        lv_obj_set_height(rule, 1);
        lv_obj_set_flex_grow(rule, 1);
        lv_obj_set_style_bg_color(rule, lv_color_hex(0x6F8FBF), 0);
        lv_obj_set_style_bg_opa(rule, LV_OPA_70, 0);
        uiInkFill(rule);
    }
}

// ── Colours ──────────────────────────────────────────────────────────────────
static lv_color_t tftColorToLv(uint16_t c) {
    uint8_t r = (uint8_t)((((c >> 11) & 0x1F) * 255) / 31);
    uint8_t g = (uint8_t)((((c >> 5) & 0x3F) * 255) / 63);
    uint8_t b = (uint8_t)(((c & 0x1F) * 255) / 31);
    return lv_color_make(r, g, b);
}

// On a dark theme a colour below the luminance floor is lifted toward white
// just far enough to read, keeping its hue. Light themes are left alone.
static uint16_t chatColorForTheme(uint16_t c565) {
    if (s_cfg.uiMode == UI_MODE_LIGHT) return c565;
    constexpr uint32_t kDarkThemeLumFloor = 150;
    uint32_t r = ((c565 >> 11) & 0x1F) << 3;
    uint32_t g = ((c565 >>  5) & 0x3F) << 2;
    uint32_t b = (c565 & 0x1F) << 3;
    const uint32_t lum = (299u * r + 587u * g + 114u * b) / 1000u;
    if (lum >= kDarkThemeLumFloor) return c565;
    const uint32_t num = kDarkThemeLumFloor - lum;
    const uint32_t den = 255u - lum;
    r += ((255u - r) * num + den - 1) / den;
    g += ((255u - g) * num + den - 1) / den;
    b += ((255u - b) * num + den - 1) / den;
    return rgb565((uint8_t)min<uint32_t>(r, 255), (uint8_t)min<uint32_t>(g, 255),
                  (uint8_t)min<uint32_t>(b, 255));
}

static inline uint16_t userMessageAccentColor565() {
    if (s_cfg.userMsgColor < kUserMsgColorCount) {
        return chatColorForTheme(kUserMsgColors[s_cfg.userMsgColor].color);
    }
    return (s_cfg.uiMode == UI_MODE_LIGHT) ? rgb565(0x7A, 0x4C, 0x00) : TFT_YELLOW;
}

// Stable per-sender colour. MeshCore channel posts carry only the sender's
// name, so the palette is indexed by a hash of that name. The salt is what
// "Reset Chat Colors" changes.
static uint16_t senderBubbleColor565(const char *sender) {
    static const uint8_t pal[][3] = {
        { 41,128,185}, { 39,174, 96}, {142, 68,173}, {211, 84,  0},
        { 22,160,133}, {192, 57, 43}, {127,140,141}, {212, 84,140},
        {243,156, 18}, { 52, 73, 94},
    };
    const int n = (int)(sizeof(pal) / sizeof(pal[0]));
    uint32_t h = 2166136261u;
    for (const char *p = sender ? sender : ""; *p; p++) h = (h ^ (uint8_t)*p) * 16777619u;
    h = (h ^ s_cfg.chatColorSalt) * 2654435761u;
    const uint8_t *c = pal[(h >> 24) % n];
    return chatColorForTheme(rgb565(c[0], c[1], c[2]));
}

// Black or white text by the background's luminance.
static lv_color_t bubbleTextColor(uint16_t bg565) {
    uint8_t r = (uint8_t)(((bg565 >> 11) & 0x1F) << 3);
    uint8_t g = (uint8_t)(((bg565 >>  5) & 0x3F) << 2);
    uint8_t b = (uint8_t)((bg565 & 0x1F) << 3);
    uint32_t lum = (299u * r + 587u * g + 114u * b) / 1000u;
    return lum > 145 ? lv_color_hex(0x101010) : lv_color_hex(0xF2F5FF);
}

// ── ACK marker ───────────────────────────────────────────────────────────────
// Our own messages carry their delivery state: "[A]" once acknowledged, "..."
// while waiting, "!" when every attempt failed, nothing when no ACK is expected
// (channel posts are flooded and never acknowledged).
static const char *chatAckMarkerText(McAck ack) {
    switch (ack) {
        case McAck::Acked:   return "[A]";
        case McAck::Pending: return "...";
        case McAck::Failed:  return "!";
        default:             return nullptr;
    }
}

// The ACK marker plus "<refresh icon>N" once N repeaters were heard passing
// the message on (see mc_echo.h); null when there is neither.
static const char *chatMarkerText(const McMsg &m, char *buf, size_t cap) {
    const char *ack = chatAckMarkerText(m.ack);
    if (m.rpt_n == 0) return ack;
    snprintf(buf, cap, "%s%s" LV_SYMBOL_REFRESH "%u", ack ? ack : "", ack ? " " : "",
             (unsigned)m.rpt_n);
    return buf;
}

static uint16_t chatAckColor565(McAck ack, uint16_t fallback) {
    const bool light = (s_cfg.uiMode == UI_MODE_LIGHT);
    switch (ack) {
        case McAck::Acked:  return light ? rgb565(0x00, 0x66, 0x00) : TFT_GREEN;
        case McAck::Failed: return TFT_RED;
        default:            return fallback;
    }
}

// In a face well under the chat text's so it reads as a note on the message.
static const lv_font_t *chatAckMarkerFont(const lv_font_t *chatFont) {
    const int lh = chatFont ? (int)lv_font_get_line_height(chatFont) : 0;
    if (lh >= 30) return &lv_font_montserrat_18;
    if (lh >= 21) return &lv_font_montserrat_12;
    return &lv_font_montserrat_10;
}

// ── Layout helpers ───────────────────────────────────────────────────────────
// Usable width of the list, resolved once per render pass (a list's geometry
// reads back 0 until a layout pass has run).
static lv_coord_t s_chatBubbleListW = 0;
// IRC style, per pass: the time column's width and the last row made, so a
// separator goes between two rows but not after a date marker.
static lv_coord_t s_chatIrcTimeColW = 0;
static lv_obj_t *s_chatIrcLastRow = nullptr;

static void chatBubbleBeginRender(lv_obj_t *list) {
    s_chatBubbleListW = 0;
    s_chatIrcTimeColW = 0;
    s_chatIrcLastRow = nullptr;
    if (!list) return;
    lv_obj_update_layout(list);
    s_chatBubbleListW = lv_obj_get_content_width(list);
    if (s_chatBubbleListW > 0) return;
    lv_obj_t *parent = lv_obj_get_parent(list);
    if (parent) s_chatBubbleListW = lv_obj_get_content_width(parent) - 6;
    if (s_chatBubbleListW <= 0) s_chatBubbleListW = (lv_coord_t)((lv_disp_get_hor_res(NULL) * 7) / 10);
}

// Widest a bubble label may draw: 94% of the row less padding and border.
static lv_coord_t chatBubbleLabelMaxWidth(int borderW) {
    const lv_coord_t maxW = (lv_coord_t)(((int)s_chatBubbleListW * 94) / 100 - 8 - 2 * borderW);
    return (maxW > 24) ? maxW : 24;
}

// Short text keeps its content width; text wider than the bubble wraps and the
// label is pinned to its widest line.
static void chatFitBubbleLabel(lv_obj_t *label, const lv_font_t *font, lv_coord_t maxW) {
    if (!label || !font || maxW <= 0) return;
    const char *text = lv_label_get_text(label);
    if (!text || !text[0]) return;

    lv_point_t size;
    lv_text_get_size(&size, text, font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    if (size.x <= maxW) return;

    lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
    lv_text_get_size(&size, text, font, 0, 0, maxW, LV_TEXT_FLAG_NONE);
    lv_coord_t w = size.x + 2;
    if (w > maxW) w = maxW;
    lv_obj_set_width(label, w);
}

// The chat cursor on a row-style message.
static void chatMarkSelectedRow(lv_obj_t *row) {
    lv_obj_set_style_bg_color(row, lv_color_hex(0x2A4E8F), 0);
    lv_obj_set_style_bg_opa(row, LV_OPA_70, 0);
    if (s_cfg.uiMode != UI_MODE_LIGHT) return;
    lv_obj_set_style_outline_width(row, 1, 0);
    lv_obj_set_style_outline_pad(row, -1, 0);
    lv_obj_set_style_outline_color(row, lv_color_hex(0x90B4FF), 0);
    lv_obj_set_style_outline_opa(row, LV_OPA_COVER, 0);
}

// Who a tap on a message goes to, for the render pass under way: the channel
// chat's cursor, or the DM screen's handler (chatRenderThread()).
static lv_event_cb_t s_chatPressCb = nullptr;

// Tap and cursor both act on a message by its index in the thread.
static void chatAttachPress(lv_obj_t *obj, int msgIdx) {
    lv_obj_add_flag(obj, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(obj, s_chatPressCb ? s_chatPressCb : onChatMessagePressed,
                        LV_EVENT_CLICKED, (void *)(intptr_t)msgIdx);
}

// Reactions under a message's text: each emoji, and how many picked it if more
// than one did. Null when there are none.
static lv_obj_t *chatMakeReactions(lv_obj_t *parent, const ChatMsg &m, const lv_font_t *font,
                                   lv_color_t color) {
    if (m.reaction_n <= 0) return nullptr;
    lv_obj_t *row = lv_obj_create(parent);
    lv_obj_remove_style_all(row);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_style_pad_column(row, 6, 0);
    lv_obj_set_style_pad_row(row, 2, 0);
    lv_obj_set_style_pad_top(row, 2, 0);
    for (int i = 0; i < m.reaction_n; i++) {
        lv_obj_t *chip = lv_label_create(row);
        lv_obj_set_style_text_font(chip, font, 0);
        lv_obj_set_style_text_color(chip, color, 0);
        char t[kGcEmojiCap + 8];
        if (m.reaction[i].n > 1) {
            snprintf(t, sizeof(t), "%s %u", m.reaction[i].emoji, (unsigned)m.reaction[i].n);
        } else {
            snprintf(t, sizeof(t), "%s", m.reaction[i].emoji);
        }
        setLabelTextEmojiSafe(chip, t);
    }
    return row;
}

// ── Message styles ───────────────────────────────────────────────────────────
// Bubbles and Outline: right-aligned accent bubble for our own messages,
// left-aligned sender-coloured bubble for everyone else's.
static lv_obj_t *chatMakeBubble(lv_obj_t *list, const ChatMsg &m, int msgIdx,
                                const char *clock, bool isSelected) {
    const bool isMe = m.outgoing;
    lv_obj_t *rowW = lv_obj_create(list);
    lv_obj_remove_style_all(rowW);
    lv_obj_set_width(rowW, lv_pct(100));
    lv_obj_set_height(rowW, LV_SIZE_CONTENT);
    lv_obj_set_style_pad_top(rowW, 1, 0);
    lv_obj_set_style_pad_bottom(rowW, 1, 0);
    lv_obj_set_flex_flow(rowW, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(rowW, isMe ? LV_FLEX_ALIGN_END : LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    stylePaperMessageRow(rowW);

    uint16_t bg565;
    if (s_cfg.chatColorsEnabled) {
        bg565 = isMe ? userMessageAccentColor565()
                     : (m.sender[0] ? senderBubbleColor565(m.sender) : rgb565(90, 99, 120));
        if (isMe && m.ack == McAck::Acked)  bg565 = rgb565(0x2D, 0x7D, 0x46);
        if (isMe && m.ack == McAck::Failed) bg565 = rgb565(0xA8, 0x38, 0x3A);
    } else if (s_cfg.uiMode == UI_MODE_LIGHT) {
        bg565 = isMe ? rgb565(0xC6, 0xCF, 0xE2) : rgb565(0xD7, 0xDF, 0xEF);
    } else {
        bg565 = isMe ? rgb565(0x52, 0x5D, 0x72) : rgb565(0x43, 0x4D, 0x62);
    }

    lv_obj_t *b = lv_obj_create(rowW);
    lv_obj_remove_style_all(b);
    lv_obj_set_width(b, LV_SIZE_CONTENT);
    lv_obj_set_height(b, LV_SIZE_CONTENT);
    lv_obj_set_style_max_width(b, lv_pct(94), 0);
    lv_obj_set_style_radius(b, 8, 0);
    lv_obj_set_style_pad_all(b, 4, 0);
    lv_obj_set_flex_flow(b, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(b, 1, 0);

    const bool outline = (s_cfg.chatStyle == CHAT_STYLE_OUTLINE);
    const int borderW = !outline ? 0 : (s_cfg.uiMode == UI_MODE_LIGHT && HAS_UI_THEMES) ? 2 : 1;
    const lv_font_t *bubbleFont = scaledChatFont(kChannelChatFont);
    const lv_coord_t bubbleMaxW = chatBubbleLabelMaxWidth(borderW);
    lv_color_t tagColor;
    lv_color_t bodyColor;
    if (outline) {
        lv_obj_set_style_bg_opa(b, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(b, borderW, 0);
        lv_obj_set_style_border_color(b, tftColorToLv(bg565), 0);
        lv_obj_set_style_border_opa(b, LV_OPA_COVER, 0);
        tagColor  = (s_cfg.uiMode == UI_MODE_LIGHT) ? tftColorToLv(bg565)
                                                    : lv_color_lighten(tftColorToLv(bg565), 190);
        bodyColor = (s_cfg.uiMode == UI_MODE_LIGHT) ? lv_color_hex(0x16233A)
                                                    : lv_color_hex(0xE8F1FF);
    } else {
        lv_obj_set_style_bg_color(b, tftColorToLv(bg565), 0);
        lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
        tagColor  = bubbleTextColor(bg565);
        bodyColor = tagColor;
    }

    const char *who = isMe ? "ME" : (m.sender[0] ? m.sender : nullptr);
    char markBuf[24];
    const char *ackMark = isMe ? chatMarkerText(m, markBuf, sizeof(markBuf)) : nullptr;
    if (who || (clock && clock[0])) {
        char header[96];
        char whoSafe[64] = "";
        if (who) renderEmojiSafeText(who, whoSafe, sizeof(whoSafe));
        if (clock && clock[0] && who) snprintf(header, sizeof(header), "%s  %s", clock, whoSafe);
        else snprintf(header, sizeof(header), "%s", who ? whoSafe : clock);
        lv_obj_t *hdrParent = b;
        if (ackMark) {
            hdrParent = lv_obj_create(b);
            lv_obj_remove_style_all(hdrParent);
            lv_obj_set_size(hdrParent, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
            lv_obj_set_flex_flow(hdrParent, LV_FLEX_FLOW_ROW);
            lv_obj_set_flex_align(hdrParent, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END,
                                  LV_FLEX_ALIGN_END);
            lv_obj_set_style_pad_column(hdrParent, 3, 0);
        }
        lv_obj_t *nm = lv_label_create(hdrParent);
        lv_obj_set_style_text_font(nm, chatNameFont(bubbleFont), 0);
        lv_obj_set_style_text_color(nm, tagColor, 0);
        lv_obj_set_style_text_opa(nm, LV_OPA_70, 0);
        lv_label_set_text(nm, header);
        chatFitBubbleLabel(nm, chatNameFont(bubbleFont), bubbleMaxW);
        if (ackMark) {
            lv_obj_t *mark = lv_label_create(hdrParent);
            lv_obj_set_style_text_font(mark, chatAckMarkerFont(bubbleFont), 0);
            lv_obj_set_style_text_color(mark, tagColor, 0);
            lv_obj_set_style_text_opa(mark, LV_OPA_70, 0);
            lv_label_set_text(mark, ackMark);
        }
    }

    lv_obj_t *bl = lv_label_create(b);
    lv_obj_set_style_text_font(bl, bubbleFont, 0);
    lv_obj_set_style_text_color(bl, bodyColor, 0);
    lv_label_set_long_mode(bl, LV_LABEL_LONG_CLIP);
    lv_obj_set_width(bl, LV_SIZE_CONTENT);
    setLabelTextEmojiSafe(bl, m.body());
    chatFitBubbleLabel(bl, bubbleFont, bubbleMaxW);
    chatMakeReactions(b, m, bubbleFont, tagColor);

    if (isSelected) {
        const bool lightTheme = (s_cfg.uiMode == UI_MODE_LIGHT);
        lv_obj_set_style_outline_width(b, lightTheme ? 3 : 2, 0);
        lv_obj_set_style_outline_color(b, lightTheme ? lv_color_hex(0x13233D)
                                                     : lv_color_hex(0xFFFFFF), 0);
        lv_obj_set_style_outline_opa(b, lightTheme ? LV_OPA_COVER : LV_OPA_80, 0);
    }
    chatAttachPress(b, msgIdx);
    return rowW;
}

// IRC: the time in a column of its own, then "Name: text" as one span group so
// a wrap lines up under the text rather than back at the edge.
static lv_obj_t *chatMakeIrcRow(lv_obj_t *list, const lv_font_t *font, const ChatMsg &m,
                                int msgIdx, const char *timeText, bool isSelected) {
    const bool isMe = m.outgoing;
    const bool lightUi = (s_cfg.uiMode == UI_MODE_LIGHT);

    if (s_chatIrcLastRow && lv_obj_get_child(list, -1) == s_chatIrcLastRow) {
        lv_obj_t *sep = lv_obj_create(list);
        lv_obj_remove_style_all(sep);
        lv_obj_set_size(sep, lv_pct(100), 1);
        lv_obj_set_style_bg_color(sep, lv_color_hex(0x3F669F), 0);
        lv_obj_set_style_bg_opa(sep, LV_OPA_70, 0);
        uiInkFill(sep);
    }

    const lv_color_t timeColor = lightUi ? lv_color_hex(0x1F5FAF) : lv_color_make(32, 160, 255);
    const lv_color_t bodyColor = lightUi ? lv_color_hex(0x16233A) : lv_color_hex(0xE8F1FF);

    uint16_t name565 = lightUi ? rgb565(0x1E, 0x7A, 0x3C) : rgb565(64, 220, 112);
    if (s_cfg.chatColorsEnabled) {
        name565 = isMe ? userMessageAccentColor565() : senderBubbleColor565(m.sender);
    }
    const char *ackMarker = nullptr;
    char markBuf[24];
    if (isMe) {
        name565 = chatAckColor565(m.ack, name565);
        ackMarker = chatMarkerText(m, markBuf, sizeof(markBuf));
    }
    const lv_color_t nameColor = tftColorToLv(name565);

    lv_obj_t *row = lv_obj_create(list);
    lv_obj_remove_style_all(row);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_width(row, lv_pct(100));
    lv_obj_set_height(row, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    const int padL = 1;
    const int gap = 4;
    lv_obj_set_style_pad_left(row, padL, 0);
    lv_obj_set_style_pad_column(row, gap, 0);
    stylePaperMessageRow(row);

    if (s_chatIrcTimeColW <= 0) {
        lv_point_t sz;
        lv_text_get_size(&sz, liveClockIs12Hour() ? "00:00 PM" : "00:00", font,
                         0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        s_chatIrcTimeColW = (lv_coord_t)sz.x;
    }
    lv_coord_t timeW = s_chatIrcTimeColW;
    lv_obj_t *timeLbl = lv_label_create(row);
    lv_obj_set_style_text_font(timeLbl, font, 0);
    lv_obj_set_style_text_color(timeLbl, timeColor, 0);
    lv_label_set_long_mode(timeLbl, LV_LABEL_LONG_CLIP);
    lv_obj_set_width(timeLbl, timeW);
    lv_label_set_text(timeLbl, (timeText && timeText[0]) ? timeText : "");

    lv_coord_t textW = s_chatBubbleListW - padL - timeW - gap;
    if (textW < 24) textW = 24;
    // Reactions go under the text, in its column.
    lv_obj_t *textCol = row;
    if (m.reaction_n > 0) {
        textCol = lv_obj_create(row);
        lv_obj_remove_style_all(textCol);
        lv_obj_clear_flag(textCol, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_clear_flag(textCol, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_size(textCol, textW, LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(textCol, LV_FLEX_FLOW_COLUMN);
    }
    lv_obj_t *sg = lv_spangroup_create(textCol);
    lv_obj_remove_flag(sg, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_width(sg, textW);
    lv_obj_set_height(sg, LV_SIZE_CONTENT);
    lv_obj_set_style_text_font(sg, font, 0);
    lv_obj_set_style_pad_all(sg, 0, 0);

    const char *nameText = isMe ? "ME" : m.sender;
    if (nameText && nameText[0]) {
        char name[64];
        renderEmojiSafeText(nameText, name, sizeof(name));
        char tagged[sizeof(name) + 4];
        snprintf(tagged, sizeof(tagged), "%s: ", name);
        lv_span_t *sp = lv_spangroup_add_span(sg);
        lv_style_set_text_color(lv_span_get_style(sp), nameColor);
        lv_style_set_text_font(lv_span_get_style(sp), chatNameFont(font));
        lv_spangroup_set_span_text(sg, sp, tagged);
    }
    {
        char text[400];
        renderEmojiSafeText(m.body(), text, sizeof(text));
        lv_span_t *sp = lv_spangroup_add_span(sg);
        lv_style_set_text_color(lv_span_get_style(sp), bodyColor);
        lv_spangroup_set_span_text(sg, sp, text);
    }
    if (ackMarker) {
        lv_span_t *sp = lv_spangroup_add_span(sg);
        lv_style_set_text_color(lv_span_get_style(sp), nameColor);
        lv_style_set_text_font(lv_span_get_style(sp), chatAckMarkerFont(font));
        char markText[32];
        snprintf(markText, sizeof(markText), " %s", ackMarker);
        lv_spangroup_set_span_text(sg, sp, markText);
    }
    lv_spangroup_refresh(sg);
    chatMakeReactions(textCol, m, font, bodyColor);

    if (isSelected) chatMarkSelectedRow(row);
    chatAttachPress(row, msgIdx);
    s_chatIrcLastRow = row;
    return row;
}

// Classic: one wrapping line per message, "HH:MM [Name] text" for received and
// "HH:MM <me> text" for our own, tinted by sender, with the ACK marker in a
// smaller face after the clock.
static lv_obj_t *chatMakeClassicRow(lv_obj_t *list, const lv_font_t *font, const ChatMsg &m,
                                    int msgIdx, const char *clock, bool isSelected) {
    const bool isMe = m.outgoing;
    char markBuf[24];
    const char *ackMark = isMe ? chatMarkerText(m, markBuf, sizeof(markBuf)) : nullptr;

    uint16_t textColor565 = (s_cfg.uiMode == UI_MODE_LIGHT) ? TFT_BLACK : TFT_WHITE;
    if (s_cfg.chatColorsEnabled) {
        textColor565 = isMe ? userMessageAccentColor565()
                            : (m.sender[0] ? senderBubbleColor565(m.sender) : textColor565);
    }
    if (isMe) textColor565 = chatAckColor565(m.ack, textColor565);

    char name[64];
    renderEmojiSafeText(isMe ? "me" : m.sender, name, sizeof(name));
    char body[400];
    renderEmojiSafeText(m.body(), body, sizeof(body));
    char tail[512];
    if (isMe) snprintf(tail, sizeof(tail), "<%s> %s", name, body);
    else if (name[0]) snprintf(tail, sizeof(tail), "[%s] %s", name, body);
    else snprintf(tail, sizeof(tail), "%s", body);

    lv_obj_t *sg = lv_spangroup_create(list);
    lv_obj_set_width(sg, lv_pct(100));
    lv_obj_set_height(sg, LV_SIZE_CONTENT);
    lv_obj_set_style_text_font(sg, font, 0);
    stylePaperMessageRow(sg);
    lv_obj_set_style_bg_opa(sg, LV_OPA_TRANSP, 0);
    lv_obj_set_style_pad_left(sg, 1, 0);
    lv_obj_set_style_pad_right(sg, 0, 0);
    lv_obj_set_style_pad_top(sg, 0, 0);
    lv_obj_set_style_pad_bottom(sg, 0, 0);
    lv_obj_set_style_text_color(sg, tftColorToLv(textColor565), 0);

    if (clock && clock[0]) {
        lv_span_t *sp = lv_spangroup_add_span(sg);
        lv_spangroup_set_span_text(sg, sp, clock);
    }
    if (ackMark) {
        lv_span_t *sp = lv_spangroup_add_span(sg);
        lv_style_set_text_font(lv_span_get_style(sp), chatAckMarkerFont(font));
        char markText[32];
        snprintf(markText, sizeof(markText), " %s", ackMark);
        lv_spangroup_set_span_text(sg, sp, markText);
    }
    {
        lv_span_t *sp = lv_spangroup_add_span(sg);
        char spaced[sizeof(tail) + 1];
        snprintf(spaced, sizeof(spaced), "%s%s", (clock && clock[0]) || ackMark ? " " : "", tail);
        lv_spangroup_set_span_text(sg, sp, spaced);
    }
    lv_spangroup_refresh(sg);

    if (isSelected) chatMarkSelectedRow(sg);
    chatAttachPress(sg, msgIdx);
    return sg;
}

// ── Rendering ────────────────────────────────────────────────────────────────
// FNV-1a over everything outside the thread itself that changes how it draws.
static uint32_t chatRenderContextSignature() {
    uint32_t h = 2166136261u;
    auto mix = [&](uint32_t v) { h = (h ^ v) * 16777619u; };
    mix((uint32_t)s_cfg.chatStyle);
    mix((uint32_t)s_cfg.chatNameStyle);
    mix((uint32_t)s_cfg.fontSize);
    mix((uint32_t)s_cfg.chatColorsEnabled);
    mix(s_cfg.chatColorSalt);
    mix((uint32_t)s_cfg.uiMode);
    mix((uint32_t)s_cfg.userMsgColor);
    mix((uint32_t)(s_pagerChatCursorMode ? 1u : 0u));
    mix((uint32_t)s_pagerChatCursorDisplayIndex);
    mix((uint32_t)i18nGetLang());
    return h;
}

// What the thread holds: its length, and its newest message's seq and ACK. A
// new message moves the first two; an ACK on an older one is caught because
// the event drain forces a refresh for it.
static uint32_t chatThreadRevision(const McThreadKey &key, int count) {
    uint32_t h = 2166136261u;
    auto mix = [&](uint32_t v) { h = (h ^ v) * 16777619u; };
    mix((uint32_t)count);
    ChatMsg last;
    if (count > 0 && chatMsgAt(key, count - 1, last)) {
        mix(last.seq);
        mix((uint32_t)last.ack);
        mix((uint32_t)last.rpt_n);
    }
    return h;
}

// The window of messages to build, [start, end). Messages map 1:1 to rows, so
// this is plain arithmetic: newest `maxMessages`, or centred on the cursor.
static void chatWindowRange(int count, int maxMessages, int focusMsg,
                            int *startOut, int *endOut, bool *moreAbove) {
    *startOut = 0;
    *endOut = count;
    *moreAbove = false;
    if (maxMessages <= 0 || count <= maxMessages) return;
    int first;
    if (focusMsg < 0) {
        first = count - maxMessages;
    } else {
        if (focusMsg >= count) focusMsg = count - 1;
        first = focusMsg - maxMessages / 2;
        if (first < 0) first = 0;
        if (first > count - maxMessages) first = count - maxMessages;
    }
    *startOut = first;
    *endOut = first + maxMessages;
    *moreAbove = (first > 0);
}

// Reaching the top of the list with older messages outside the window flags a
// grow; the rebuild runs on the next refresh, never inside the scroll event.
static void onChatListScroll(lv_event_t *e) {
    (void)e;
    if (!s_chatList) return;
    if (s_chatRebuilding) return;
    if (lv_obj_get_scroll_bottom(s_chatList) <= 0) return;
    if (!s_chatWindowMoreAbove || s_chatWindowGrowPending) return;
    if (lv_obj_get_scroll_top(s_chatList) > kChatWindowGrowScrollMargin) return;
    s_chatWindowGrowPending = true;
}

// The compose button only exists on touch layouts; T-Deck composes with Space.
// It reads Reply while someone else's message is highlighted.
static void refreshChatComposeButtonState() {
    if (!lvObjValid(s_chatNewMsgBtn)) return;
    if (isChatTab(s_activeChannel)) lv_obj_clear_flag(s_chatNewMsgBtn, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(s_chatNewMsgBtn, LV_OBJ_FLAG_HIDDEN);
    if (!lvObjValid(s_chatNewMsgLabel)) return;
    const bool reply = s_selectedMsgReplyPacketId != 0 && s_selectedMsgSenderNodeId != 0
                       && !isDmTab(s_activeChannel);   // a DM answers nobody else
    char text[64];
    snprintf(text, sizeof text, "%s  %s", reply ? LV_SYMBOL_NEW_LINE : LV_SYMBOL_EDIT,
             reply ? TR("Reply / New (hold)") : TR("New Message"));
    const char *cur = lv_label_get_text(s_chatNewMsgLabel);
    if (!cur || strcmp(cur, text) != 0) lv_label_set_text(s_chatNewMsgLabel, text);
}

#if UI_TOUCH_ONLY_PROFILE
// Set by a long press: LVGL still sends CLICKED on the release, which would
// otherwise turn the new message back into a reply.
static bool s_chatNewMsgLongPressed = false;

static void onChatNewMessagePressed(lv_event_t *e) {
    LV_UNUSED(e);
    if (s_chatNewMsgLongPressed) {
        s_chatNewMsgLongPressed = false;
        return;
    }
    if (s_legendModal) return;
    if (s_selectedMsgReplyPacketId != 0 && s_selectedMsgSenderNodeId != 0) {
        openComposePrompt(s_selectedMsgReplyPacketId, s_selectedMsgText);
    } else {
        openComposePrompt(0, nullptr, false);
    }
}

// A long press writes a new message even with a reply target highlighted.
static void onChatNewMessageLongPressed(lv_event_t *e) {
    LV_UNUSED(e);
    if (s_legendModal) return;
    s_chatNewMsgLongPressed = true;
    openComposePrompt(0, nullptr, false);
}
#endif

// Builds messages [startN, endN) of a thread into list, with the date
// markers between days, in the style the settings pick. Shared by the channel
// chat and room screens; press is what a tap on a message calls.
struct ChatRenderOut {
    lv_obj_t *last;
    lv_obj_t *selected;
    lv_obj_t *anchor;
};

static ChatRenderOut chatRenderThread(lv_obj_t *list, const McThreadKey &key, int startN,
                                      int endN, int selIdx, uint32_t anchorSeq,
                                      lv_event_cb_t press) {
    ChatRenderOut out{nullptr, nullptr, nullptr};
    const lv_font_t *font = scaledChatFont(kChannelChatFont);
    const uint8_t style = s_cfg.chatStyle;
    const bool bubbles = chatStyleUsesBubbles(style);
    const bool irc = (style == CHAT_STYLE_IRC);
    chatBubbleBeginRender(list);
    s_chatPressCb = press;

    uint32_t lastDateBucket = 0;
    for (int n = startN; n < endN; n++) {
        ChatMsg m;
        if (!chatMsgAt(key, n, m)) break;

        const uint32_t bucket = chatDateBucket(m.ts);
        if (bucket != 0 && bucket != lastDateBucket) {
            insertChatDateMarker(list, m.ts, font);
            lastDateBucket = bucket;
        }

        char clock[16];
        formatChatClock(m.ts, clock, sizeof(clock));
        const bool isSelected = n == selIdx;

        lv_obj_t *obj;
        if (bubbles)  obj = chatMakeBubble(list, m, n, clock, isSelected);
        else if (irc) obj = chatMakeIrcRow(list, font, m, n, clock, isSelected);
        else          obj = chatMakeClassicRow(list, font, m, n, clock, isSelected);

        out.last = obj;
        if (isSelected) out.selected = obj;
        if (anchorSeq != 0 && m.seq == anchorSeq) out.anchor = obj;

        // Classic messages are a bare line of text: reactions take the next.
        if (!bubbles && !irc) {
            const lv_color_t color = (s_cfg.uiMode == UI_MODE_LIGHT) ? lv_color_hex(0x16233A)
                                                                     : lv_color_hex(0xE8F1FF);
            if (lv_obj_t *reactions = chatMakeReactions(list, m, font, color)) {
                lv_obj_set_style_margin_left(reactions, 2, 0);
                out.last = reactions;
            }
        }

        // Classic draws one separator between messages, none after the last.
        if (!bubbles && !irc && n + 1 < endN) {
            lv_obj_t *sep = lv_obj_create(list);
            lv_obj_remove_style_all(sep);
            lv_obj_set_size(sep, lv_pct(100), 1);
            lv_obj_set_style_bg_color(sep, lv_color_hex(0x3F669F), 0);
            lv_obj_set_style_bg_opa(sep, LV_OPA_70, 0);
            uiInkFill(sep);
        }
    }
    s_chatPressCb = nullptr;
    return out;
}

static void refreshChatView(bool force) {
    if (!s_chatPanel || !s_chatList) return;

    refreshChatComposeButtonState();

    const bool haveChannel = isChatTab(s_activeChannel);
    const McThreadKey key = chatTabKey(haveChannel ? s_activeChannel : 0);
    const int count = haveChannel ? chatMsgCount(key) : 0;
    const uint32_t threadRev = chatThreadRevision(key, count);
    const uint32_t contextSig = chatRenderContextSignature();

    // A different channel starts with a small window again.
    const bool channelChanged = (s_activeChannel != s_chatWindowChannel);
    if (channelChanged) {
        s_chatWindowChannel = s_activeChannel;
        s_chatRenderWindowMsgs = kChatWindowBaseMsgs;
        s_chatWindowMoreAbove = false;
        s_chatWindowGrowPending = false;
        s_chatWindowAnchorActive = false;
    }

    if (!force && !s_chatWindowGrowPending && !s_chatScrollToLatestOnce
        && s_activeChannel == s_lastRenderedChannel
        && threadRev == s_lastChatThreadRevision
        && contextSig == s_lastChatContextSignature) {
        return;
    }

    s_chatRebuilding = true;

    const bool stickToBottom = force || s_chatScrollToLatestOnce || channelChanged
                               || (lv_obj_get_scroll_bottom(s_chatList) <= 6);
    const int32_t prevScrollY = channelChanged ? 0 : lv_obj_get_scroll_y(s_chatList);

    lv_obj_clean(s_chatList);
    lv_obj_t *lastMsgObj = nullptr;
    lv_obj_t *selectedMsgObj = nullptr;
    lv_obj_t *anchorObj = nullptr;

    if (count == 0) {
        s_chatWindowMoreAbove = false;
        s_chatWindowGrowPending = false;
        lv_obj_t *empty = lv_label_create(s_chatList);
        lv_obj_set_style_text_font(empty, scaledChatFont(kChannelChatFont), 0);
        lv_obj_set_style_text_color(empty, lv_color_hex(0xD9E8FF), 0);
        lv_label_set_text(empty, isGlobalTab(s_activeChannel) && !gcConnected()
                                     ? TR("Offline: Global needs internet")
                                 : haveChannel ? TR("No messages yet")
                                               : TR("No channels. Press A to add one."));
    } else {
        const bool cursorFocused = s_pagerChatCursorMode && s_pagerChatCursorDisplayIndex >= 0;
        const int focusMsg = cursorFocused ? s_pagerChatCursorDisplayIndex : -1;
        const int windowMsgs = cursorFocused ? kChatCursorWindowMsgs : s_chatRenderWindowMsgs;

        // Load older: remember the message at the top, then widen the window.
        uint32_t anchorSeq = 0;
        if (!cursorFocused && s_chatWindowGrowPending) {
            s_chatWindowGrowPending = false;
            int prevStart = 0, prevEnd = 0;
            bool prevMore = false;
            chatWindowRange(count, s_chatRenderWindowMsgs, -1, &prevStart, &prevEnd, &prevMore);
            ChatMsg top;
            if (chatMsgAt(key, prevStart, top)) {
                anchorSeq = top.seq;
                s_chatWindowAnchorActive = true;
            }
            s_chatRenderWindowMsgs += kChatWindowGrowMsgs;
        }

        int startN = 0, endN = count;
        bool moreAbove = false;
        chatWindowRange(count, windowMsgs, focusMsg, &startN, &endN, &moreAbove);
        s_chatWindowMoreAbove = cursorFocused ? false : moreAbove;

        const int selIdx = cursorFocused ? s_pagerChatCursorDisplayIndex : -1;
        const ChatRenderOut out = chatRenderThread(s_chatList, key, startN, endN, selIdx,
                                                   anchorSeq, onChatMessagePressed);
        lastMsgObj = out.last;
        selectedMsgObj = out.selected;
        anchorObj = out.anchor;
    }

    // Wrapped labels have no final height until layout runs.
    lv_obj_update_layout(s_chatList);
    bool overflow = lv_obj_get_scroll_bottom(s_chatList) > 0;
    lv_obj_set_scrollbar_mode(s_chatList, overflow ? LV_SCROLLBAR_MODE_ON : LV_SCROLLBAR_MODE_OFF);
    lv_obj_update_layout(s_chatList);

    if (s_chatWindowAnchorActive) {
        s_chatWindowAnchorActive = false;
        if (anchorObj) lv_obj_scroll_to_view(anchorObj, LV_ANIM_OFF);
        else lv_obj_scroll_to_y(s_chatList, prevScrollY, LV_ANIM_OFF);
    } else if (s_pagerChatCursorMode) {
        if (selectedMsgObj) lv_obj_scroll_to_view(selectedMsgObj, LV_ANIM_OFF);
        else lv_obj_scroll_to_y(s_chatList, prevScrollY, LV_ANIM_OFF);
    } else if (stickToBottom) {
        if (lastMsgObj) lv_obj_scroll_to_view(lastMsgObj, LV_ANIM_OFF);
        // scroll_to_view can leave a small gap; clamp to the absolute bottom.
        int32_t bottomGap = lv_obj_get_scroll_bottom(s_chatList);
        if (bottomGap > 0) {
            lv_obj_scroll_to_y(s_chatList, lv_obj_get_scroll_y(s_chatList) + bottomGap,
                               LV_ANIM_OFF);
        }
    } else {
        lv_obj_scroll_to_y(s_chatList, prevScrollY, LV_ANIM_OFF);
    }

    s_chatRebuilding = false;
    s_chatScrollToLatestOnce = false;
    s_lastRenderedChannel = s_activeChannel;
    s_lastRenderedCount = count;
    s_lastChatThreadRevision = threadRev;
    s_lastChatContextSignature = contextSig;
}

// A tap selects the message; a tap on the selected message (someone else's)
// opens a reply that mentions its sender.
// The repeaters heard passing on one of our messages (McMsg::rpt), by name
// where a contact or heard node matches. False for someone else's message.
static bool openRepeatersModal(const McMsg &m) {
    if (!m.outgoing) return false;
    char text[400];
    if (m.rpt_n == 0) {
        snprintf(text, sizeof(text), "%s", TR("No repeater has been heard passing this on yet."));
    } else {
        size_t n = (size_t)snprintf(text, sizeof(text), TR("Repeaters heard: %u"), (unsigned)m.rpt_n);
        const int kept = m.rpt_n < McStore::kMaxRepeaterIds ? m.rpt_n : McStore::kMaxRepeaterIds;
        for (int i = 0; i < kept && n < sizeof(text); i++) {
            char name[40];
            the_mesh.hopName(m.rpt[i], m.rpt_sz, name, sizeof(name));
            char safe[64];
            renderEmojiSafeText(name, safe, sizeof(safe));
            n += (size_t)snprintf(text + n, sizeof(text) - n, "\n%s", safe);
        }
        if (m.rpt_n > kept && n < sizeof(text)) {
            n += (size_t)snprintf(text + n, sizeof(text) - n, "\n");
            if (n < sizeof(text)) {
                snprintf(text + n, sizeof(text) - n, TR("and %u more"), (unsigned)(m.rpt_n - kept));
            }
        }
    }
    openCfgActionMessageModal(text, TR("Repeats heard"));
    return true;
}

// The selected channel or direct message, when it is one of ours: its repeaters.
static bool openSelectedRepeatersModal() {
    if (!(isMeshChannel(s_activeChannel) || isDmTab(s_activeChannel)) || s_pagerChatCursorDisplayIndex < 0) return false;
    ChatMsg m;
    if (!chatMsgAt(chatTabKey(s_activeChannel),
                        s_pagerChatCursorDisplayIndex, m)) {
        return false;
    }
    return openRepeatersModal(m);
}

static void onChatMessagePressed(lv_event_t *e) {
    const int idx = (int)(intptr_t)lv_event_get_user_data(e);
    if (s_pagerChatCursorMode && idx == s_pagerChatCursorDisplayIndex) {
        if (s_selectedMsgSenderNodeId != 0) {
            openComposePrompt(1, s_selectedMsgText);
        } else {
            openSelectedRepeatersModal();
        }
        return;
    }
    s_pagerChatCursorMode = true;
    pagerSelectChatCursorIndex(idx);
    refreshChatView(true);
}
