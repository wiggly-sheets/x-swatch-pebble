# tools

- `make_icon.py` regenerates the app icons (`resources/icons/icon.png`, `store/icon_144x144.png`, `store/icon_80x80.png`).
- The weather symbols in `resources/images/wx/` are rasterised from [Lucide](https://lucide.dev) v0.468.0 (ISC licence):
  - `sun` → clear, `cloud-sun` → partly cloudy, `cloud` → cloudy, `cloud-fog` → fog,
    `cloud-drizzle` → drizzle, `cloud-rain` → rain, `cloud-snow` → snow,
    `cloud-lightning` → thunder.
  - Each icon is rendered at 16 px and 22 px in black (`#000000`) and white (`#FFFFFF`) on a
    transparent background with `stroke-width="2.25"`, e.g.:
    `curl -sO https://unpkg.com/lucide-static@0.468.0/icons/cloud-rain.svg` then
    `rsvg-convert -w 16 -h 16 -o wx_rain_16_blk.png cloud-rain.svg`.
  - `src/c/face.c` loads these through `RESOURCE_ID_WX_*` and draws them with `GCompOpSet`.
