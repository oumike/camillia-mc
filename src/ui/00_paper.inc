// SPDX-License-Identifier: GPL-3.0-or-later
// Part of main_lvgl.cpp: how the shared UI draws on a 1-bit e-paper panel.
// Included in order from main_lvgl.cpp as one translation unit; not built on its own.
//
// The T-Deck Pro (HAS_UI_THEMES 0) has two tones and no in-between: LVGL cuts
// every pixel at half luminance, so a theme's colours come out black or white by
// accident and a translucent fill comes out solid or not at all. camillia-mt
// answers that with a second set of colours at each place it draws. Here the
// style setters themselves answer it, for every fragment below at once, so a new
// screen is readable on paper without anything written for it:
//
//   text, borders, outlines and lines are ink;
//   fills are paper, and a fill meant to be see-through is not drawn;
//   shadows are not drawn, and scrollbars only by serviceScrollRail().
//
// Selection is then the border: rows and buttons are 2 px or more when selected.
// What has to be solid ink (a rule, a battery dot) says so with uiInkFill().

// The right-hand gap a scrolling list keeps: its scrollbar, and on the T-Deck Pro
// the page buttons beside it (serviceScrollRail()).
#if defined(DEVICE_TDECK_PRO)
static constexpr int kScrollRailW = 26;
static constexpr int kListPadRight = kScrollRailW + 6;
#else
static constexpr int kListPadRight = 6;
#endif

#if !HAS_UI_THEMES
static inline lv_color_t paperInk()   { return lv_color_make(0, 0, 0); }
static inline lv_color_t paperWhite() { return lv_color_make(255, 255, 255); }

static inline bool paperIsScrollbar(lv_style_selector_t sel) {
    return lv_obj_style_get_selector_part(sel) == LV_PART_SCROLLBAR;
}
static inline void paperBgColor(lv_obj_t *o, lv_color_t, lv_style_selector_t sel) {
    lv_obj_set_style_bg_color(o, paperWhite(), sel);
}
static inline void paperBgOpa(lv_obj_t *o, lv_opa_t opa, lv_style_selector_t sel) {
    const bool drawn = opa == LV_OPA_COVER && !paperIsScrollbar(sel);
    lv_obj_set_style_bg_opa(o, drawn ? LV_OPA_COVER : LV_OPA_TRANSP, sel);
}
static inline lv_opa_t paperOpa(lv_opa_t opa) {
    return opa == LV_OPA_TRANSP ? LV_OPA_TRANSP : LV_OPA_COVER;
}

// A solid black fill: rules, dots and pins.
static inline void uiInkFill(lv_obj_t *o) {
    lv_obj_set_style_bg_color(o, paperInk(), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
}

// LVGL's theme gives a button white text, which its label inherits: invisible
// here on the button's white.
static inline lv_obj_t *paperButtonCreate(lv_obj_t *parent) {
    lv_obj_t *b = lv_button_create(parent);
    if (b) lv_obj_set_style_text_color(b, paperInk(), 0);
    return b;
}
#undef lv_btn_create
#define lv_btn_create(parent) paperButtonCreate(parent)

// The colour argument is still evaluated, so nothing it calls goes unused.
#define lv_obj_set_style_bg_color(o, c, sel)      paperBgColor((o), (c), (sel))
#define lv_obj_set_style_bg_opa(o, opa, sel)      paperBgOpa((o), (opa), (sel))
#define lv_obj_set_style_text_color(o, c, sel)    (lv_obj_set_style_text_color)((o), ((void)(c), paperInk()), (sel))
#define lv_obj_set_style_text_opa(o, opa, sel)    (lv_obj_set_style_text_opa)((o), paperOpa(opa), (sel))
#define lv_obj_set_style_border_color(o, c, sel)  (lv_obj_set_style_border_color)((o), ((void)(c), paperInk()), (sel))
#define lv_obj_set_style_border_opa(o, opa, sel)  (lv_obj_set_style_border_opa)((o), paperOpa(opa), (sel))
#define lv_obj_set_style_outline_color(o, c, sel) (lv_obj_set_style_outline_color)((o), ((void)(c), paperInk()), (sel))
#define lv_obj_set_style_outline_opa(o, opa, sel) (lv_obj_set_style_outline_opa)((o), paperOpa(opa), (sel))
#define lv_obj_set_style_line_color(o, c, sel)    (lv_obj_set_style_line_color)((o), ((void)(c), paperInk()), (sel))
#define lv_obj_set_style_line_opa(o, opa, sel)    (lv_obj_set_style_line_opa)((o), paperOpa(opa), (sel))
#define lv_obj_set_style_shadow_width(o, w, sel)  (lv_obj_set_style_shadow_width)((o), ((void)(w), 0), (sel))
#define lv_style_set_text_color(s, c)             (lv_style_set_text_color)((s), ((void)(c), paperInk()))
#else
static inline void uiInkFill(lv_obj_t *) {}
#endif

// The border of a list row that is not selected. On paper the border is all
// that says "selected", so an idle row has none.
static constexpr int kIdleRowBorder = HAS_UI_THEMES ? 1 : 0;
