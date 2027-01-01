#include "face.h"
#include "xswatch.h"

#include <stdio.h>
#include <string.h>

#if defined(PBL_COLOR)
#define XS_IS_COLOR 1
#else
#define XS_IS_COLOR 0
#endif

#if !defined(PBL_ROUND)
// Pixel wordmark "swatch" (55 x 14, MSB = leftmost column) traced from the original face.
static const uint64_t k_wordmark[14] = {
  0x00000000000060ULL, 0x00000000000060ULL, 0x00000000300060ULL, 0x00000000300060ULL,
  0x1C300C38783866ULL, 0x3E11887C787C7FULL, 0x631188C630C461ULL, 0x60118806308061ULL,
  0x3812080E308061ULL, 0x0E0250C6308061ULL, 0x030E7086308061ULL, 0x610C308630C661ULL,
  0x370C30FE187C61ULL, 0x1C042062083861ULL
};
#endif

// "SWISS" pixel mark (19 x 5, '1' = ink), drawn under the swatch wordmark on every model.
static const char *const k_swiss[5] = {
  "1110101010101110111",
  "1000101010101000100",
  "1110101010101110111",
  "0010101010100010001",
  "1110111110101110111",
};

// ---------------------------------------------------------------- colours

static uint32_t rgb_luma(uint32_t rgb) {
  uint32_t r = (rgb >> 16) & 0xFF;
  uint32_t g = (rgb >> 8) & 0xFF;
  uint32_t b = rgb & 0xFF;
  return (r * 30 + g * 59 + b * 11) / 100;
}

static GColor to_gcolor(uint32_t rgb) {
#if XS_IS_COLOR
  return GColorFromHEX(rgb);
#else
  return rgb_luma(rgb) >= 128 ? GColorWhite : GColorBlack;
#endif
}

static GColor bg_color(void) {
  return to_gcolor(g_settings.bg);
}

static GColor ink_color(void) {
  return rgb_luma(g_settings.bg) >= 140 ? GColorBlack : GColorWhite;
}

static GColor hand_fill_color(void) {
#if XS_IS_COLOR
  return GColorFromHEX(g_settings.hand_color);
#else
  return GColorWhite;
#endif
}

static GColor hand_outline_color(void) {
#if XS_IS_COLOR
  // Light hands get a black outline, dark hands a white one, so they read on any face.
  return rgb_luma(g_settings.hand_color) >= 140 ? GColorBlack : GColorWhite;
#else
  return GColorBlack;
#endif
}

// ---------------------------------------------------------------- text helpers

static GSize measure_text(const char *text, GFont font) {
  return graphics_text_layout_get_content_size(text, font, GRect(0, 0, 300, 200),
                                               GTextOverflowModeFill, GTextAlignmentLeft);
}

static void draw_text_call(GContext *ctx, const char *text, GFont font, GRect box,
                           GTextAlignment align, void *attrs) {
  (void)attrs;
  graphics_draw_text(ctx, text, font, box, GTextOverflowModeFill, align, NULL);
}

// Draws text so the ink (cap height) is vertically centred on cy. ink_h and ink_offset
// are the glyph height and its offset below the top of the text box for the font.
static void draw_ink_text_centred_y(GContext *ctx, const char *text, GFont font, GColor color,
                                    int x, int cy, int w, GTextAlignment align, int ink_h,
                                    int ink_offset) {
  int ty = cy - ink_h / 2 - ink_offset;
  graphics_context_set_text_color(ctx, color);
  draw_text_call(ctx, text, font, GRect(x, ty, w, 30), align, NULL);
}

#if !defined(PBL_ROUND)
static void draw_text_in(GContext *ctx, const char *text, GFont font, GColor color, GRect box,
                         GTextAlignment align) {
  GSize ts = measure_text(text, font);
  int ty = box.origin.y + (box.size.h - ts.h) / 2;
  graphics_context_set_text_color(ctx, color);
  draw_text_call(ctx, text, font, GRect(box.origin.x, ty, box.size.w, ts.h + 6), align, NULL);
}
#endif

#if defined(PBL_ROUND)
static void draw_text_centre(GContext *ctx, const char *text, GFont font, GColor color, int cx,
                             int cy, int max_w) {
  GSize ts = measure_text(text, font);
  graphics_context_set_text_color(ctx, color);
  draw_text_call(ctx, text, font, GRect(cx - max_w / 2, cy - ts.h / 2, max_w, ts.h + 6),
                     GTextAlignmentCenter, NULL);
}
#endif

static const char *const k_weekdays[7] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};

static const char *weekday_name(int wday) {
  return (wday >= 0 && wday < 7) ? k_weekdays[wday] : "";
}

// Single line date for the round face and the day-only rect mode.
static bool format_date(char *buf, size_t n, const struct tm *t, uint8_t mode) {
  int mon = (t->tm_mon >= 0 && t->tm_mon < 12) ? t->tm_mon + 1 : 1;
  int year2 = ((t->tm_year + 1900) % 100 + 100) % 100;
  switch (mode) {
    case XS_DATE_DAY:
      snprintf(buf, n, "%d", t->tm_mday);
      return true;
    case XS_DATE_WEEKDAY:
      snprintf(buf, n, "%s %d", weekday_name(t->tm_wday), t->tm_mday);
      return true;
    case XS_DATE_MDY:
      snprintf(buf, n, "%d/%d/%02d", mon, t->tm_mday, year2);
      return true;
    case XS_DATE_DMY:
      snprintf(buf, n, "%d/%d/%02d", t->tm_mday, mon, year2);
      return true;
    default:
      buf[0] = '\0';
      return false;
  }
}

static void format_temp(char *buf, size_t n) {
  if (!g_weather_valid) {
    snprintf(buf, n, "--\xC2\xB0");
    return;
  }
  int t = g_weather_temp_c;
  if (g_settings.temp_unit == XS_UNIT_F) {
    t = (t >= 0) ? (t * 9 + 2) / 5 + 32 : (t * 9 - 2) / 5 + 32;
  }
  if (g_settings.temp_show_unit) {
    snprintf(buf, n, "%d\xC2\xB0%s", t, g_settings.temp_unit == XS_UNIT_F ? "F" : "C");
  } else {
    snprintf(buf, n, "%d\xC2\xB0", t);
  }
}

// Optional inscription along the top of the dial. On round faces these are curved
// bitmaps (see tools/make_copy_text.py); on rectangular faces a straight line of text
// centred along the top edge.
#if defined(PBL_ROUND)
static void draw_top_text_round(GContext *ctx, int cx, int cy, int R, GColor ink) {
  uint8_t mode = g_settings.top_text;
  if (mode == XS_TOP_OFF) return;
  bool white = gcolor_equal(ink, GColorWhite);
  bool large = R >= 110;
  bool swatch = (mode == XS_TOP_SWATCH);
  uint32_t rid;
  if (swatch) {
    rid = large ? (white ? RESOURCE_ID_COPY87_260_WHT : RESOURCE_ID_COPY87_260_BLK)
                : (white ? RESOURCE_ID_COPY87_180_WHT : RESOURCE_ID_COPY87_180_BLK);
  } else {
    rid = large ? (white ? RESOURCE_ID_COPY_260_WHT : RESOURCE_ID_COPY_260_BLK)
                : (white ? RESOURCE_ID_COPY_180_WHT : RESOURCE_ID_COPY_180_BLK);
  }
  GBitmap *bmp = gbitmap_create_with_resource(rid);
  if (!bmp) return;
  graphics_context_set_compositing_mode(ctx, GCompOpSet);
  graphics_draw_bitmap_in_rect(ctx, bmp, GRect(cx - R, cy - R, 2 * R, 2 * R));
  graphics_context_set_compositing_mode(ctx, GCompOpAssign);
  gbitmap_destroy(bmp);
}
#else
static const char *top_text_string(void) {
  if (g_settings.top_text == XS_TOP_SWATCH) return "\xC2\xA9 1987 SWATCH AG";
  if (g_settings.top_text == XS_TOP_PEBBLE) return "\xC2\xA9 PEBBLE 2027";
  return "";
}

static void draw_top_text_rect(GContext *ctx, int cx, int cy, GColor ink) {
  const char *text = top_text_string();
  if (!text[0]) return;
  GFont font = fonts_get_system_font(FONT_KEY_GOTHIC_09);
  GSize ts = measure_text(text, font);
  draw_ink_text_centred_y(ctx, text, font, ink, cx - ts.w / 2, cy, ts.w + 4, GTextAlignmentLeft,
                          6, 4);
}
#endif

// ---------------------------------------------------------------- shapes

static void fill_poly4(GContext *ctx, GPoint *pts) {
  GPathInfo info = {.num_points = 4, .points = pts};
  GPath *path = gpath_create(&info);
  if (!path) return;
  gpath_draw_filled(ctx, path);
  gpath_destroy(path);
}

static GPoint dir_point(int cx, int cy, int32_t angle, int len) {
  int32_t s = sin_lookup(angle);
  int32_t c = cos_lookup(angle);
  return GPoint(cx + (int)((int64_t)s * len / TRIG_MAX_ANGLE),
                cy - (int)((int64_t)c * len / TRIG_MAX_ANGLE));
}

static int32_t hour_angle(const struct tm *t) {
  int h = ((t->tm_hour % 12) + 12) % 12;
  int sec = h * 3600 + t->tm_min * 60 + t->tm_sec;
  return (int32_t)(((int64_t)sec * TRIG_MAX_ANGLE) / (12 * 3600));
}

static int32_t minute_angle(const struct tm *t) {
  int sec = t->tm_min * 60 + t->tm_sec;
  return (int32_t)(((int64_t)sec * TRIG_MAX_ANGLE) / 3600);
}

