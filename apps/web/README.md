# Roaster app (web / PWA)

Stub of the roaster's app: connect over USB or Bluetooth (or the built-in simulator), watch a roast live, start /
charge / drop / mark, pick a profile. With two bean probes the Roast page shows Bean 1 / Bean 2 (readings and
dim chart lines). Stop asks for a second press; a stopped roast shows **Resume** with the time left; **E-STOP**
turns every output off. The **Settings** page edits sound (volume, events, three temperature alerts, a clip per
event: any audio file is converted in the browser to 16 kHz mono WAV and uploaded, with a Test button), display
(tile percent / value, rpm calibration, refresh, font, brightness, chart, dim, decimals, units) and roast (resume
limit, BT source). The full design (profile timeline editor, history, desktop shell) is in
[DESIGN.md](DESIGN.md).

```bash
# from the repository root
npm install
npm run dev        # http://localhost:5173 (USB / Bluetooth need Chrome or Edge)
npm run build      # static PWA in apps/web/dist
npm run check      # SDK type check + tests, app type check
```

Click **Demo (simulator)** to try it without a roaster (a simple model in the browser), or **PC simulator** to
connect to the real firmware running in `sim/lvgl` on this PC (`cd sim/lvgl && pio run -t exec`; WebSocket on
`ws://127.0.0.1:8765`).
