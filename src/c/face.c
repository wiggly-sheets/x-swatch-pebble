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
  return GColorLightGray;
#else
  return GColorWhite;
#endif
}

static GColor hand_outline_color(void) {
#if XS_IS_COLOR
  return GColorDarkGray;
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

static void draw_text_in(GContext *ctx, const char *text, GFont font, GColor color, GRect box,
                         GTextAlignment align) {
  GSize ts = measure_text(text, font);
  int ty = box.origin.y + (box.size.h - ts.h) / 2;
  graphics_context_set_text_color(ctx, color);
  draw_text_call(ctx, text, font, GRect(box.origin.x, ty, box.size.w, ts.h + 6), align, NULL);
}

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
  snprintf(buf, n, "%d\xC2\xB0", t);
}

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
  int nub_gap = (w >= 16) ? 2 : 1;
  int nub_w = (w >= 16) ? 3 : 2;
  int body_w = w - nub_w - nub_gap;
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
  // Terminal nub on the right.
  graphics_fill_rect(ctx, GRect(x + body_w + nub_gap, y + (h - nub_h) / 2, nub_w, nub_h),
                     nub_w / 2, GCornersAll);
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

enum { WX_NONE = -1, WX_CLEAR, WX_PARTLY, WX_CLOUD, WX_FOG, WX_DRIZZLE, WX_RAIN, WX_SNOW, WX_THUNDER };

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

static void wx_sun(GContext *ctx, int x, int y, int size, GColor ink) {
  int cx = x + size / 2, cy = y + size / 2;
  int r = size * 19 / 100;
  if (r < 1) r = 1;
  graphics_context_set_fill_color(ctx, ink);
  graphics_fill_circle(ctx, GPoint(cx, cy), r);
  graphics_context_set_stroke_color(ctx, ink);
  graphics_context_set_stroke_width(ctx, size >= 20 ? 2 : 1);
  int r1 = size * 33 / 100, r2 = size * 47 / 100;
  for (int i = 0; i < 8; i++) {
    int32_t a = i * (TRIG_MAX_ANGLE / 8);
    int sx = cx + (int)((int64_t)sin_lookup(a) * r1 / TRIG_MAX_ANGLE);
    int sy = cy - (int)((int64_t)cos_lookup(a) * r1 / TRIG_MAX_ANGLE);
    int ex = cx + (int)((int64_t)sin_lookup(a) * r2 / TRIG_MAX_ANGLE);
    int ey = cy - (int)((int64_t)cos_lookup(a) * r2 / TRIG_MAX_ANGLE);
    graphics_draw_line(ctx, GPoint(sx, sy), GPoint(ex, ey));
  }
  graphics_context_set_stroke_width(ctx, 1);
}

static void wx_cloud(GContext *ctx, int x, int y, int w, int h, GColor ink) {
  int base = y + h * 72 / 100;
  int r1 = w * 15 / 100, r2 = w * 21 / 100, r3 = w * 14 / 100;
  if (r1 < 2) r1 = 2;
  if (r2 < 2) r2 = 2;
  if (r3 < 2) r3 = 2;
  if (base - 2 * r2 < y) {
    r2 = (base - y) / 2;
    if (r2 < 2) r2 = 2;
  }
  int c1x = x + w * 30 / 100, c2x = x + w * 50 / 100, c3x = x + w * 71 / 100;
  graphics_context_set_fill_color(ctx, ink);
  graphics_fill_circle(ctx, GPoint(c1x, base - r1), r1);
  graphics_fill_circle(ctx, GPoint(c2x, base - r2), r2);
  graphics_fill_circle(ctx, GPoint(c3x, base - r3), r3);
  graphics_fill_rect(ctx, GRect(c1x, base - r1, c3x - c1x, r1), 0, GCornerNone);
}