static int32_t second_angle(const struct tm *t) {
  return (int32_t)(((int64_t)(t->tm_sec % 60) * TRIG_MAX_ANGLE) / 60);
}

// ---------------------------------------------------------------- icons and hands

static void draw_battery_icon(GContext *ctx, int x, int y, int w, int h, int pct, GColor ink) {
  if (pct < 0) pct = 0;
  if (pct > 100) pct = 100;
  int nub_w = (w >= 16) ? 3 : 2;
  int body_w = w - nub_w;
  if (body_w < 4) body_w = 4;
  int nub_h = h / 2;
  if (nub_h < 2) nub_h = 2;
  if (nub_h > h - 2) nub_h = h - 2;
  if (nub_h < 2) nub_h = 2;
  int radius = h / 4;
  if (radius < 1) radius = 1;
  graphics_context_set_stroke_color(ctx, ink);
  graphics_context_set_stroke_width(ctx, 1);
  graphics_context_set_fill_color(ctx, ink);
  GRect body = GRect(x, y, body_w, h);
  graphics_draw_round_rect(ctx, body, radius);
  // Terminal nub on the right, flush against the body so it never looks detached.
  graphics_fill_rect(ctx, GRect(x + body_w, y + (h - nub_h) / 2, nub_w, nub_h), 0, GCornerNone);
  // Charge level.
  int inset = (h >= 13) ? 2 : 1;
  int inner_w = body_w - 2 * inset;
  int inner_h = h - 2 * inset;
  if (inner_w > 0 && inner_h > 0 && pct > 0) {
    int fill_w = (inner_w * pct + 50) / 100;
    if (fill_w < 1) fill_w = 1;
    if (fill_w > inner_w) fill_w = inner_w;
    graphics_fill_rect(ctx, GRect(x + inset, y + inset, fill_w, inner_h), inset > 1 ? 1 : 0,
                       GCornersAll);
  }
}

static GPoint norm_pt(int x, int y, int w, int h, int u, int v) {
  return GPoint(x + (w - 1) * u / 100, y + (h - 1) * v / 100);
}

static void draw_bt_icon(GContext *ctx, int cx, int cy, int h, bool connected, GColor ink) {
  int w = (h * 62 + 50) / 100;
  if (w < 5) w = 5;
  int x = cx - w / 2;
  int y = cy - h / 2;
  int sw = h >= 18 ? 2 : 1;
  graphics_context_set_stroke_color(ctx, ink);
  graphics_context_set_stroke_width(ctx, sw);
  graphics_draw_line(ctx, norm_pt(x, y, w, h, 38, 3), norm_pt(x, y, w, h, 38, 97));
  graphics_draw_line(ctx, norm_pt(x, y, w, h, 38, 3), norm_pt(x, y, w, h, 100, 30));
  graphics_draw_line(ctx, norm_pt(x, y, w, h, 100, 30), norm_pt(x, y, w, h, 0, 80));
  graphics_draw_line(ctx, norm_pt(x, y, w, h, 0, 20), norm_pt(x, y, w, h, 100, 70));
  graphics_draw_line(ctx, norm_pt(x, y, w, h, 100, 70), norm_pt(x, y, w, h, 38, 97));
  if (!connected) {
    graphics_context_set_stroke_width(ctx, sw + 1);
    graphics_draw_line(ctx, GPoint(x - 1, y - 1), GPoint(x + w + 1, y + h + 1));
  }
  graphics_context_set_stroke_width(ctx, 1);
}

static void draw_baton_hand(GContext *ctx, int cx, int cy, int32_t angle, int len, int back,
                            int half_w, GColor fill, GColor outline) {
  int32_t s = sin_lookup(angle);
  int32_t c = cos_lookup(angle);
  int dx = (int)((int64_t)s * len / TRIG_MAX_ANGLE);
  int dy = -(int)((int64_t)c * len / TRIG_MAX_ANGLE);
  int bx = (int)((int64_t)s * back / TRIG_MAX_ANGLE);
  int by = -(int)((int64_t)c * back / TRIG_MAX_ANGLE);
  int px = (int)((int64_t)c * half_w / TRIG_MAX_ANGLE);
  int py = (int)((int64_t)s * half_w / TRIG_MAX_ANGLE);
  GPoint pts[4] = {
      GPoint(cx + dx + px, cy + dy + py),
      GPoint(cx + dx - px, cy + dy - py),
      GPoint(cx - bx - px, cy - by - py),
      GPoint(cx - bx + px, cy - by + py),
  };
  GPathInfo info = {.num_points = 4, .points = pts};
  GPath *path = gpath_create(&info);
  if (!path) return;
  graphics_context_set_fill_color(ctx, fill);
  graphics_context_set_stroke_color(ctx, outline);
  graphics_context_set_stroke_width(ctx, 1);
  gpath_draw_filled(ctx, path);
  gpath_draw_outline(ctx, path);
  gpath_destroy(path);
}

static void draw_seconds_hand(GContext *ctx, int cx, int cy, int R, int32_t angle) {
  GColor col = to_gcolor(g_settings.sec_color);
  int tip = R * 90 / 100;
  int tail = R * 28 / 100;
  int needle_w = R * 18 / 1000;
  if (needle_w < 1) needle_w = 1;
  int paddle_w = R * 46 / 1000;
  if (paddle_w < 2) paddle_w = 2;
  GPoint p_tip = dir_point(cx, cy, angle, tip);
  GPoint p_tail = dir_point(cx, cy, angle, -tail);
  GPoint p_pad = dir_point(cx, cy, angle, -(tail * 40 / 100));
  graphics_context_set_stroke_color(ctx, col);
  graphics_context_set_stroke_width(ctx, needle_w);
  graphics_draw_line(ctx, p_tip, p_tail);
  graphics_context_set_stroke_width(ctx, paddle_w);
  graphics_draw_line(ctx, p_pad, p_tail);
  graphics_context_set_stroke_width(ctx, 1);
}

static void draw_hub(GContext *ctx, int cx, int cy, int R) {
  int r = R * 75 / 1000;
  if (r < 4) r = 4;
  graphics_context_set_fill_color(ctx, hand_fill_color());
  graphics_context_set_stroke_color(ctx, hand_outline_color());
  graphics_context_set_stroke_width(ctx, 1);
  graphics_fill_circle(ctx, GPoint(cx, cy), r);
  graphics_draw_circle(ctx, GPoint(cx, cy), r);
  int inner = r / 2;
  if (inner >= 2) graphics_draw_circle(ctx, GPoint(cx, cy), inner);
}

// ---------------------------------------------------------------- weather symbols

enum { WX_NONE = -1, WX_CLEAR, WX_PARTLY, WX_CLOUD, WX_FOG, WX_DRIZZLE, WX_RAIN, WX_SNOW, WX_THUNDER, WX_KIND_COUNT };

static int weather_kind(int code) {
  switch (code) {
    case 0: return WX_CLEAR;
    case 1: case 2: return WX_PARTLY;
    case 3: return WX_CLOUD;
    case 45: case 48: return WX_FOG;
    case 51: case 53: case 55: case 56: case 57: return WX_DRIZZLE;
    case 61: case 63: case 65: case 66: case 67: case 80: case 81: case 82: return WX_RAIN;
    case 71: case 73: case 75: case 77: case 85: case 86: return WX_SNOW;
    case 95: case 96: case 99: return WX_THUNDER;
    default: return WX_NONE;
  }
}

// Weather icons: Lucide (ISC licence, https://lucide.dev) rasterised to 16 px and 22 px
// in black and white; see tools/README for the exact source list.
static const uint32_t k_wx_16_blk[WX_KIND_COUNT] = {
    RESOURCE_ID_WX_CLEAR_16_BLK,  RESOURCE_ID_WX_PARTLY_16_BLK, RESOURCE_ID_WX_CLOUD_16_BLK,
    RESOURCE_ID_WX_FOG_16_BLK,    RESOURCE_ID_WX_DRIZZLE_16_BLK, RESOURCE_ID_WX_RAIN_16_BLK,
    RESOURCE_ID_WX_SNOW_16_BLK,   RESOURCE_ID_WX_THUNDER_16_BLK,
};
static const uint32_t k_wx_16_wht[WX_KIND_COUNT] = {
    RESOURCE_ID_WX_CLEAR_16_WHT,  RESOURCE_ID_WX_PARTLY_16_WHT, RESOURCE_ID_WX_CLOUD_16_WHT,
    RESOURCE_ID_WX_FOG_16_WHT,    RESOURCE_ID_WX_DRIZZLE_16_WHT, RESOURCE_ID_WX_RAIN_16_WHT,
    RESOURCE_ID_WX_SNOW_16_WHT,   RESOURCE_ID_WX_THUNDER_16_WHT,
};
static const uint32_t k_wx_22_blk[WX_KIND_COUNT] = {
    RESOURCE_ID_WX_CLEAR_22_BLK,  RESOURCE_ID_WX_PARTLY_22_BLK, RESOURCE_ID_WX_CLOUD_22_BLK,
    RESOURCE_ID_WX_FOG_22_BLK,    RESOURCE_ID_WX_DRIZZLE_22_BLK, RESOURCE_ID_WX_RAIN_22_BLK,
    RESOURCE_ID_WX_SNOW_22_BLK,   RESOURCE_ID_WX_THUNDER_22_BLK,
};
static const uint32_t k_wx_22_wht[WX_KIND_COUNT] = {
    RESOURCE_ID_WX_CLEAR_22_WHT,  RESOURCE_ID_WX_PARTLY_22_WHT, RESOURCE_ID_WX_CLOUD_22_WHT,
    RESOURCE_ID_WX_FOG_22_WHT,    RESOURCE_ID_WX_DRIZZLE_22_WHT, RESOURCE_ID_WX_RAIN_22_WHT,
    RESOURCE_ID_WX_SNOW_22_WHT,   RESOURCE_ID_WX_THUNDER_22_WHT,
};

