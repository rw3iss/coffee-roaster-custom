# Roaster app (web / PWA)

Stub of the roaster's app: connect over USB or Bluetooth (or the built-in simulator), watch a roast live, start /
charge / drop / mark, pick a profile. With two bean probes the Roast page shows Bean 1 / Bean 2 (readings and
dim chart lines); its **Settings** section picks what BT is (average, bean 1, bean 2). The full design (profile timeline editor, history, desktop shell) is in
[DESIGN.md](DESIGN.md).

```bash
# from the repository root
npm install
npm run dev        # http://localhost:5173 (USB / Bluetooth need Chrome or Edge)
npm run build      # static PWA in apps/web/dist
npm run check      # SDK type check + tests, app type check
```

Click **Demo (simulator)** to try it without a roaster.