static void draw_weather_symbol(GContext *ctx, int x, int y, int w, int h, int kind, GColor ink) {
  if (kind == WX_NONE || w < 4 || h < 4) return;
  graphics_context_set_stroke_color(ctx, ink);
  graphics_context_set_fill_color(ctx, ink);
  graphics_context_set_stroke_width(ctx, 1);
  int s = w < h ? w : h;
  switch (kind) {
    case WX_CLEAR:
      wx_sun(ctx, x + (w - s) / 2, y + (h - s) / 2, s, ink);
      break;
    case WX_PARTLY: {
      int sun = s * 60 / 100;
      wx_sun(ctx, x, y, sun, ink);
      wx_cloud(ctx, x + w * 26 / 100, y + h * 30 / 100, w * 74 / 100, h * 70 / 100, ink);
      break;
    }
    case WX_CLOUD:
      wx_cloud(ctx, x, y + h * 6 / 100, w, h * 88 / 100, ink);
      break;
    case WX_FOG: {
      int y1 = y + h * 30 / 100, y2 = y + h * 50 / 100, y3 = y + h * 70 / 100;
      graphics_draw_line(ctx, GPoint(x + w * 6 / 100, y1), GPoint(x + w * 94 / 100, y1));
      graphics_draw_line(ctx, GPoint(x, y2), GPoint(x + w * 80 / 100, y2));
      graphics_draw_line(ctx, GPoint(x + w * 16 / 100, y3), GPoint(x + w, y3));
      break;
    }
    default: {
      int ch = h * 62 / 100;
      wx_cloud(ctx, x, y, w, ch, ink);
      int base = y + ch * 72 / 100;
      int top = base + (y + h - base) * 12 / 100;
      int bot = y + h;
      if (kind == WX_DRIZZLE) {
        int r = s * 7 / 100;
        if (r < 1) r = 1;
        graphics_context_set_fill_color(ctx, ink);
        graphics_fill_circle(ctx, GPoint(x + w * 30 / 100, top + r), r);
        graphics_fill_circle(ctx, GPoint(x + w * 50 / 100, top + r + 1), r);
        graphics_fill_circle(ctx, GPoint(x + w * 70 / 100, top + r), r);
      } else if (kind == WX_RAIN) {
        graphics_context_set_stroke_color(ctx, ink);
        graphics_context_set_stroke_width(ctx, s >= 20 ? 2 : 1);
        for (int i = 0; i < 3; i++) {
          int px0 = x + w * (30 + 20 * i) / 100;
          graphics_draw_line(ctx, GPoint(px0, top), GPoint(px0 - w * 7 / 100, bot));
        }
      } else if (kind == WX_SNOW) {
        graphics_context_set_stroke_color(ctx, ink);
        int my = (top + bot) / 2;
        int len = (bot - top) / 2;
        if (len < 2) len = 2;
        for (int i = 0; i < 3; i++) {
          int mx = x + w * (30 + 20 * i) / 100;
          graphics_draw_line(ctx, GPoint(mx - len, my), GPoint(mx + len, my));
          graphics_draw_line(ctx, GPoint(mx, my - len), GPoint(mx, my + len));
        }
      } else if (kind == WX_THUNDER) {
        int dh = bot - top;
        if (dh < 3) dh = 3;
        GPoint bolt[6] = {
            GPoint(x + w * 58 / 100, top),
            GPoint(x + w * 34 / 100, top + dh * 55 / 100),
            GPoint(x + w * 48 / 100, top + dh * 55 / 100),
            GPoint(x + w * 40 / 100, bot),
            GPoint(x + w * 68 / 100, top + dh * 38 / 100),
            GPoint(x + w * 54 / 100, top + dh * 38 / 100),
        };
        GPathInfo info = {.num_points = 6, .points = bolt};
        GPath *path = gpath_create(&info);
        if (path) {
          gpath_draw_filled(ctx, path);
          gpath_destroy(path);
        }
      }
      break;
    }
  }
  graphics_context_set_stroke_width(ctx, 1);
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
  // Kept at the real dial's proportions: the wordmark spans about a third of the radius.
  GFont f_sw = fonts_get_system_font(large ? FONT_KEY_GOTHIC_14_BOLD : FONT_KEY_GOTHIC_09);
  int y_sw = cy + (R * 775 + 500) / 1000;
  int y_ch = cy + (R * 862 + 500) / 1000;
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
  draw_text_in(ctx, buf, font, GColorBlack, box, GTextAlignmentCenter);
}

static int corner_angle_deg(uint8_t corner) {
  switch (corner) {
    case XS_CORNER_TL: return -45;
    case XS_CORNER_TR: return 45;
    case XS_CORNER_BL: return -135;
    case XS_CORNER_BR: return 135;
    default: return 0;
  }
}