// Draws a square weather icon with its top-left corner at (x, y). Sizes below 19 px use
// the 16 px bitmaps, larger sizes the 22 px bitmaps, so nothing is resampled on the watch.
static void draw_weather_symbol(GContext *ctx, int x, int y, int size, int kind, GColor ink) {
  if (kind < 0 || kind >= WX_KIND_COUNT) return;
  bool white = gcolor_equal(ink, GColorWhite);
  bool large = size >= 19;
  const uint32_t *table = large ? (white ? k_wx_22_wht : k_wx_22_blk)
                                : (white ? k_wx_16_wht : k_wx_16_blk);
  GBitmap *bmp = gbitmap_create_with_resource(table[kind]);
  if (!bmp) return;
  graphics_context_set_compositing_mode(ctx, GCompOpSet);
  graphics_draw_bitmap_in_rect(ctx, bmp, GRect(x, y, size, size));
  graphics_context_set_compositing_mode(ctx, GCompOpAssign);
  gbitmap_destroy(bmp);
}

static bool box_clear_of_x_and_rim(int sx, int sy, int w, int h, int cx, int cy, int R,
                                   int sw, int sh) {
  int arm_half = R * 195 / 1000 + 2;
  int hw = w / 2, hh = h / 2;
  int xs[4] = {-hw, hw, -hw, hw};
  int ys[4] = {-hh, -hh, hh, hh};
  for (int i = 0; i < 4; i++) {
    int px_ = sx + xs[i], py_ = sy + ys[i];
    int dx = px_ - cx, dy = py_ - cy;
    if (sw > 0) {
      if (px_ < 2 || px_ > sw - 2 || py_ < 2 || py_ > sh - 2) return false;
    } else {
      int lim = R - 2;
      if ((int64_t)dx * dx + (int64_t)dy * dy > (int64_t)lim * lim) return false;
    }
    if (dy >= -R * 75 / 100 && dy <= R * 75 / 100) {
      int ax = dx * 8434 / 10000, ay = dy * 5373 / 10000;
      int p1 = ax - ay;
      if (p1 < 0) p1 = -p1;
      int p2 = ax + ay;
      if (p2 < 0) p2 = -p2;
      if (p1 < arm_half || p2 < arm_half) return false;
    }
  }
  return true;
}

// ---------------------------------------------------------------- round layout

#if defined(PBL_ROUND)

static void draw_x_round(GContext *ctx, int cx, int cy, int R) {
  // Measured from the real X-Rated dial: bars at +-34 degrees from vertical,
  // reached to the rim, clipped flat at +-0.75 R.
  int top_c = (R * 478 + 500) / 1000;  // centre x of a bar end relative to cx (0.75R * tan 32.5)
  int hx = (R * 230 + 500) / 1000;     // horizontal half-width of a bar
  int band = (R * 750 + 500) / 1000;   // flat cut distance from centre
  int y_top = cy - band, y_bot = cy + band;
  graphics_context_set_fill_color(ctx, to_gcolor(g_settings.x_color));
  GPoint bar_a[4] = {
      GPoint(cx - top_c - hx, y_top),
      GPoint(cx - top_c + hx, y_top),
      GPoint(cx + top_c + hx, y_bot),
      GPoint(cx + top_c - hx, y_bot),
  };
  GPoint bar_b[4] = {
      GPoint(cx + top_c - hx, y_top),
      GPoint(cx + top_c + hx, y_top),
      GPoint(cx - top_c + hx, y_bot),
      GPoint(cx - top_c - hx, y_bot),
  };
  fill_poly4(ctx, bar_a);
  fill_poly4(ctx, bar_b);
}

static void draw_wordmark_round(GContext *ctx, int cx, int cy, int R, bool large, GColor ink) {
  uint8_t mode = g_settings.logo_mode;
  if (mode == XS_LOGO_OFF) return;
  GFont f_sw = fonts_get_system_font(large ? FONT_KEY_GOTHIC_14_BOLD : FONT_KEY_GOTHIC_09);
  int y_sw = cy + (R * 775 + 500) / 1000;
  int y_ch = cy + (R * 862 + 500) / 1000;
  if (mode == XS_LOGO_PEBBLE) {
    draw_text_centre(ctx, "pebble", f_sw, ink, cx, y_sw, 2 * R);
    GFont f_sub = fonts_get_system_font(FONT_KEY_GOTHIC_09);
    GSize sub = measure_text("OS", f_sub);
    graphics_context_set_text_color(ctx, ink);
    draw_text_call(ctx, "OS", f_sub, GRect(cx - sub.w / 2, y_ch - sub.h / 2, sub.w + 4, sub.h + 6),
                   GTextAlignmentCenter, NULL);
    return;
  }
  // Kept at the real dial's proportions: the wordmark spans about a third of the radius.
  draw_text_centre(ctx, "swatch", f_sw, ink, cx, y_sw, 2 * R);
  graphics_context_set_fill_color(ctx, ink);
  int x0 = cx - 9, y0 = y_ch - 2;
  for (int r = 0; r < 5; r++) {
    const char *row = k_swiss[r];
    int c = 0;
    while (c < 19) {
      if (row[c] == '1') {
        int start = c;
        while (c < 19 && row[c] == '1') c++;
        graphics_fill_rect(ctx, GRect(x0 + start, y0 + r, c - start, 1), 0, GCornerNone);
      } else {
        c++;
      }
    }
  }
}

static void draw_date_round(GContext *ctx, const struct tm *now, int cx, int cy, int R, bool large) {
  char buf[24];
  if (!format_date(buf, sizeof(buf), now, g_settings.date_mode)) return;
  (void)large;
  GFont font = fonts_get_system_font(FONT_KEY_GOTHIC_14_BOLD);
  GSize ts = measure_text(buf, font);
  int win_h = (R * 140 + 500) / 1000;
  if (win_h < 13) win_h = 13;
  int pad_x = win_h / 3;
  int win_w = ts.w + 2 * pad_x;
  int anchor = cx + (R * 620 + 500) / 1000;
  int x0 = anchor - win_w / 2;
  int min_x0 = cx + (R * 22) / 100;
  if (x0 < min_x0) x0 = min_x0;
  int x1 = x0 + win_w;
  int max_x1 = cx + R - 3;
  if (x1 > max_x1) {
    x1 = max_x1;
    x0 = x1 - win_w;
  }
  GRect box = GRect(x0, cy - win_h / 2, win_w, win_h);
  int radius = win_h / 5;
  if (radius < 2) radius = 2;
  graphics_context_set_fill_color(ctx, GColorWhite);
  graphics_fill_rect(ctx, box, radius, GCornersAll);
  graphics_context_set_stroke_color(ctx, GColorDarkGray);
  graphics_context_set_stroke_width(ctx, 1);
  graphics_draw_round_rect(ctx, box, radius);
  // GOTHIC_14_BOLD digits are 9 px tall and sit about 5 px below the top of a text box;
  // place the box so the digits are centred in the window.
  int ty = box.origin.y + (box.size.h - 9) / 2 - 5;
  graphics_context_set_text_color(ctx, GColorBlack);
  draw_text_call(ctx, buf, font, GRect(box.origin.x, ty, box.size.w, ts.h + 6),
                 GTextAlignmentCenter, NULL);
}


// White-space slots on the round dial: the X leaves four open wedges, and the bottom
// (wordmark) and right (date window) wedges are partly taken. Indicators are only ever
// placed in these free areas so they never sit on top of the X.
typedef struct {
  int16_t angle10;  // compass degrees from 12 o'clock, clockwise, in tenths
  uint16_t r1000;   // thousandths of the dial radius
} IndSlot;

static const IndSlot k_slots[10] = {
    {-102, 840},  // 0: top wedge, left of 12
    {102, 840},   // 1: top wedge, right of 12
    {2910, 760},  // 2: left wedge, upper
    {2700, 760},  // 3: left wedge, centre (9 o'clock, halfway down like the date)
    {2490, 760},  // 4: left wedge, lower
    {660, 760},   // 5: right wedge, above the date window
    {1130, 760},  // 6: right wedge, below the date window
    {0, 820},     // 7: top centre (no inscription)
    {0, 760},     // 8: top centre, below the inscription
    {1800, 600},  // 9: bottom centre, above the wordmark
};

// Preferred slots per position setting (index = XS_CORNER_*).
static const int8_t k_corner_slots[10][4] = {
    {-1, -1, -1, -1},
    {0, 2, 3, 4},  // top left
    {1, 5, 6, 3},  // top right
    {4, 3, 2, 5},  // bottom left
    {6, 5, 4, 1},  // bottom right
    {3, 2, 4, 5},  // left side (9 o'clock)
    {2, 3, 4, 0},  // left of date fallback
    {5, 6, 3, 1},  // right of date fallback
    {5, 3, 2, 1},  // above date fallback
    {6, 4, 2, 3},  // below date fallback
};
static const int8_t k_any_slot[10] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9};

static void slot_centre(const IndSlot *slot, int cx, int cy, int R, int *x, int *y) {
  int32_t a = (int32_t)slot->angle10 * TRIG_MAX_ANGLE / 3600;
  int r0 = (int)((int64_t)R * slot->r1000 / 1000);
  *x = cx + (int)((int64_t)sin_lookup(a) * r0 / TRIG_MAX_ANGLE);
  *y = cy - (int)((int64_t)cos_lookup(a) * r0 / TRIG_MAX_ANGLE);
}

