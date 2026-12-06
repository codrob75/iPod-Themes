/*
 * iPod Themes — pick the iPod's colour theme (wallpaper, clock face, accents).
 *
 * The OS picks its wallpaper from the "device colour", so switching it live
 * swaps the theme. The app shows an iPod nano photo recoloured to the chosen
 * theme; tap a colour dot, or use < and >. Reset restores the factory colour.
 *
 * The choice is stored in /Library/devcolor, which the resident re-applies on
 * every boot.
 */
#include "hb_sdk.h"
#include "hb_prefs.h"
#include "hb_sysfx.h"
#include "lvgl/lvgl.h"
#include "ipod_img.h"      /* IPOD_W, IPOD_H, IPOD_DATA, IPOD_SX0.. (screen box) */

/* Colours 0-7 are the 2012 set; 8-11 are 2015-only. Raise to 12 on 2015 firmware. */
#define NUM_COLORS 8

#define SAVE_PATH "/Library/devcolor"

static const char *const NAMES[12] = {
    "Space Gray", "Silver", "Blue", "Green", "Yellow", "Pink",
    "Purple", "Red", "Gray (2015)", "Gold", "Pink (2015)", "Blue (2015)"
};

/* Body colour the iPod photo is recoloured to for each theme. */
static const uint32_t BODY[12] = {
    0x4d4f53, 0xb4b8be, 0x2a8fd8, 0x7dc243, 0xf6d33e, 0xe82878,
    0x8b5fbf, 0xe0262d, 0x5b5f66, 0xd9b66a, 0xf0709b, 0x4a90d9
};

static uint8_t   s_canvas_buf[IPOD_W * IPOD_H * 4] __attribute__((aligned(4)));
static int       s_idx = 0;
static lv_obj_t *s_canvas;
static lv_obj_t *s_name_lbl, *s_saved_lbl;
static lv_obj_t *s_dot[12];

static int load_choice(void);

/* Recolour the photo for theme `idx` into the canvas buffer.
 * Each source pixel is 4 bytes: RGB565 base (2), body-shade (1), and a byte
 * holding body-mask (high nibble) + silhouette alpha (low nibble). */
static void draw_ipod(int idx)
{
    const uint32_t T  = BODY[idx];
    const uint32_t tr = (T >> 16) & 255u, tg = (T >> 8) & 255u, tb = T & 255u;
    const uint32_t bg = hb_color_bg();
    const uint32_t br = (bg >> 16) & 255u, bgc = (bg >> 8) & 255u, bb = bg & 255u;
    uint32_t *out = (uint32_t *)s_canvas_buf;
    const uint8_t *p = IPOD_DATA;
    int x, y;

    for (y = 0; y < IPOD_H; y++) {
        for (x = 0; x < IPOD_W; x++, p += 4, out++) {
            uint32_t al = p[3] & 15u, m = p[3] >> 4;
            uint32_t v, r, g, b;

            if (al == 0) { *out = bg; continue; }

            v = (uint32_t)p[0] | ((uint32_t)p[1] << 8);
            r = (v >> 11) & 31u; g = (v >> 5) & 63u; b = v & 31u;
            r = (r << 3) | (r >> 2);
            g = (g << 2) | (g >> 4);
            b = (b << 3) | (b >> 2);

            if (m) {                               /* body-coloured part */
                uint32_t f = p[2];
                uint32_t cr = (tr * f) >> 7, cg = (tg * f) >> 7, cb = (tb * f) >> 7;
                if (cr > 255u) cr = 255u;
                if (cg > 255u) cg = 255u;
                if (cb > 255u) cb = 255u;
                r = (r * (15u - m) + cr * m) / 15u;
                g = (g * (15u - m) + cg * m) / 15u;
                b = (b * (15u - m) + cb * m) / 15u;
            } else if (idx == 0 &&
                       (x < IPOD_SX0 || x > IPOD_SX1 || y < IPOD_SY0 || y > IPOD_SY1) &&
                       r > 130u && g > 130u && b > 130u) {
                /* Space Gray has a black front: flip the white glass dark. */
                r = 0x26u + (255u - r) / 3u;
                g = 0x26u + (255u - g) / 3u;
                b = 0x28u + (255u - b) / 3u;
            }

            if (al < 15u) {                        /* anti-aliased silhouette edge */
                r = (br * (15u - al) + r * al) / 15u;
                g = (bgc * (15u - al) + g * al) / 15u;
                b = (bb * (15u - al) + b * al) / 15u;
            }
            *out = (r << 16) | (g << 8) | b;
        }
    }
    lv_obj_invalidate(s_canvas);
}

static void refresh(void)
{
    int cur = hb_devcolor_get();          /* re-read what actually stuck */
    int sv, i;
    if (cur >= 0 && cur < NUM_COLORS) s_idx = cur;

    lv_label_set_text(s_name_lbl, NAMES[s_idx]);
    draw_ipod(s_idx);
    for (i = 0; i < NUM_COLORS; i++)
        lv_obj_set_style_border_width(s_dot[i], i == s_idx ? 3 : 0, 0);

    sv = load_choice();
    if (sv < 0) {
        lv_label_set_text(s_saved_lbl, "saved: none");
    } else {
        static char t[24] = "saved: ";
        int k = 7, j;
        for (j = 0; NAMES[sv][j] && k < 22; j++) t[k++] = NAMES[sv][j];
        t[k] = 0;
        lv_label_set_text(s_saved_lbl, t);
    }
}

