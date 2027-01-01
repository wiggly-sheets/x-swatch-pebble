# X Swatch

A modern rebuild of the classic Swatch X-Rated watchface for every Pebble: Classic and Steel
(aplite), Pebble 2 (diorite), Pebble Time (basalt), Pebble Time Round (chalk), Pebble 2 Duo
(flint), Pebble Time 2 (emery) and Pebble Round 2 (gabbro).

The dial follows the 1987 X-Rated Swatch: white face, the big X to the rim, the "swatch /
SWISS" logo, silver batons and a date at 3 o'clock. All settings live in the Pebble app's
watchface settings page; there are no on-watch menus.

## Settings

- **Presets**: Classic (black X on white, red seconds hand), Purple (purple X on white,
  red seconds hand), Night (white on black, white seconds hand). White hands with a black
  outline on every model; the default settings show battery, Bluetooth and date only.
- **Colours**: background, X, hands and seconds hand, from the 64 colours a Pebble can show. On
  black-and-white watches this becomes an **Inverse mode** switch that flips the face from
  black-on-white to white-on-black; the X, logo, date, hands and indicators all invert.
- **Date**: off, day number (13), weekday + day (Tue 13), US (12/13/26) or EU (13/12/26).
- **Seconds hand**: off, always on, or only while lit up/active (backlight, button press, tap or focus) with a 5/10/15/30/60 s timeout; ticks once a minute while hidden. Enabled for always/active (IGNORE THIS LINE)
- **Battery percentage**: optionally shown above, below, left or right of the battery icon.
- **Top text**: optional inscription along the top, curved on round dials and straight on
  rectangular ones: off, "© PEBBLE 2027", or "© 1987 SWATCH AG" as on the original watch.
- **Indicators**: battery, Bluetooth and weather can each be placed in any corner, on the
  left side (9 o'clock), or turned off. The weather reading can show its unit (e.g. 21°C)
  or just degrees, and can carry a condition icon. Weather is the current temperature in °C or °F from Open-Meteo, located with the
  phone's location when the face is shown; it refreshes about every 15 minutes. A weather
  symbol (sun, cloud, rain, snow, fog, thunder) can optionally sit beside the temperature;
  the symbols are Lucide icons rasterised to 16/22 px bitmaps in resources/images/wx/.

## Build

```bash
pebble build
pebble install --emulator gabbro
```

Requires the Pebble SDK/toolchain matching the Core Devices Pebble app (SDK 4.44 here).

Settings are saved on the watch (persist storage) and on the phone (PKJS localStorage),
and stay in sync over AppMessage. The phone app needs the Internet (api.open-meteo.com)
and Location permissions declared in `package.json` for weather; everything else works
without them.

## Layout

- `src/c/face.c` - drawing for rectangular and round layouts.
- `src/c/settings.c` - settings struct, 16-byte AppMessage/persist blob, weather cache.
- `src/c/main.c` - window, tick subscription, battery/Bluetooth, AppMessage plumbing.
- `src/pkjs/index.js` - stores settings, fetches weather, talks to the settings page.
- `src/config/index.html` - the settings page shown by the Pebble app.
- `resources/icons/icon.png` - 25x25 menu icon used in the pbw.
- `store/` - 144x144 and 80x80 app store icons.
- `tools/make_icon.py` - regenerates all icon sizes (Pillow).
- `shots/` - emulator screenshots (git-ignored).