static void draw_indicators_round(GContext *ctx, int cx, int cy, int R, bool large,
                                  const struct tm *now, bool bt_connected, int battery_percent) {
  GFont wfont = fonts_get_system_font(FONT_KEY_GOTHIC_14_BOLD);
  GFont pfont = fonts_get_system_font(large ? FONT_KEY_GOTHIC_14_BOLD : FONT_KEY_GOTHIC_09);
  char temp[16];
  format_temp(temp, sizeof(temp));
  GSize ts = measure_text(temp, wfont);
  int bp = battery_percent < 0 ? 0 : (battery_percent > 100 ? 100 : battery_percent);
  char pctbuf[8];
  snprintf(pctbuf, sizeof(pctbuf), "%d%%", bp);
  GSize ps = measure_text(pctbuf, pfont);
  int pct_h = large ? 9 : 6;
  int pct_off = large ? 5 : 4;
  uint8_t pct_pos = g_settings.batt_pct;
  int pct_gap = large ? 2 : 1;

  int r_b = (R * 115 + 500) / 1000;
  if (r_b < 8) r_b = 8;
  int gap = large ? 4 : 3;
  bool wx_icon = g_settings.weather_icon && g_weather_valid && weather_kind(g_weather_code) != WX_NONE;
  int wx_icon_size = wx_icon ? (r_b >= 13 ? 22 : 16) : 0;
  int wx_gap = wx_icon ? (large ? 4 : 2) : 0;
  int batt_w = (int)((int64_t)R * 20 / 100);
  int batt_h = (int)((int64_t)R * 95 / 1000);
  if (batt_w < 10) batt_w = 10;
  if (batt_h < 5) batt_h = 5;

  int box_w[3] = {2 * r_b, 2 * r_b, wx_icon_size + wx_gap + ts.w};
  int box_h[3] = {2 * r_b, 2 * r_b, 2 * r_b};
  if (pct_pos != XS_PCT_OFF) {
    if (pct_pos == XS_PCT_LEFT || pct_pos == XS_PCT_RIGHT) {
      box_w[1] = batt_w + pct_gap + ps.w;
      box_h[1] = batt_h > pct_h ? batt_h : pct_h;
    } else {
      box_w[1] = batt_w > ps.w ? batt_w : ps.w;
      box_h[1] = batt_h + pct_gap + pct_h;
    }
  }
  uint8_t corners[3] = {g_settings.bt_corner, g_settings.batt_corner, g_settings.weather_corner};
  GColor bg = bg_color();
  GColor ink = ink_color();

  GRect date_r = GRect(0, 0, 0, 0);
  bool has_date = (g_settings.date_mode != XS_DATE_OFF);
  if (has_date) {
    char dbuf[24];
    if (format_date(dbuf, sizeof(dbuf), now, g_settings.date_mode)) {
      GFont dfont = fonts_get_system_font(FONT_KEY_GOTHIC_14_BOLD);
      GSize dts = measure_text(dbuf, dfont);
      int wh = (R * 140 + 500) / 1000;
      if (wh < 13) wh = 13;
      int ww = dts.w + 2 * (wh / 3);
      int anchor = cx + (R * 620 + 500) / 1000;
      int x0 = anchor - ww / 2;
      int minx = cx + (R * 22) / 100;
      if (x0 < minx) x0 = minx;
      int x1 = x0 + ww, maxx = cx + R - 3;
      if (x1 > maxx) {
        x1 = maxx;
        x0 = x1 - ww;
      }
      date_r = GRect(x0, cy - wh / 2, ww, wh);
    } else {
      has_date = false;
    }
  }
  int ids[3];
  int count = 0;
  int top_count = 0, bottom_count = 0;
  for (int i = 0; i < 3; i++) {
    if (corners[i] != XS_CORNER_OFF) {
      ids[count++] = i;
      if (corners[i] == XS_CORNER_TL || corners[i] == XS_CORNER_TR) top_count++;
      if (corners[i] == XS_CORNER_BL || corners[i] == XS_CORNER_BR) bottom_count++;
    }
  }
  if (count == 0) return;

  bool used[10] = {false};
  int px_[3] = {0}, py_[3] = {0};
  for (int n = 0; n < count; n++) {
    int id = ids[n];
    int chosen = -1;
    int sx = cx, sy = cy;
    uint8_t corner = corners[id];
    // Date-relative positions: beside / above / below the date, or the 3 o'clock spot when off.
    if (corner >= XS_CORNER_DATE_LEFT) {
      int hw = box_w[id] / 2, hh = box_h[id] / 2, tx, ty;
      if (!has_date) {
        tx = cx + (R * 620 + 500) / 1000;
        ty = cy;
      } else if (corner == XS_CORNER_DATE_LEFT) {
        tx = date_r.origin.x - 3 - hw;
        ty = cy;
      } else if (corner == XS_CORNER_DATE_RIGHT) {
        tx = date_r.origin.x + date_r.size.w + 3 + hw;
        ty = cy;
      } else if (corner == XS_CORNER_DATE_ABOVE) {
        tx = date_r.origin.x + date_r.size.w / 2;
        ty = date_r.origin.y - 3 - hh;
      } else {
        tx = date_r.origin.x + date_r.size.w / 2;
        ty = date_r.origin.y + date_r.size.h + 3 + hh;
      }
      bool ok = box_clear_of_x_and_rim(tx, ty, box_w[id], box_h[id], cx, cy, R, 0, 0);
      for (int q = 0; ok && q < n; q++) {
        int wq = box_w[id] > box_h[id] ? box_w[id] : box_h[id];
        int wm = box_w[ids[q]] > box_h[ids[q]] ? box_w[ids[q]] : box_h[ids[q]];
        int need = (wq + wm) / 2 + gap;
        int dx = tx - px_[q], dy = ty - py_[q];
        if (dx * dx + dy * dy < need * need) ok = false;
      }
      if (ok) {
        chosen = 100;
        sx = tx;
        sy = ty;
      }
    }
    int pref[6], plen = 0;
    bool corner_top = (corner == XS_CORNER_TL || corner == XS_CORNER_TR);
    bool corner_bottom = (corner == XS_CORNER_BL || corner == XS_CORNER_BR);
    // A lone widget in the top or bottom row sits centred instead of off to one side.
    if (corner_top && top_count == 1) pref[plen++] = (g_settings.top_text != XS_TOP_OFF) ? 8 : 7;
    if (corner_bottom && bottom_count == 1) pref[plen++] = 9;
    for (int k = 0; k < 4; k++) {
      int s = k_corner_slots[corner][k];
      if (s >= 0) pref[plen++] = s;
    }
    int m = box_w[id] > box_h[id] ? box_w[id] : box_h[id];
    bool circle_sized = m <= 2 * r_b + 1;
    for (int pass = 0; pass < 2 && chosen < 0; pass++) {
      int len = (pass == 0) ? plen : 10;
      for (int k = 0; k < len; k++) {
        int s = (pass == 0) ? pref[k] : k_any_slot[k];
        if (s < 0 || used[s]) continue;
        if (s == 0 || s == 1) {  // top wedge: left free for the inscription when shown
          if (g_settings.top_text != XS_TOP_OFF || id == 2 || !circle_sized) continue;
        }
        if (s == 2 && box_w[id] > R * 50 / 100) continue;
        if (s == 4 && box_w[id] > R * 48 / 100) continue;
        if ((s == 5 || s == 6) && box_w[id] > R * 52 / 100) continue;
        if ((s == 7 || s == 8) && (box_w[id] > R * 52 / 100 || box_h[id] > R * 30 / 100)) continue;
        if (s == 9 && (box_w[id] > R * 28 / 100 || box_h[id] > R * 28 / 100)) continue;
        int x, y;
        slot_centre(&k_slots[s], cx, cy, R, &x, &y);
        bool clear = true;
        for (int q = 0; q < n; q++) {
          int wq = box_w[id] > box_h[id] ? box_w[id] : box_h[id];
          int wm = box_w[ids[q]] > box_h[ids[q]] ? box_w[ids[q]] : box_h[ids[q]];
          int need = (wq + wm) / 2 + gap;
          int dx = x - px_[q], dy = y - py_[q];
          if (dx * dx + dy * dy < need * need) {
            clear = false;
            break;
          }
        }
        if (clear) {
          chosen = s;
          sx = x;
          sy = y;
          break;
        }
      }
    }
    if (chosen < 0) {
      chosen = k_any_slot[n % 10];
      slot_centre(&k_slots[chosen], cx, cy, R, &sx, &sy);
    }
    // Keep a wide box (battery percentage, weather with unit) inside the rim.
    {
      int halfw = box_w[id] / 2;
      int lo = cx - (R - 3) + halfw;
      int hi = cx + (R - 3) - halfw;
      if (lo <= hi) {
        if (sx < lo) sx = lo;
        else if (sx > hi) sx = hi;
      }
    }
    if (chosen >= 0 && chosen < 10) used[chosen] = true;
    px_[n] = sx;
    py_[n] = sy;
  }

  for (int n = 0; n < count; n++) {
    int id = ids[n];
    int bx = px_[n], by = py_[n];
    if (id == 0) {
      graphics_context_set_fill_color(ctx, bg);
      graphics_fill_circle(ctx, GPoint(bx, by), r_b);
      int bh = (int)((int64_t)R * 17 / 100);
      draw_bt_icon(ctx, bx, by, bh, bt_connected, ink);
    } else if (id == 1) {
      if (pct_pos == XS_PCT_OFF) {
        graphics_context_set_fill_color(ctx, bg);
        graphics_fill_circle(ctx, GPoint(bx, by), r_b);
        draw_battery_icon(ctx, bx - batt_w / 2, by - batt_h / 2, batt_w, batt_h, bp, ink);
      } else if (pct_pos == XS_PCT_RIGHT || pct_pos == XS_PCT_LEFT) {
        int iw = box_w[1];
        int ix = (pct_pos == XS_PCT_RIGHT) ? bx - iw / 2 : bx + iw / 2 - batt_w;
        int iy = by - batt_h / 2;
        draw_battery_icon(ctx, ix, iy, batt_w, batt_h, bp, ink);
        int tw = ps.w + 2;
        int tx = (pct_pos == XS_PCT_RIGHT) ? ix + batt_w + pct_gap : ix - pct_gap - tw;
        draw_ink_text_centred_y(ctx, pctbuf, pfont, ink, tx, by, tw,
                                pct_pos == XS_PCT_RIGHT ? GTextAlignmentLeft : GTextAlignmentRight,
                                pct_h, pct_off);
      } else {
        int top = by - box_h[1] / 2;
        if (pct_pos == XS_PCT_ABOVE) {
          draw_ink_text_centred_y(ctx, pctbuf, pfont, ink, bx - box_w[1] / 2, top + pct_h / 2,
                                  box_w[1], GTextAlignmentCenter, pct_h, pct_off);
          draw_battery_icon(ctx, bx - batt_w / 2, top + pct_h + pct_gap, batt_w, batt_h, bp, ink);
        } else {
          draw_battery_icon(ctx, bx - batt_w / 2, top, batt_w, batt_h, bp, ink);
          draw_ink_text_centred_y(ctx, pctbuf, pfont, ink, bx - box_w[1] / 2,
                                  top + batt_h + pct_gap + pct_h / 2, box_w[1],
                                  GTextAlignmentCenter, pct_h, pct_off);
        }
      }
    } else {
      int w = box_w[2];
      if (wx_icon) {
        int ix = bx - w / 2;
        draw_weather_symbol(ctx, ix, by - wx_icon_size / 2, wx_icon_size,
                            weather_kind(g_weather_code), ink);
        graphics_context_set_text_color(ctx, ink);
        draw_text_call(ctx, temp, wfont,
                       GRect(ix + wx_icon_size + wx_gap, by - ts.h / 2, ts.w + 4, ts.h + 6),
                       GTextAlignmentLeft, NULL);
      } else {
        graphics_context_set_text_color(ctx, ink);
        draw_text_call(ctx, temp, wfont, GRect(bx - w / 2, by - ts.h / 2, w, ts.h + 6),
                       GTextAlignmentCenter, NULL);
      }
    }
  }
}