static void save_choice(int idx)
{
    char b[4];
    static unsigned char tick;
    int n = 0;
    if (idx >= 10) b[n++] = '0' + idx / 10;
    b[n++] = '0' + idx % 10;
    /* The OS file cache can hold the most recent write back, so a restart
     * would find the previous value. Write the value, touch a second file,
     * then write the value again so the real one is pushed to disk. */
    hb_fs_write(SAVE_PATH, b, (uint32_t)n);
    tick++;
    hb_fs_write("/Library/.wpsync", &tick, 1);
    hb_fs_write(SAVE_PATH, b, (uint32_t)n);
}

static int load_choice(void)
{
    char b[4] = {0};
    int v;
    if (hb_fs_read(SAVE_PATH, b, 3) == 0 || b[0] < '0' || b[0] > '9')
        return -1;
    v = b[0] - '0';
    if (b[1] >= '0' && b[1] <= '9') v = v * 10 + (b[1] - '0');
    return (v < NUM_COLORS) ? v : -1;
}

static void set_color(int idx)
{
    s_idx = (idx + NUM_COLORS) % NUM_COLORS;
    hb_devcolor_set(s_idx);
    save_choice(s_idx);
    refresh();
}

static void on_prev(lv_event_t *e)  { (void)e; set_color(s_idx - 1); }
static void on_next(lv_event_t *e)  { (void)e; set_color(s_idx + 1); }
static void on_dot(lv_event_t *e)
{
    set_color((int)(uintptr_t)lv_event_get_user_data(e));
}
static void on_reset(lv_event_t *e)
{
    (void)e;
    hb_devcolor_reset();
    hb_fs_remove(SAVE_PATH);      /* no saved choice -> factory colour at boot */
    refresh();
}

static lv_obj_t *mk_btn(lv_obj_t *p, const char *txt, int w, int h,
                        lv_event_cb_t cb)
{
    lv_obj_t *b = lv_button_create(p);
    lv_obj_set_size(b, w, h);
    lv_obj_set_style_bg_color(b, lv_color_hex(hb_color_surface()), 0);
    lv_obj_set_style_radius(b, 12, 0);
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *l = lv_label_create(b);
    lv_label_set_text(l, txt);
    lv_obj_set_style_text_color(l, lv_color_hex(hb_color_text()), 0);
    lv_obj_set_style_text_font(l, &lv_font_montserrat_20, 0);
    lv_obj_center(l);
    return b;
}

HB_APP_ENTRY(payload_entry)
{
    int i, saved;
    hb_trace_init();

    lv_obj_t *scr = lv_screen_active();
    lv_obj_set_style_bg_color(scr, lv_color_hex(hb_color_bg()), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);

    /* the iPod photo, centred at the top (124 x 234) */
    s_canvas = lv_canvas_create(scr);
    lv_canvas_set_buffer(s_canvas, s_canvas_buf, IPOD_W, IPOD_H,
                         LV_COLOR_FORMAT_XRGB8888);
    lv_obj_align(s_canvas, LV_ALIGN_TOP_MID, 0, 6);
    lv_obj_clear_flag(s_canvas, LV_OBJ_FLAG_SCROLLABLE);

    s_name_lbl = lv_label_create(scr);
    lv_obj_set_style_text_color(s_name_lbl, lv_color_hex(hb_color_text()), 0);
    lv_obj_set_style_text_font(s_name_lbl, &lv_font_montserrat_20, 0);
    lv_obj_align(s_name_lbl, LV_ALIGN_TOP_MID, 0, 246);

    /* one tappable dot per colour: 8 x 22 + 7 x 6 = 218 wide */
    for (i = 0; i < NUM_COLORS; i++) {
        lv_obj_t *d = lv_button_create(scr);
        lv_obj_set_size(d, 22, 22);
        lv_obj_set_pos(d, 11 + i * 28, 278);
        lv_obj_set_style_radius(d, 11, 0);
        lv_obj_set_style_bg_color(d, lv_color_hex(BODY[i]), 0);
        lv_obj_set_style_border_color(d, lv_color_hex(0xffffff), 0);
        lv_obj_set_style_border_width(d, 0, 0);
        lv_obj_set_style_pad_all(d, 0, 0);
        lv_obj_add_event_cb(d, on_dot, LV_EVENT_CLICKED,
                            (void *)(uintptr_t)i);
        s_dot[i] = d;
    }

    lv_obj_t *prev = mk_btn(scr, "<", 100, 44, on_prev);
    lv_obj_align(prev, LV_ALIGN_TOP_LEFT, 14, 312);
    lv_obj_t *next = mk_btn(scr, ">", 100, 44, on_next);
    lv_obj_align(next, LV_ALIGN_TOP_RIGHT, -14, 312);
    lv_obj_t *rst = mk_btn(scr, "Reset", 212, 36, on_reset);
    lv_obj_align(rst, LV_ALIGN_TOP_MID, 0, 364);

    s_saved_lbl = lv_label_create(scr);
    lv_obj_set_style_text_color(s_saved_lbl, lv_color_hex(hb_color_text_dim()), 0);
    lv_obj_set_style_text_font(s_saved_lbl, &lv_font_montserrat_14, 0);
    lv_obj_align(s_saved_lbl, LV_ALIGN_TOP_MID, 0, 408);

    /* Re-apply a saved choice if the OS is not already showing it. */
    saved = load_choice();
    if (saved >= 0 && saved != hb_devcolor_get())
        hb_devcolor_set(saved);
    refresh();
}
