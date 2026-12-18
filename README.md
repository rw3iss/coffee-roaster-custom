# Coffee Roaster Custom

Custom controller for a Hottop KN-8828 drum roaster. The OEM board is removed;
this project replaces it with its own hardware, firmware and apps.

| Folder | What | Status |
|---|---|---|
| [`hardware/`](hardware/README.md) | KiCad 10 schematics, PCBs and fab files: **Rev A** (full board, PCBWay) and [**LITE**](hardware/roaster-lite/README.md) (12 V board + relay / SSR modules, JLCPCB) | Routed, DRC clean |
| [`firmware/`](firmware/README.md) | ESP32-S3 firmware for both boards: roast state machine, profiles, PID, safety, LVGL touch screen, USB + Bluetooth | Builds; core logic unit-tested; not yet run on hardware |
| [`sim/`](sim/README.md) | Simulators: the whole firmware on a virtual board on your PC (screen, roaster model, Artisan / web app links) and the LITE board in Wokwi | Both run; Wokwi smoke test passes |
| [`protocol/`](protocol/PROTOCOL.md) | The JSON protocol between the roaster and any app; profile schema | v1 |
| [`sdk/ts/`](sdk/ts/README.md) | TypeScript SDK: types, client, USB / Bluetooth / WebSocket (PC simulator) / demo transports, profile math | Tested |
| [`apps/web/`](apps/web/README.md) | The app (PWA; desktop shell later): live roast, profiles. [Design](apps/web/DESIGN.md) | Stub |
| [`docs/`](docs/ARCHITECTURE.md) | Architecture | |
| `legacy/` | Old Arduino Mega firmware, first LVGL UI, first web app (reference only) | Retired |

## Next steps

1. Order a board (Rev A or LITE). See the README in its folder.
2. Flash the firmware (`firmware/README.md`) and check it on the hardware: probes, outputs, touch orientation, PID tuning.
3. Build the app's profile editor and history (`apps/web/DESIGN.md`), then the desktop shell (Tauri).

Quick commands:

```bash
cd firmware && pio test -e native && pio run -e lite -t upload    # roast logic tests, flash a LITE board
npm install && npm run dev                                         # the app (try "Demo")
cd sim/lvgl && pio run -t exec                                     # the firmware + a simulated roaster on your PC
```

## History

This repository was `coffee-roaster-esp32`. The other roaster repositories are
renamed with a `-defunct` suffix:

- `Arduino-Coffee-Roaster-defunct` — first Arduino Mega framework (2022)
- `coffee-roaster-simple-defunct` — simple Mega implementation
- `coffee-controller-defunct` — first web app, now in `legacy/web-controller/` (history kept)
- `roaster-lvgl-defunct` — first LVGL UI, now in `legacy/lvgl-ui/` (history kept)