static void draw_round(GContext *ctx, GRect bounds, const struct tm *now, bool bt_connected,
                       int battery_percent, bool seconds_visible) {
  int w = bounds.size.w, h = bounds.size.h;
  int R = (w < h ? w : h) / 2;
  int cx = bounds.origin.x + w / 2;
  int cy = bounds.origin.y + h / 2;
  bool large = R >= 110;
  GColor bg = bg_color();
  GColor ink = ink_color();

  graphics_context_set_fill_color(ctx, bg);
  graphics_fill_rect(ctx, bounds, 0, GCornerNone);

  draw_x_round(ctx, cx, cy, R);
  if (g_settings.top_text != XS_TOP_OFF) draw_top_text_round(ctx, cx, cy, R, ink);
  draw_wordmark_round(ctx, cx, cy, R, large, ink);
  draw_date_round(ctx, now, cx, cy, R, large);
  draw_indicators_round(ctx, cx, cy, R, large, now, bt_connected, battery_percent);

  int hour_len = (int)((int64_t)R * 68 / 100);
  int min_len = (int)((int64_t)R * 84 / 100);
  int hour_hw = (int)((int64_t)R * 36 / 1000);
  int min_hw = (int)((int64_t)R * 30 / 1000);
  if (hour_hw < 2) hour_hw = 2;
  if (min_hw < 2) min_hw = 2;
  int back = (int)((int64_t)R * 80 / 1000);
  draw_baton_hand(ctx, cx, cy, hour_angle(now), hour_len, back, hour_hw, hand_fill_color(),
                  hand_outline_color());
  draw_baton_hand(ctx, cx, cy, minute_angle(now), min_len, back, min_hw, hand_fill_color(),
                  hand_outline_color());
  if (seconds_visible) {
    draw_seconds_hand(ctx, cx, cy, R, second_angle(now));
  }
  draw_hub(ctx, cx, cy, R);
}

#endif  // PBL_ROUND

// ---------------------------------------------------------------- rect layout

#if !defined(PBL_ROUND)

static int px(int v, int origin, int s1000) {
  return origin + (v * s1000 + (v >= 0 ? 500 : -500)) / 1000;
}

static void draw_wordmark_rect(GContext *ctx, int ox, int oy, int s1000, GColor ink) {
  uint8_t mode = g_settings.logo_mode;
  if (mode == XS_LOGO_OFF) return;
  if (mode == XS_LOGO_PEBBLE) {
    bool large = s1000 >= 1200;
    int cx = ox + (72 * s1000 + 500) / 1000;
    int y_main = oy + (153 * s1000 + 500) / 1000;
    int y_sub = oy + (164 * s1000 + 500) / 1000;
    GFont f_main = fonts_get_system_font(large ? FONT_KEY_GOTHIC_18_BOLD : FONT_KEY_GOTHIC_14_BOLD);
    GFont f_sub = fonts_get_system_font(large ? FONT_KEY_GOTHIC_14_BOLD : FONT_KEY_GOTHIC_09);
    draw_ink_text_centred_y(ctx, "pebble", f_main, ink, cx - 80, y_main, 160, GTextAlignmentCenter,
                            large ? 12 : 9, large ? 6 : 5);
    draw_ink_text_centred_y(ctx, "OS", f_sub, ink, cx - 60, y_sub, 120, GTextAlignmentCenter,
                            large ? 9 : 6, large ? 5 : 4);
    return;
  }
  graphics_context_set_fill_color(ctx, ink);
  for (int r = 0; r < 14; r++) {
    int y0 = px(148 + r, oy, s1000);
    int y1 = px(149 + r, oy, s1000);
    int c = 0;
    while (55 > c) {
      if ((k_wordmark[r] >> (54 - c)) & 1) {
        int start = c;
        while (c < 55 && ((k_wordmark[r] >> (54 - c)) & 1)) c++;
        int x0 = px(44 + start, ox, s1000);
        int x1 = px(44 + c, ox, s1000);
        graphics_fill_rect(ctx, GRect(x0, y0, x1 - x0, y1 - y0), 0, GCornerNone);
      } else {
        c++;
      }
    }
  }
  // "SWISS" under the wordmark, as on the real dial.
  for (int r = 0; r < 5; r++) {
    const char *row = k_swiss[r];
    int y0 = px(163 + r, oy, s1000);
    int y1 = px(164 + r, oy, s1000);
    int c = 0;
    while (c < 19) {
      if (row[c] == '1') {
        int start = c;
        while (c < 19 && row[c] == '1') c++;
        int x0 = px(63 + start, ox, s1000);
        int x1 = px(63 + c, ox, s1000);
        graphics_fill_rect(ctx, GRect(x0, y0, x1 - x0, y1 - y0), 0, GCornerNone);
      } else {
        c++;
      }
    }
  }
}

static void draw_date_rect(GContext *ctx, const struct tm *now, int ox, int oy, int s1000) {
  uint8_t mode = g_settings.date_mode;
  if (mode == XS_DATE_OFF) return;
  bool large = s1000 >= 1200;
  GColor ink = ink_color();
  int x_right = px(140, ox, s1000);
  int cy = px(84, oy, s1000);
  int box_w = (118 * s1000 + 500) / 1000;
  GFont f_big = fonts_get_system_font(large ? FONT_KEY_GOTHIC_24_BOLD : FONT_KEY_GOTHIC_18_BOLD);
  GFont f_small = fonts_get_system_font(large ? FONT_KEY_GOTHIC_18_BOLD : FONT_KEY_GOTHIC_14_BOLD);
  char buf[24];

  if (mode == XS_DATE_DAY) {
    format_date(buf, sizeof(buf), now, mode);
    GSize ts = measure_text(buf, f_big);
    graphics_context_set_text_color(ctx, ink);
    draw_text_call(ctx, buf, f_big,
                       GRect(x_right - box_w, cy - ts.h / 2, box_w, ts.h + 6),
                       GTextAlignmentRight, NULL);
    return;
  }

  char l1[24], l2[16];
  if (mode == XS_DATE_WEEKDAY) {
    snprintf(l1, sizeof(l1), "%s", weekday_name(now->tm_wday));
    snprintf(l2, sizeof(l2), "%d", now->tm_mday);
  } else if (mode == XS_DATE_MDY) {
    snprintf(l1, sizeof(l1), "%d/%d", now->tm_mon + 1, now->tm_mday);
    snprintf(l2, sizeof(l2), "%02d", ((now->tm_year + 1900) % 100 + 100) % 100);
  } else {
    snprintf(l1, sizeof(l1), "%d/%d", now->tm_mday, now->tm_mon + 1);
    snprintf(l2, sizeof(l2), "%02d", ((now->tm_year + 1900) % 100 + 100) % 100);
  }
  GSize s1 = measure_text(l1, f_small);
  GSize s2 = measure_text(l2, f_big);
  int overlap = 2;
  int total = s1.h + s2.h - overlap;
  int y0 = cy - total / 2;

  // Clear a patch of the dial behind the two-line date so the X arm never hides it.
  int widest = s1.w > s2.w ? s1.w : s2.w;
  int pad = 5 * s1000 / 1000 + 2;
  int patch_w = widest + 2 * pad;
  int patch_x = x_right - patch_w;
  int patch_y = y0 - 2;
  int patch_h = total + 4;
  if (patch_x < 0) patch_x = 0;
  graphics_context_set_fill_color(ctx, bg_color());
  graphics_fill_rect(ctx, GRect(patch_x, patch_y, patch_w + 2, patch_h), 4 * s1000 / 1000 + 2,
                     GCornersAll);

  graphics_context_set_text_color(ctx, ink);
  draw_text_call(ctx, l1, f_small, GRect(x_right - box_w, y0, box_w, s1.h + 6),
                     GTextAlignmentRight, NULL);
  draw_text_call(ctx, l2, f_big, GRect(x_right - box_w, y0 + s1.h - overlap, box_w, s2.h + 6),
                     GTextAlignmentRight, NULL);
}

