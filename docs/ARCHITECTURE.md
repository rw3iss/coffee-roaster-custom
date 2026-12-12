# Architecture

```
            +---------------------------- roaster (ESP32-S3) -----------------------------+
 probes --> | Board --> Controller (roaster_core) --> Board --> relays, SSR/triac, fans,   |
 CT, panel  |   ^            ^      |                          light, buzzer             |
            |   |       Commands    Snapshot / RoastLog                                   |
            |   |            |      v                                                     |
            |  Ui (LVGL)   App (locks, tasks, Storage: profiles, settings, logs)          |
            |                ^                                                            |
            |               Api (JSON) <-- SerialLink (USB, Artisan TC4) / BleLink        |
            +----------------|-------------------------------------------------------------+
                             | protocol/PROTOCOL.md (JSON lines)
            +----------------v---------------------------+
            | sdk/ts: RoasterClient + transports + math  |  <- apps/web (PWA), desktop shell (Tauri, planned)
            +--------------------------------------------+
```

| Part | Folder | Notes |
|---|---|---|
| Hardware | `hardware/` | KiCad: Rev A (full board) and LITE (12 V board + modules) |
| Roast logic | `firmware/lib/roaster_core` | No hardware code; unit-tested on a PC (`pio test -e native`) |
| Firmware | `firmware/src` | Board drivers, tasks, storage, links, screen |
| Protocol | `protocol/` | The contract between the firmware and every app |
| SDK | `sdk/ts` | Types, client, transports, the same profile math as the firmware |
| App | `apps/web` | PWA stub; the design in `apps/web/DESIGN.md` |
| Old code | `legacy/` | The Arduino Mega firmware, the first LVGL UI and the first web app, for reference |

**One source per rule.** A profile's curves are evaluated by `roaster::Curve::at` (C++) and `curveAt` (TS); the
validation rules exist in `Profile::validate` and `validateProfile`. Change them together (tests on both sides).
Commands are one table in `Json.cpp`, one union in `types.ts`, one table in `PROTOCOL.md`.

**Optional everything.** The roaster runs alone. The app, Bluetooth, the second bean probe, the CT, the second
heater, the convection fan and the front panel are optional: the firmware reports what it found in `hello.caps`,
and the apps show only those controls.
