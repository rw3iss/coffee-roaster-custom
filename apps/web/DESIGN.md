# Roaster app: design

The app is optional: the roaster runs a full roast from its own screen. The app adds a big screen, profile
editing, roast history and comparison. It uses the same protocol and the same profile math as the firmware
(`@roaster/sdk`).

## Platform

| Piece | Choice | Why |
|---|---|---|
| UI | Preact + TypeScript + SCSS (Vite) | Small and fast; the same code runs as a PWA and inside the desktop shell |
| Install (browser) | PWA (`vite-plugin-pwa`) | "Install" from Chrome / Edge; works offline. USB = Web Serial, Bluetooth = Web Bluetooth |
| Desktop | **Tauri 2** shell (planned, `apps/desktop`) | Native window, ~10 MB, no Electron. Its webview has no Web Serial / Web Bluetooth on every OS, so the shell adds a `Transport` backed by Tauri plugins (`tauri-plugin-serialplugin`, a BLE plugin). The UI code does not change |
| Mobile | The PWA on Android (Chrome: Web Bluetooth). iOS has no Web Bluetooth: Tauri 2 mobile later |

Wails is the alternative shell (Go backend); Tauri wins on size and plugins for serial / BLE.

## Screens

1. **Connect**: USB, Bluetooth, Demo (simulator). Remembers the last device; reconnects by itself.
2. **Roast** (now: stub): live readings, chart (bean, environment, rate of rise on a second axis, the planned
   curve ahead, event marks), outputs, controls. Large type, readable from across the room. Keyboard: Space =
   main action, M = mark, ↑/↓ = shift the target.
3. **Profiles** (now: list + preview): the **profile editor**
   - One timeline (x = roast time, y = temperature), with lanes under it for fan, drum and convection (%).
   - Points are handles: drag to move (snaps to 5 s / 1°), double-click to add, Delete to remove, hold Shift to
     move only in time or only in value. Hover shows the time, the value and the rate of rise of that segment.
   - Overlays: a past roast's bean curve (pick from history) to design the next profile against it.
   - Side panel: name, notes, preheat (charge temperature, hold), drop (temperature, max time, auto), cooling.
   - Validation from the SDK (`validateProfile`) as you edit; Save sends `profile.put`. Undo / redo.
   - Import / export JSON (and Artisan alog background curves later).
4. **History**: saved logs from the board (`log.list` / `log.get`), compare two roasts, export CSV, notes and
   ratings per roast (stored in the app).
5. **Settings**: every board setting with its meaning and range; PID with a live step-response view;
   probe calibration offsets; firmware info and (later) update.

## Code layout

```
apps/web/src/
  main.tsx          routing between pages
  state.ts          the one RoasterClient and its status (hook: useConnection)
  components/       CurveChart (SVG; becomes the editor's canvas)
  pages/            Dashboard, Profiles, Settings (History, Editor next)
  lib/audio.ts      clip conversion (WebAudio OfflineAudioContext -> 16 kHz mono WAV)
  styles/app.scss   palette shared with the firmware's Theme.h
```

Rules: pages read state through `useConnection()` and act through `connection.client` (SDK) only; no protocol
strings in components; every value the roaster also computes (curves, validation) comes from the SDK.