static void draw_indicators_round(GContext *ctx, int cx, int cy, int R, bool large,
                                  bool bt_connected, int battery_percent) {
  GFont wfont = fonts_get_system_font(FONT_KEY_GOTHIC_14_BOLD);
  char temp[12];
  format_temp(temp, sizeof(temp));
  GSize ts = measure_text(temp, wfont);
  int r_b = (R * 115 + 500) / 1000;
  if (r_b < 8) r_b = 8;
  int r0 = (R * 72) / 100;
  int gap = large ? 4 : 3;
  int pad = r_b / 2 + 1;
  bool wx_icon = g_settings.weather_icon && g_weather_valid && weather_kind(g_weather_code) != WX_NONE;
  int wx_icon_size = wx_icon ? r_b * 14 / 10 : 0;
  int wx_gap = wx_icon ? 3 : 0;
  int w_badge[3] = {2 * r_b, 2 * r_b, wx_icon_size + wx_gap + ts.w + 2 * pad};
  uint8_t corners[3] = {g_settings.bt_corner, g_settings.batt_corner, g_settings.weather_corner};
  GColor bg = bg_color();
  GColor ink = ink_color();

  for (int c = 1; c <= 4; c++) {
    int ids[3];
    int count = 0;
    for (int i = 0; i < 3; i++) {
      if (corners[i] == c) ids[count++] = i;
    }
    if (count == 0) continue;
    int total = 0;
    for (int i = 0; i < count; i++) total += w_badge[ids[i]];
    total += gap * (count - 1);
    int base_deg = corner_angle_deg((uint8_t)c);
    int pos = 0;
    for (int i = 0; i < count; i++) {
      int id = ids[i];
      int w = w_badge[id];
      int centre_along = pos + w / 2 - total / 2;
      pos += w + gap;
      int32_t angle = (int32_t)base_deg * TRIG_MAX_ANGLE / 360 +
                      (int32_t)((int64_t)centre_along * TRIG_MAX_ANGLE * 1000 / (6283 * r0));
      int bx = cx + (int)((int64_t)sin_lookup(angle) * r0 / TRIG_MAX_ANGLE);
      int by = cy - (int)((int64_t)cos_lookup(angle) * r0 / TRIG_MAX_ANGLE);
      // Badge in the dial background colour so the glyph stays readable over the X.
      graphics_context_set_fill_color(ctx, bg);
      if (id == 2) {
        graphics_fill_rect(ctx, GRect(bx - w / 2, by - r_b, w, 2 * r_b), r_b, GCornersAll);
      } else {
        graphics_fill_circle(ctx, GPoint(bx, by), r_b);
      }
      if (id == 0) {
        int bh = (int)((int64_t)R * 17 / 100);
        draw_bt_icon(ctx, bx, by, bh, bt_connected, ink);
      } else if (id == 1) {
        int bw = (int)((int64_t)R * 20 / 100);
        int bh = (int)((int64_t)R * 95 / 1000);
        if (bw < 10) bw = 10;
        if (bh < 5) bh = 5;
        draw_battery_icon(ctx, bx - bw / 2, by - bh / 2, bw, bh, battery_percent, ink);
      } else if (wx_icon) {
        int ix = bx - w / 2 + pad;
        draw_weather_symbol(ctx, ix, by - wx_icon_size / 2, wx_icon_size, wx_icon_size,
                            weather_kind(g_weather_code), ink);
        graphics_context_set_text_color(ctx, ink);
        draw_text_call(ctx, temp, wfont,
                       GRect(ix + wx_icon_size + wx_gap, by - ts.h / 2, ts.w + 2, ts.h + 6),
                       GTextAlignmentLeft, NULL);
      } else {
        graphics_context_set_text_color(ctx, ink);
        draw_text_call(ctx, temp, wfont,
                           GRect(bx - w / 2, by - ts.h / 2, w, ts.h + 6), GTextAlignmentCenter,
                           NULL);
      }
    }
  }
}

