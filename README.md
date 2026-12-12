# Coffee Roaster Custom

Custom controller for a Hottop KN-8828 drum roaster. The OEM board is removed;
this project replaces it with its own hardware, firmware and apps.

| Folder | What | Status |
|---|---|---|
| [`hardware/`](hardware/README.md) | KiCad 10 schematics, PCBs and fab files | Ready to order |
| [`hardware/roaster-controller/`](hardware/README.md) | **Rev A** — full board: ESP32-S3, mains PSU, 4 relays, heater triac (PCBWay) | Routed, DRC clean |
| [`hardware/roaster-lite/`](hardware/roaster-lite/README.md) | **LITE L1** — 12 V-only board for relay/SSR modules, 2 heater outputs (JLCPCB) | Routed, DRC clean |
| `hardware/tools/` | Python scripts that generate the schematics, place/route the boards and write fab files | |
| [`firmware/`](firmware/README.md) | Current firmware (Arduino Mega 2560 + HX8357 + MAX6675) | Works; to be ported to the ESP32-S3 boards |
| [`apps/web-controller/`](apps/web-controller/README.md) | Web Bluetooth control app (TypeScript + Preact) | Demo; BLE send is a stub |
| [`apps/lvgl-ui/`](apps/lvgl-ui/README.md) | Touchscreen UI (LVGL, SquareLine export) with a PC simulator. Clone `lvgl` and `lv_drivers` into it first (see its `.gitmodules`). | Prototype |

## Next steps

1. Order a board (Rev A or LITE). See the README in its folder.
2. Port the firmware to the ESP32-S3 GPIO map in the board README
   (thermocouples, PID heater control, watchdog, interlock, CT fault checks).
3. Connect the LVGL UI and the BLE app to the new firmware.

## History

This repository was `coffee-roaster-esp32`. The other roaster repositories are
renamed with a `-defunct` suffix:

- `Arduino-Coffee-Roaster-defunct` — first Arduino Mega framework (2022)
- `coffee-roaster-simple-defunct` — simple Mega implementation
- `coffee-controller-defunct` — web app, now in `apps/web-controller/` (history kept)
- `roaster-lvgl-defunct` — LVGL UI, now in `apps/lvgl-ui/` (history kept)
