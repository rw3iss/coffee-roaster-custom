// Board settings: sound (with clip upload), display, roast. Every change is saved at once (settings.put).
import { useEffect, useState } from 'preact/hooks';
import {
  SOUND_EVENTS,
  toFahrenheit,
  type BeanMode,
  type DisplaySettings,
  type SettingsPatch,
  type SoundClip,
  type SoundEventName,
  type SoundSettings,
  type TileMode,
} from '@roaster/sdk';
import { convertClip, CLIP_MAX_SEC } from '../lib/audio';
import { connection, useConnection } from '../state';

const EVENT_LABELS: Record<SoundEventName, string> = {
  preheatDone: 'Preheat done',
  dropReady: 'Drop ready',
  roastEnd: 'Roast end',
  alert1: 'Alert 1',
  alert2: 'Alert 2',
  alert3: 'Alert 3',
  stopped: 'Stopped',
  resumed: 'Resumed',
  estop: 'Emergency stop',
  fault: 'Fault',
  beep: 'Beep',
};
const EVENT_FLAGS: [keyof SoundSettings, string][] = [
  ['preheatDone', 'Preheat done'],
  ['dropReady', 'Drop ready'],
  ['roastEnd', 'Roast end'],
  ['coolDone', 'Cooling done'],
  ['stopResume', 'Stop / resume'],
];
const TILES: [keyof DisplaySettings, string, string][] = [
  ['heat', 'Heat', 'target temperature'],
  ['air', 'Air', 'rpm'],
  ['drum', 'Drum', 'rpm'],
  ['conv', 'Convection', 'rpm'],
];
const RPM: [keyof DisplaySettings, string][] = [
  ['airMaxRpm', 'Air fan'],
  ['drumMaxRpm', 'Drum'],
  ['convMaxRpm', 'Convection fan'],
];
const BEAN_MODES: Record<BeanMode, string> = { average: 'Average', bean1: 'Bean 1', bean2: 'Bean 2' };