static void draw_indicators_rect(GContext *ctx, int w, int h, int ox, int oy, int s1000,
                                 const struct tm *now, bool bt_connected, int battery_percent) {
  bool large = s1000 >= 1200;
  GColor ink = ink_color();
  GFont wfont = fonts_get_system_font(large ? FONT_KEY_GOTHIC_18_BOLD : FONT_KEY_GOTHIC_14_BOLD);
  GFont pfont = fonts_get_system_font(large ? FONT_KEY_GOTHIC_14_BOLD : FONT_KEY_GOTHIC_09);
  char temp[16];
  format_temp(temp, sizeof(temp));
  GSize ts = measure_text(temp, wfont);
  int bp = battery_percent < 0 ? 0 : (battery_percent > 100 ? 100 : battery_percent);
  char pctbuf[8];
  snprintf(pctbuf, sizeof(pctbuf), "%d%%", bp);
  GSize ps = measure_text(pctbuf, pfont);
  int pct_h = large ? 9 : 6;
  int pct_off = large ? 5 : 4;
  uint8_t pct_pos = g_settings.batt_pct;
  int pct_gap = (2 * s1000 + 500) / 1000;
  int gap = (5 * s1000 + 500) / 1000;
  int batt_w = (26 * s1000 + 500) / 1000;
  int batt_h = (11 * s1000 + 500) / 1000;
  int bt_w = (8 * s1000 + 500) / 1000;
  int bt_h = (12 * s1000 + 500) / 1000;
  bool wx_icon = g_settings.weather_icon && g_weather_valid && weather_kind(g_weather_code) != WX_NONE;
  int icon_size = large ? 22 : 16;
  int icon_gap = (4 * s1000 + 500) / 1000;
  int wx_w = ts.w + (wx_icon ? icon_size + icon_gap : 0);
  GFont cwfont = fonts_get_system_font(large ? FONT_KEY_GOTHIC_14_BOLD : FONT_KEY_GOTHIC_09);
  GSize cts = measure_text(temp, cwfont);
  int batt_box_w = batt_w;
  if (pct_pos == XS_PCT_LEFT || pct_pos == XS_PCT_RIGHT) {
    batt_box_w = batt_w + pct_gap + ps.w;
  } else if (pct_pos == XS_PCT_ABOVE || pct_pos == XS_PCT_BELOW) {
    batt_box_w = batt_w > ps.w ? batt_w : ps.w;
  }
  int left = ox + (3 * s1000 + 500) / 1000;
  int right = ox + (141 * s1000 + 500) / 1000;
  int top_cy = oy + (9 * s1000 + 500) / 1000;
  int bot_cy = oy + (159 * s1000 + 500) / 1000;
  // The wordmark and SWISS mark own the middle of the bottom edge, so bottom-corner
  // indicators stay in the side zones and wrap onto two compact rows when needed.
  int keep_left = ox + (42 * s1000 + 500) / 1000;
  int keep_right = ox + (101 * s1000 + 500) / 1000;
  int bot_row0 = oy + (149 * s1000 + 500) / 1000;
  int bot_row1 = oy + (161 * s1000 + 500) / 1000;
  int top_row1 = oy + (21 * s1000 + 500) / 1000;
  int text_l = 0, text_r = 0;
  if (g_settings.top_text != XS_TOP_OFF) {
    GFont tfont = fonts_get_system_font(FONT_KEY_GOTHIC_09);
    GSize tsz = measure_text(top_text_string(), tfont);
    int tcx = ox + (72 * s1000 + 500) / 1000;
    text_l = tcx - tsz.w / 2 - 4;
    text_r = tcx + tsz.w / 2 + 4;
  }
  int compact_icon = large ? 16 : 12;
  int compact_batt_w = large ? 24 : 19;
  int compact_batt_h = large ? 11 : 8;
  int compact_bt_h = large ? 15 : 11;
  (void)w;
  (void)h;
  int compact_pct_w = (pct_pos != XS_PCT_OFF) ? (pct_gap + ps.w) : 0;
  int compact_wx_w = cts.w + (wx_icon ? compact_icon + 2 : 0);
  int compact_bt_w = (compact_bt_h * 62 + 50) / 100;
  uint8_t corners[3] = {g_settings.bt_corner, g_settings.batt_corner, g_settings.weather_corner};
  int top_count = 0, bottom_count = 0;
  for (int i = 0; i < 3; i++) {
    if (corners[i] == XS_CORNER_TL || corners[i] == XS_CORNER_TR) top_count++;
    if (corners[i] == XS_CORNER_BL || corners[i] == XS_CORNER_BR) bottom_count++;
  }

  for (int c = 1; c <= 4; c++) {
    int ids[3], widths[3], cwidths[3];
    int count = 0;
    if (corners[0] == c) {
      ids[count] = 0;
      widths[count] = bt_w;
      cwidths[count] = compact_bt_w;
      count++;
    }
    if (corners[1] == c) {
      ids[count] = 1;
      widths[count] = batt_box_w;
      cwidths[count] = compact_batt_w + compact_pct_w;
      count++;
    }
    if (corners[2] == c) {
      ids[count] = 2;
      widths[count] = wx_w;
      cwidths[count] = compact_wx_w;
      count++;
    }
    if (count == 0) continue;
    bool is_left = (c == XS_CORNER_TL || c == XS_CORNER_BL);
    bool is_top = (c == XS_CORNER_TL || c == XS_CORNER_TR);

    int total_full = 0, total_comp = 0;
    for (int i = 0; i < count; i++) {
      total_full += widths[i] + (i ? gap : 0);
      total_comp += cwidths[i] + (i ? gap : 0);
    }
    // A lone widget in the top or bottom row sits centred when nothing occupies the middle.
    bool centred = (is_top && top_count == 1 && g_settings.top_text == XS_TOP_OFF) ||
                   (!is_top && bottom_count == 1 && g_settings.logo_mode == XS_LOGO_OFF);
    bool has_boundary = !centred && (!is_top || g_settings.top_text != XS_TOP_OFF);
    int boundary = is_left ? keep_left : keep_right;
    if (is_top) boundary = is_left ? text_l : text_r;
    bool compact_group = false;
    bool two_rows = false;
    if (has_boundary) {
      int avail = is_left ? (boundary - left) : (right - boundary);
      if (avail < 0) avail = 0;
      if (total_full > avail) {
        compact_group = true;
        two_rows = total_comp > avail;
        for (int i = 0; i < count; i++) widths[i] = cwidths[i];
      }
    }
    int row = 0;
    int cursor = is_left ? left : right;
    if (centred) {
      int cx72 = ox + (72 * s1000 + 500) / 1000;
      int tw = compact_group ? total_comp : total_full;
      cursor = cx72 - (tw + 1) / 2;
    }
    int row0_cy = is_top ? top_cy : bot_row0;
    int row1_cy = is_top ? top_row1 : bot_row1;
    for (int i = 0; i < count; i++) {
      int item_w = widths[i];
      int cy;
      int x;
      if (is_left || centred) {
        if (two_rows && row == 0 && cursor > left && cursor + item_w > boundary) {
          row = 1;
          cursor = left;
        }
        x = cursor;
        cursor += item_w + gap;
      } else {
        if (two_rows && row == 0 && cursor < right && cursor - item_w < boundary) {
          row = 1;
          cursor = right;
        }
        x = cursor - item_w;
        cursor -= item_w + gap;
      }
      if (two_rows) {
        cy = row == 0 ? row0_cy : row1_cy;
      } else {
        cy = is_top ? top_cy : bot_cy;
      }
      if (ids[i] == 0) {
        int bh = compact_group ? compact_bt_h : bt_h;
        draw_bt_icon(ctx, x + item_w / 2, cy, bh, bt_connected, ink);
      } else if (ids[i] == 1) {
        if (compact_group) {
          int iw = compact_batt_w, ih = compact_batt_h;
          if (pct_pos == XS_PCT_OFF) {
            draw_battery_icon(ctx, x + (item_w - iw) / 2, cy - ih / 2, iw, ih, bp, ink);
          } else {
            int gw = iw + pct_gap + ps.w;
            int gx = x + (item_w - gw) / 2;
            if (gx < x) gx = x;
            if (gx + gw > x + item_w) gx = x + item_w - gw;
            draw_battery_icon(ctx, gx, cy - ih / 2, iw, ih, bp, ink);
            draw_ink_text_centred_y(ctx, pctbuf, pfont, ink, gx + iw + pct_gap, cy, ps.w + 2,
                                    GTextAlignmentLeft, pct_h, pct_off);
          }
        } else if (pct_pos == XS_PCT_OFF) {
          draw_battery_icon(ctx, x, cy - batt_h / 2, batt_w, batt_h, bp, ink);
        } else if (pct_pos == XS_PCT_RIGHT) {
          draw_battery_icon(ctx, x, cy - batt_h / 2, batt_w, batt_h, bp, ink);
          draw_ink_text_centred_y(ctx, pctbuf, pfont, ink, x + batt_w + pct_gap, cy, ps.w + 2,
                                  GTextAlignmentLeft, pct_h, pct_off);
        } else if (pct_pos == XS_PCT_LEFT) {
          draw_battery_icon(ctx, x + item_w - batt_w, cy - batt_h / 2, batt_w, batt_h, bp, ink);
          draw_ink_text_centred_y(ctx, pctbuf, pfont, ink, x, cy, item_w - batt_w - pct_gap,
                                  GTextAlignmentRight, pct_h, pct_off);
        } else {
          // Top row puts the percentage below the icon and the bottom row above it, so it
          // always faces the middle of the dial and never leaves the screen.
          bool above = !is_top;
          int ix = x + (item_w - batt_w) / 2;
          draw_battery_icon(ctx, ix, cy - batt_h / 2, batt_w, batt_h, bp, ink);
          int tcy = above ? cy - batt_h / 2 - pct_gap - pct_h / 2
                          : cy + batt_h / 2 + pct_gap + pct_h / 2;
          draw_ink_text_centred_y(ctx, pctbuf, pfont, ink, x, tcy, item_w, GTextAlignmentCenter,
                                  pct_h, pct_off);
        }
      } else if (wx_icon) {
        int ih = compact_group ? compact_icon : icon_size;
        int ig = compact_group ? 2 : icon_gap;
        GFont tf = compact_group ? cwfont : wfont;
        GSize tsz = compact_group ? cts : ts;
        draw_weather_symbol(ctx, x, cy - ih / 2, ih, weather_kind(g_weather_code), ink);
        draw_text_in(ctx, temp, tf, ink, GRect(x + ih + ig, cy - 24, tsz.w + 4, 48),
                     GTextAlignmentLeft);
      } else if (compact_group) {
        draw_text_in(ctx, temp, cwfont, ink, GRect(x, cy - 24, item_w + 2, 48),
                     GTextAlignmentCenter);
      } else {
        draw_text_in(ctx, temp, wfont, ink, GRect(x, cy - 24, item_w + 2, 48),
                     GTextAlignmentCenter);
      }
    }
  }

  // Left-side position: a column at the left edge, vertically centred on the dial.
  {
    int ids[3], count = 0;
    if (corners[0] == XS_CORNER_LEFT) ids[count++] = 0;
    if (corners[1] == XS_CORNER_LEFT) ids[count++] = 1;
    if (corners[2] == XS_CORNER_LEFT) ids[count++] = 2;
    if (count > 0) {
      bool multi = count > 1;
      bool vert = (pct_pos == XS_PCT_ABOVE || pct_pos == XS_PCT_BELOW);
      int step = (multi && vert) ? (22 * s1000 + 500) / 1000 : (16 * s1000 + 500) / 1000;
      int base = oy + (84 * s1000 + 500) / 1000;
      int ih = multi ? compact_icon : icon_size;
      int gapx = multi ? 2 : icon_gap;
      int ibw = multi ? compact_batt_w : batt_w;
      int ibh = multi ? compact_batt_h : batt_h;
      int ibth = multi ? compact_bt_h : bt_h;
      for (int i = 0; i < count; i++) {
        int cy = base + (2 * i - (count - 1)) * step / 2;
        int id = ids[i];
        if (id == 0) {
          draw_bt_icon(ctx, left + (multi ? ibth * 31 / 100 : bt_w / 2), cy, ibth, bt_connected, ink);
        } else if (id == 1) {
          if (pct_pos == XS_PCT_OFF) {
            draw_battery_icon(ctx, left, cy - ibh / 2, ibw, ibh, bp, ink);
          } else if (pct_pos == XS_PCT_RIGHT || pct_pos == XS_PCT_LEFT) {
            // Left of the icon would fall off the edge, so both horizontal choices sit to the right.
            draw_battery_icon(ctx, left, cy - ibh / 2, ibw, ibh, bp, ink);
            draw_ink_text_centred_y(ctx, pctbuf, pfont, ink, left + ibw + pct_gap, cy, ps.w + 2,
                                    GTextAlignmentLeft, pct_h, pct_off);
          } else {
            int tx = left + (ibw - ps.w) / 2;
            if (tx < left) tx = left;
            if (pct_pos == XS_PCT_ABOVE) {
              draw_ink_text_centred_y(ctx, pctbuf, pfont, ink, tx,
                                      cy - ibh / 2 - pct_gap - pct_h / 2, ps.w + 4,
                                      GTextAlignmentLeft, pct_h, pct_off);
              draw_battery_icon(ctx, left, cy - ibh / 2, ibw, ibh, bp, ink);
            } else {
              draw_battery_icon(ctx, left, cy - ibh / 2, ibw, ibh, bp, ink);
              draw_ink_text_centred_y(ctx, pctbuf, pfont, ink, tx,
                                      cy + ibh / 2 + pct_gap + pct_h / 2, ps.w + 4,
                                      GTextAlignmentLeft, pct_h, pct_off);
            }
          }
        } else if (wx_icon) {
          draw_weather_symbol(ctx, left, cy - ih / 2, ih, weather_kind(g_weather_code), ink);
          draw_text_in(ctx, temp, wfont, ink, GRect(left + ih + gapx, cy - 24, ts.w + 4, 48),
                       GTextAlignmentLeft);
        } else {
          draw_text_in(ctx, temp, wfont, ink, GRect(left, cy - 24, ts.w + 4, 48),
                       GTextAlignmentLeft);
        }
      }
    }
  }
  // Date-relative positions: beside / above / below the date, or the 3 o'clock spot when off.
  {
    int rpx = (84 * s1000 + 500) / 1000;
    int cy = oy + (84 * s1000 + 500) / 1000;
    int x_right = ox + (140 * s1000 + 500) / 1000;
    int d_x0 = 0, d_x1 = 0, d_y0 = 0, d_y1 = 0;
    bool has_date = (g_settings.date_mode != XS_DATE_OFF);
    if (has_date) {
      if (g_settings.date_mode == XS_DATE_DAY) {
        char db[24];
        format_date(db, sizeof(db), now, g_settings.date_mode);
        GFont fbig = fonts_get_system_font(large ? FONT_KEY_GOTHIC_24_BOLD : FONT_KEY_GOTHIC_18_BOLD);
        GSize ds = measure_text(db, fbig);
        int ink_h = large ? 16 : 12;
        d_x1 = x_right;
        d_x0 = x_right - ds.w;
        d_y0 = cy - ink_h / 2;
        d_y1 = cy + ink_h / 2;
      } else {
        GFont fbig = fonts_get_system_font(large ? FONT_KEY_GOTHIC_24_BOLD : FONT_KEY_GOTHIC_18_BOLD);
        GFont fsmall = fonts_get_system_font(large ? FONT_KEY_GOTHIC_18_BOLD : FONT_KEY_GOTHIC_14_BOLD);
        char l1[24], l2[24];
        if (g_settings.date_mode == XS_DATE_WEEKDAY) {
          snprintf(l1, sizeof(l1), "%s", weekday_name(now->tm_wday));
          snprintf(l2, sizeof(l2), "%d", now->tm_mday);
        } else if (g_settings.date_mode == XS_DATE_MDY) {
          snprintf(l1, sizeof(l1), "%d/%d", now->tm_mon + 1, now->tm_mday);
          snprintf(l2, sizeof(l2), "%02d", ((now->tm_year + 1900) % 100 + 100) % 100);
        } else {
          snprintf(l1, sizeof(l1), "%d/%d", now->tm_mday, now->tm_mon + 1);
          snprintf(l2, sizeof(l2), "%02d", ((now->tm_year + 1900) % 100 + 100) % 100);
        }
        GSize s1 = measure_text(l1, fsmall), s2 = measure_text(l2, fbig);
        int widest = s1.w > s2.w ? s1.w : s2.w;
        int pad = 5 * s1000 / 1000 + 2;
        int pw = widest + 2 * pad;
        int total = s1.h + s2.h - 2;
        d_x1 = x_right + 2;
        d_x0 = d_x1 - pw;
        d_y0 = cy - total / 2 - 2;
        d_y1 = cy + total / 2 + 2;
      }
    }
    for (int which = 0; which < 3; which++) {
      uint8_t pos = corners[which];
      if (pos < XS_CORNER_DATE_LEFT) continue;
      // attempt 0 = full layout, attempt 1 = compact fallback when the full box is too wide.
      for (int attempt = 0; attempt < 2; attempt++) {
        bool alt = (attempt == 1);
        int bw, bh;
        if (which == 0) {
          bw = bt_w;
          bh = bt_h;
        } else if (which == 1) {
          if (pct_pos == XS_PCT_OFF) {
            bw = batt_w;
            bh = batt_h;
          } else if ((pct_pos == XS_PCT_LEFT || pct_pos == XS_PCT_RIGHT) && !alt) {
            bw = batt_w + pct_gap + ps.w;
            bh = batt_h > pct_h ? batt_h : pct_h;
          } else if ((pct_pos == XS_PCT_ABOVE || pct_pos == XS_PCT_BELOW) && !alt) {
            bw = batt_w > ps.w ? batt_w : ps.w;
            bh = batt_h + pct_gap + pct_h;
          } else if (alt && (pct_pos == XS_PCT_LEFT || pct_pos == XS_PCT_RIGHT)) {
            bw = batt_w > ps.w ? batt_w : ps.w;
            bh = batt_h + pct_gap + pct_h;
          } else if (alt) {
            bw = batt_w + pct_gap + ps.w;
            bh = batt_h > pct_h ? batt_h : pct_h;
          } else {
            bw = batt_w;
            bh = batt_h;
          }
        } else {
          if (wx_icon && !alt) {
            bw = wx_w;
            bh = icon_size;
          } else {
            bw = ts.w;
            bh = icon_size;
          }
        }
        int cand_cx[3], cand_cy[3], nc = 0;
        int spot_x = x_right - bw / 2;
        int d_cx = has_date ? (d_x0 + d_x1) / 2 : spot_x;
        if (!has_date) {
          cand_cx[nc] = spot_x; cand_cy[nc] = cy; nc++;
        } else if (pos == XS_CORNER_DATE_LEFT) {
          cand_cx[nc] = d_x0 - 3 - bw / 2; cand_cy[nc] = cy; nc++;
          cand_cx[nc] = d_cx; cand_cy[nc] = d_y0 - 3 - bh / 2; nc++;
          cand_cx[nc] = d_cx; cand_cy[nc] = d_y1 + 3 + bh / 2; nc++;
        } else if (pos == XS_CORNER_DATE_RIGHT) {
          cand_cx[nc] = d_x1 + 3 + bw / 2; cand_cy[nc] = cy; nc++;
          cand_cx[nc] = d_cx; cand_cy[nc] = d_y0 - 3 - bh / 2; nc++;
          cand_cx[nc] = d_cx; cand_cy[nc] = d_y1 + 3 + bh / 2; nc++;
        } else if (pos == XS_CORNER_DATE_ABOVE) {
          cand_cx[nc] = d_cx; cand_cy[nc] = d_y0 - 3 - bh / 2; nc++;
          cand_cx[nc] = d_cx; cand_cy[nc] = d_y1 + 3 + bh / 2; nc++;
        } else {
          cand_cx[nc] = d_cx; cand_cy[nc] = d_y1 + 3 + bh / 2; nc++;
          cand_cx[nc] = d_cx; cand_cy[nc] = d_y0 - 3 - bh / 2; nc++;
        }
        int tx = 0, ty = 0;
        bool found = false;
        for (int k = 0; k < nc && !found; k++) {
          int cxk = cand_cx[k], cyk = cand_cy[k];
          int hw = bw / 2;
          if (cxk - hw < 2) cxk = 2 + hw;
          if (cxk + hw > w - 2) cxk = w - 2 - hw;
          if (box_clear_of_x_and_rim(cxk, cyk, bw, bh, w / 2, cy, rpx, w, h)) {
            tx = cxk;
            ty = cyk;
            found = true;
          }
        }
        if (!found) {
          if (which == 1 && pct_pos == XS_PCT_OFF) break;
          if (which == 2 && !wx_icon) break;
          continue;
        }
        if (which == 0) {
          draw_bt_icon(ctx, tx, ty, bt_h, bt_connected, ink);
        } else if (which == 1) {
          int bx = tx - bw / 2, top = ty - bh / 2;
          bool horiz = (pct_pos == XS_PCT_LEFT || pct_pos == XS_PCT_RIGHT) ? !alt
                                                                           : (alt && pct_pos != XS_PCT_OFF);
          if (pct_pos == XS_PCT_OFF) {
            draw_battery_icon(ctx, tx - batt_w / 2, ty - batt_h / 2, batt_w, batt_h, bp, ink);
          } else if (horiz) {
            bool right = (pct_pos == XS_PCT_RIGHT) ? !alt : alt;
            if (right) {
              draw_battery_icon(ctx, bx, ty - batt_h / 2, batt_w, batt_h, bp, ink);
              draw_ink_text_centred_y(ctx, pctbuf, pfont, ink, bx + batt_w + pct_gap, ty, ps.w + 2,
                                      GTextAlignmentLeft, pct_h, pct_off);
            } else {
              draw_ink_text_centred_y(ctx, pctbuf, pfont, ink, bx, ty, bw - batt_w - pct_gap,
                                      GTextAlignmentRight, pct_h, pct_off);
              draw_battery_icon(ctx, bx + bw - batt_w, ty - batt_h / 2, batt_w, batt_h, bp, ink);
            }
          } else {
            bool above = (pct_pos == XS_PCT_ABOVE) ? !alt : alt;
            if (above) {
              draw_ink_text_centred_y(ctx, pctbuf, pfont, ink, bx, top + pct_h / 2, bw,
                                      GTextAlignmentCenter, pct_h, pct_off);
              draw_battery_icon(ctx, tx - batt_w / 2, top + pct_h + pct_gap, batt_w, batt_h, bp, ink);
            } else {
              draw_battery_icon(ctx, tx - batt_w / 2, top, batt_w, batt_h, bp, ink);
              draw_ink_text_centred_y(ctx, pctbuf, pfont, ink, bx, top + batt_h + pct_gap + pct_h / 2,
                                      bw, GTextAlignmentCenter, pct_h, pct_off);
            }
          }
        } else {
          int ix = tx - bw / 2;
          if (wx_icon && !alt) {
            draw_weather_symbol(ctx, ix, ty - icon_size / 2, icon_size,
                                weather_kind(g_weather_code), ink);
            draw_text_in(ctx, temp, wfont, ink, GRect(ix + icon_size + icon_gap, ty - 24, ts.w + 4, 48),
                         GTextAlignmentLeft);
          } else {
            draw_text_in(ctx, temp, wfont, ink, GRect(ix, ty - 24, ts.w + 4, 48),
                         GTextAlignmentLeft);
          }
        }
        break;
      }
    }
  }
}