static void draw_round(GContext *ctx, GRect bounds, const struct tm *now, bool bt_connected,
                       int battery_percent) {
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
  draw_wordmark_round(ctx, cx, cy, R, large, ink);
  draw_date_round(ctx, now, cx, cy, R, large);
  draw_indicators_round(ctx, cx, cy, R, large, bt_connected, battery_percent);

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
  if (g_settings.show_seconds) {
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
  graphics_context_set_fill_color(ctx, ink);
  for (int r = 0; r < 14; r++) {
    int y0 = px(148 + r, oy, s1000);
    int y1 = px(149 + r, oy, s1000);
    int c = 0;
    while (c < 55) {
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
                                 bool bt_connected, int battery_percent) {
  bool large = s1000 >= 1200;
  GColor ink = ink_color();
  GFont wfont = fonts_get_system_font(large ? FONT_KEY_GOTHIC_18_BOLD : FONT_KEY_GOTHIC_14_BOLD);
  char temp[12];
  format_temp(temp, sizeof(temp));
  GSize ts = measure_text(temp, wfont);
  int gap = (5 * s1000 + 500) / 1000;
  int batt_w = (26 * s1000 + 500) / 1000;
  int batt_h = (11 * s1000 + 500) / 1000;
  int bt_w = (8 * s1000 + 500) / 1000;
  int bt_h = (12 * s1000 + 500) / 1000;
  bool wx_icon = g_settings.weather_icon && g_weather_valid && weather_kind(g_weather_code) != WX_NONE;
  int icon_h = (14 * s1000 + 500) / 1000;
  int icon_w = (16 * s1000 + 500) / 1000;
  int icon_gap = (4 * s1000 + 500) / 1000;
  int wx_w = ts.w + (wx_icon ? icon_w + icon_gap : 0);
  int left = ox + (3 * s1000 + 500) / 1000;
  int right = ox + (141 * s1000 + 500) / 1000;
  int top_cy = oy + (9 * s1000 + 500) / 1000;
  int bot_cy = oy + (159 * s1000 + 500) / 1000;
  (void)w;
  (void)h;
  uint8_t corners[3] = {g_settings.bt_corner, g_settings.batt_corner, g_settings.weather_corner};

  for (int c = 1; c <= 4; c++) {
    int ids[3], widths[3];
    int count = 0;
    if (corners[0] == c) {
      ids[count] = 0;
      widths[count] = bt_w;
      count++;
    }
    if (corners[1] == c) {
      ids[count] = 1;
      widths[count] = batt_w;
      count++;
    }
    if (corners[2] == c) {
      ids[count] = 2;
      widths[count] = wx_w;
      count++;
    }
    if (count == 0) continue;
    bool is_left = (c == XS_CORNER_TL || c == XS_CORNER_BL);
    bool is_top = (c == XS_CORNER_TL || c == XS_CORNER_TR);
    int cy = is_top ? top_cy : bot_cy;
    int cursor = is_left ? left : right;
    for (int i = 0; i < count; i++) {
      int item_w = widths[i];
      int x;
      if (is_left) {
        x = cursor;
        cursor += item_w + gap;
      } else {
        x = cursor - item_w;
        cursor -= item_w + gap;
      }
      if (ids[i] == 0) {
        draw_bt_icon(ctx, x + item_w / 2, cy, bt_h, bt_connected, ink);
      } else if (ids[i] == 1) {
        draw_battery_icon(ctx, x, cy - batt_h / 2, batt_w, batt_h, battery_percent, ink);
      } else if (wx_icon) {
        draw_weather_symbol(ctx, x, cy - icon_h / 2, icon_w, icon_h, weather_kind(g_weather_code),
                            ink);
        draw_text_in(ctx, temp, wfont, ink, GRect(x + icon_w + icon_gap, cy - 24, ts.w + 4, 48),
                     GTextAlignmentLeft);
      } else {
        draw_text_in(ctx, temp, wfont, ink, GRect(x, cy - 24, item_w + 2, 48),
                     GTextAlignmentCenter);
      }
    }
  }
}

static void draw_rect(GContext *ctx, GRect bounds, const struct tm *now, bool bt_connected,
                      int battery_percent) {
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

  draw_wordmark_rect(ctx, ox, oy, s1000, ink);
  draw_date_rect(ctx, now, ox, oy, s1000);
  draw_indicators_rect(ctx, w, h, ox, oy, s1000, bt_connected, battery_percent);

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
  if (g_settings.show_seconds) {
    draw_seconds_hand(ctx, cx, cy, R, second_angle(now));
  }
  draw_hub(ctx, cx, cy, R);
}

#endif  // !PBL_ROUND

// ---------------------------------------------------------------- entry point

void face_draw(GContext *ctx, GRect bounds, const struct tm *now, bool bt_connected,
               int battery_percent) {
  graphics_context_set_antialiased(ctx, true);
  graphics_context_set_stroke_width(ctx, 1);
#if defined(PBL_ROUND)
  draw_round(ctx, bounds, now, bt_connected, battery_percent);
#else
  draw_rect(ctx, bounds, now, bt_connected, battery_percent);
#endif
}