export function Settings() {
  const conn = useConnection();
  const st = conn.settings;
  const [error, setError] = useState('');
  const [clips, setClips] = useState<SoundClip[]>([]);
  const [busy, setBusy] = useState<Partial<Record<SoundEventName, string>>>({});

  const reloadClips = () => conn.client?.listSounds().then(setClips).catch(() => setClips([]));
  useEffect(() => void reloadClips(), [conn.client]);

  if (!st) return <p class="muted">Loading settings…</p>;
  const f = st.fahrenheit;
  const toUser = (c: number) => Math.round(f ? toFahrenheit(c) : c);
  const fromUser = (v: number) => (f ? ((v - 32) * 5) / 9 : v);
  const unit = f ? '°F' : '°C';
  const speaker = conn.hello?.caps.speaker ?? false;

  const save = (patch: SettingsPatch) =>
    connection
      .saveSettings(patch)
      .then(() => setError(''))
      .catch((e: Error) => setError(e.message));
  const sound = (patch: Partial<SoundSettings>) => save({ sound: patch });
  const display = (patch: Partial<DisplaySettings>) => save({ display: patch });
  const alert = (i: number, patch: Partial<SoundSettings['alerts'][number]>) => {
    const alerts = st.sound.alerts.map((a, j) => (j === i ? { ...a, ...patch } : a)) as SoundSettings['alerts'];
    void sound({ alerts });
  };

  const run = async (event: SoundEventName, label: string, fn: () => Promise<unknown>) => {
    setBusy((b) => ({ ...b, [event]: label }));
    try {
      await fn();
      setError('');
    } catch (e) {
      setError(`${EVENT_LABELS[event]}: ${(e as Error).message}`);
    }
    setBusy((b) => ({ ...b, [event]: undefined }));
    await reloadClips();
  };
  const upload = (event: SoundEventName, file: File) =>
    run(event, 'Converting…', async () => {
      const clip = await convertClip(file);
      if (clip.trimmed) setError(`${EVENT_LABELS[event]}: cut to ${CLIP_MAX_SEC} s`);
      await conn.client?.uploadSound(event, clip.wav, (sent, total) =>
        setBusy((b) => ({ ...b, [event]: `Uploading ${Math.round((sent / total) * 100)}%` })),
      );
    });

  return (
    <section class="settings-page">
      {error && <p class="banner fault">{error}</p>}

      <fieldset>
        <legend>Sound</legend>
        <Toggle label="Sound on" checked={st.sound.enabled} onChange={(v) => sound({ enabled: v })} />
        <label class="field">
          Volume
          <input type="range" min={0} max={100} step={5} value={st.sound.volume}
            onChange={(e) => sound({ volume: Number(e.currentTarget.value) })} />
          <span class="muted">{st.sound.volume}%</span>
        </label>
        <Toggle label="Voice clips (play an uploaded clip when there is one, else a tone)" checked={st.sound.voice}
          onChange={(v) => sound({ voice: v })} />
        <div class="grid">
          {EVENT_FLAGS.map(([k, label]) => (
            <Toggle key={k} label={label} checked={st.sound[k] as boolean} onChange={(v) => sound({ [k]: v })} />
          ))}
        </div>
        <p class="muted">Faults and emergency stop always sound.</p>

        <h3>Temperature alerts</h3>
        <p class="muted">Each alert sounds once per roast when the probe rises through the temperature.</p>
        {st.sound.alerts.map((a, i) => (
          <div class="row" key={i}>
            <Toggle label={`Alert ${i + 1}`} checked={a.enabled} onChange={(v) => alert(i, { enabled: v })} />
            <input type="number" min={0} max={f ? 572 : 300} value={toUser(a.temp)}
              onChange={(e) => alert(i, { temp: Math.round(fromUser(Number(e.currentTarget.value)) * 10) / 10 })} />
            <span class="muted">{unit}</span>
            <select value={a.probe} onChange={(e) => alert(i, { probe: e.currentTarget.value as 'bt' | 'et' })}>
              <option value="bt">Bean</option>
              <option value="et">Environment</option>
            </select>
          </div>
        ))}

        <h3>Clips</h3>
        {!speaker && <p class="muted">This board has a buzzer: clips play only on boards with a speaker.</p>}
        <p class="muted">Any audio file; converted here to 16 kHz mono WAV (max {CLIP_MAX_SEC} s).</p>
        <table class="clips">
          <tbody>
            {SOUND_EVENTS.map((ev) => {
              const clip = clips.find((c) => c.event === ev);
              const b = busy[ev];
              return (
                <tr key={ev}>
                  <td>{EVENT_LABELS[ev]}</td>
                  <td class="muted">{b ?? (clip ? `${(clip.bytes / 1024).toFixed(0)} KB` : 'tone')}</td>
                  <td class="row">
                    <label class={`button${b ? ' disabled' : ''}`}>
                      Upload
                      <input type="file" accept="audio/*" hidden disabled={!!b}
                        onChange={(e) => {
                          const file = e.currentTarget.files?.[0];
                          e.currentTarget.value = '';
                          if (file) void upload(ev, file);
                        }} />
                    </label>
                    <button disabled={!!b || !speaker} onClick={() => run(ev, 'Playing…', () => conn.client!.testSound(ev))}>Test</button>
                    <button disabled={!!b || !clip} onClick={() => run(ev, 'Deleting…', () => conn.client!.deleteSound(ev))}>Delete</button>
                  </td>
                </tr>
              );
            })}
          </tbody>
        </table>
      </fieldset>

      <fieldset>
        <legend>Display</legend>
        <h3>Tiles</h3>
        {TILES.map(([k, label, value]) => (
          <label class="field" key={k}>
            {label}
            <select value={st.display[k] as TileMode} onChange={(e) => display({ [k]: e.currentTarget.value as TileMode })}>
              <option value="percent">Percent</option>
              <option value="value">Value ({value})</option>
            </select>
          </label>
        ))}
        <h3>Speed calibration</h3>
        <p class="muted">rpm at 100 %. 0 = unknown: value tiles show "--".</p>
        {RPM.map(([k, label]) => (
          <label class="field" key={k}>
            {label}
            <input type="number" min={0} max={20000} step={10} value={st.display[k] as number}
              onChange={(e) => display({ [k]: Number(e.currentTarget.value) })} />
            <span class="muted">rpm</span>
          </label>
        ))}
        <h3>Screen</h3>
        <Select label="Refresh" value={st.display.refreshMs} options={[[100, '100 ms'], [250, '250 ms'], [500, '500 ms'], [1000, '1 s']]}
          onChange={(v) => display({ refreshMs: v as DisplaySettings['refreshMs'] })} />
        <Select label="Font size" value={st.display.fontScale} options={[[0, 'Small'], [1, 'Normal'], [2, 'Large']]}
          onChange={(v) => display({ fontScale: v as DisplaySettings['fontScale'] })} />
        <label class="field">
          Brightness
          <input type="range" min={10} max={100} step={5} value={st.display.brightness}
            onChange={(e) => display({ brightness: Number(e.currentTarget.value) })} />
          <span class="muted">{st.display.brightness}%</span>
        </label>
        <Select label="Chart" value={st.display.chartMinutes} options={[[10, '10 min'], [15, '15 min'], [20, '20 min']]}
          onChange={(v) => display({ chartMinutes: v as DisplaySettings['chartMinutes'] })} />
        <Select label="Dim when idle" value={st.display.dimAfterMin}
          options={[[0, 'Never'], [1, 'After 1 min'], [5, 'After 5 min'], [10, 'After 10 min'], [30, 'After 30 min']]}
          onChange={(v) => display({ dimAfterMin: v })} />
        <Select label="Temperature decimals" value={st.display.tempDecimals} options={[[0, '0 (187°)'], [1, '1 (187.3°)']]}
          onChange={(v) => display({ tempDecimals: v as DisplaySettings['tempDecimals'] })} />
        <Select label="Units" value={st.fahrenheit ? 1 : 0} options={[[0, '°C'], [1, '°F']]}
          onChange={(v) => save({ fahrenheit: v === 1 })} />
      </fieldset>

      <fieldset>
        <legend>Roast</legend>
        <Select label="Resume after stop" value={st.resumeLimitSec}
          options={[[0, 'Off (no limit)'], [60, '1 min'], [120, '2 min'], [180, '3 min'], [240, '4 min'], [300, '5 min']]}
          onChange={(v) => save({ resumeLimitSec: v })} />
        <label class="field">
          BT from
          <select value={st.beanMode} disabled={st.beanProbes !== 2}
            onChange={(e) => save({ beanMode: e.currentTarget.value as BeanMode })}>
            {Object.entries(BEAN_MODES).map(([v, label]) => (
              <option key={v} value={v}>{label}</option>
            ))}
          </select>
          {st.beanProbes !== 2 && <span class="muted">(needs two bean probes)</span>}
        </label>
      </fieldset>
    </section>
  );
}

function Toggle(props: { label: string; checked: boolean; onChange: (v: boolean) => void }) {
  return (
    <label class="toggle">
      <input type="checkbox" checked={props.checked} onChange={(e) => props.onChange(e.currentTarget.checked)} />
      {props.label}
    </label>
  );
}

function Select(props: { label: string; value: number; options: [number, string][]; onChange: (v: number) => void }) {
  return (
    <label class="field">
      {props.label}
      <select value={props.value} onChange={(e) => props.onChange(Number(e.currentTarget.value))}>
        {props.options.map(([v, label]) => (
          <option key={v} value={v}>{label}</option>
        ))}
      </select>
    </label>
  );
}