static void draw_rect(GContext *ctx, GRect bounds, const struct tm *now, bool bt_connected,
                      int battery_percent, bool seconds_visible) {
  int w = bounds.size.w, h = bounds.size.h;
  int s1000 = w * 1000 / 144;
  int sh = h * 1000 / 168;
  if (sh < s1000) s1000 = sh;
  int ox = bounds.origin.x + (w - (144 * s1000 + 500) / 1000) / 2;
  int oy = bounds.origin.y + (h - (168 * s1000 + 500) / 1000) / 2;
  GColor bg = bg_color();
  GColor ink = ink_color();

  graphics_context_set_fill_color(ctx, bg);
  graphics_fill_rect(ctx, bounds, 0, GCornerNone);

  // The X: two bars through the centre, clipped flat at the band top and bottom.
  graphics_context_set_fill_color(ctx, to_gcolor(g_settings.x_color));
  GPoint bar_a[4] = {
      GPoint(px(14, ox, s1000), px(26, oy, s1000)),
      GPoint(px(56, ox, s1000), px(26, oy, s1000)),
      GPoint(px(130, ox, s1000), px(142, oy, s1000)),
      GPoint(px(88, ox, s1000), px(142, oy, s1000)),
  };
  GPoint bar_b[4] = {
      GPoint(px(88, ox, s1000), px(26, oy, s1000)),
      GPoint(px(130, ox, s1000), px(26, oy, s1000)),
      GPoint(px(56, ox, s1000), px(142, oy, s1000)),
      GPoint(px(14, ox, s1000), px(142, oy, s1000)),
  };
  fill_poly4(ctx, bar_a);
  fill_poly4(ctx, bar_b);

  if (g_settings.top_text != XS_TOP_OFF) {
    draw_top_text_rect(ctx, bounds.origin.x + w / 2, oy + (11 * s1000 + 500) / 1000, ink);
  }
  draw_wordmark_rect(ctx, ox, oy, s1000, ink);
  draw_date_rect(ctx, now, ox, oy, s1000);
  draw_indicators_rect(ctx, w, h, ox, oy, s1000, now, bt_connected, battery_percent);

  int cx = bounds.origin.x + w / 2;
  int cy = oy + (84 * s1000 + 500) / 1000;
  int R = (84 * s1000 + 500) / 1000;
  int hour_len = (int)((int64_t)R * 60 / 100);
  int min_len = (int)((int64_t)R * 82 / 100);
  int hour_hw = (int)((int64_t)R * 36 / 1000);
  int min_hw = (int)((int64_t)R * 30 / 1000);
  if (hour_hw < 2) hour_hw = 2;
  if (min_hw < 2) min_hw = 2;
  int back = (int)((int64_t)R * 80 / 1000);
  draw_baton_hand(ctx, cx, cy, hour_angle(now), hour_len, back, hour_hw, hand_fill_color(),
                  hand_outline_color());
  draw_baton_hand(ctx, cx, cy, minute_angle(now), min_len, back, min_hw, hand_fill_color(),
                  hand_outline_color());
  if (seconds_visible) {
    draw_seconds_hand(ctx, cx, cy, R, second_angle(now));
  }
  draw_hub(ctx, cx, cy, R);
}

#endif  // !PBL_ROUND

// ---------------------------------------------------------------- entry point

void face_draw(GContext *ctx, GRect bounds, const struct tm *now, bool bt_connected,
               int battery_percent, bool seconds_visible) {
  graphics_context_set_antialiased(ctx, true);
  graphics_context_set_stroke_width(ctx, 1);
#if defined(PBL_ROUND)
  draw_round(ctx, bounds, now, bt_connected, battery_percent, seconds_visible);
#else
  draw_rect(ctx, bounds, now, bt_connected, battery_percent, seconds_visible);
#endif
}
