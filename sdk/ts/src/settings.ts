// Settings defaults and validation: the same rules as Settings::validate (firmware/lib/roaster_core).
import type { DisplaySettings, Settings, SettingsPatch, SoundSettings } from './types';

export const defaultSoundSettings = (): SoundSettings => ({
  enabled: true, volume: 70, voice: true, roastEnd: true, dropReady: true, preheatDone: true, coolDone: false, stopResume: true,
  alerts: [0, 1, 2].map(() => ({ enabled: false, temp: 0, probe: 'bt' as const })) as SoundSettings['alerts'],
});

export const defaultDisplaySettings = (): DisplaySettings => ({
  heat: 'percent', air: 'percent', drum: 'percent', conv: 'percent', airMaxRpm: 0, drumMaxRpm: 0, convMaxRpm: 0,
  refreshMs: 250, fontScale: 1, brightness: 100, chartMinutes: 15, dimAfterMin: 0, tempDecimals: 1,
});

/** Applies a settings.put patch (nested sound / display merge; alerts merge per index). */
export function mergeSettings(s: Settings, patch: SettingsPatch): Settings {
  const alerts = s.sound.alerts.map((a, i) => ({ ...a, ...(patch.sound?.alerts?.[i] ?? {}) })) as SoundSettings['alerts'];
  return {
    ...s,
    ...patch,
    sound: { ...s.sound, ...patch.sound, alerts },
    display: { ...s.display, ...patch.display },
  } as Settings;
}

/** '' when valid, else the reason (like the firmware). */
export function validateSettings(s: Settings): string {
  const d = s.display;
  const snd = s.sound;
  if (!s.deviceName || s.deviceName.length > 24) return 'deviceName: 1-24 characters';
  if (s.beanProbes !== 1 && s.beanProbes !== 2) return 'beanProbes: 1 or 2';
  if (!['average', 'bean1', 'bean2'].includes(s.beanMode)) return 'beanMode: "average", "bean1" or "bean2"';
  if (s.heaterCount !== 1 && s.heaterCount !== 2) return 'heaterCount: 1 or 2';
  if (!(snd.volume >= 0 && snd.volume <= 100)) return 'sound.volume: 0..100';
  if (snd.alerts.some((a) => !(a.temp >= 0 && a.temp <= 300))) return 'sound.alerts: temp 0..300';
  if (snd.alerts.some((a) => a.probe !== 'bt' && a.probe !== 'et')) return 'sound.alerts: probe "bt" or "et"';
  for (const k of ['heat', 'air', 'drum', 'conv'] as const)
    if (d[k] !== 'percent' && d[k] !== 'value') return `display.${k}: "percent" or "value"`;
  if ([d.airMaxRpm, d.drumMaxRpm, d.convMaxRpm].some((v) => !(v >= 0 && v <= 20000))) return 'display: max rpm 0..20000';
  if (![100, 250, 500, 1000].includes(d.refreshMs)) return 'display.refreshMs: 100, 250, 500 or 1000';
  if (![0, 1, 2].includes(d.fontScale)) return 'display.fontScale: 0..2';
  if (!(d.brightness >= 10 && d.brightness <= 100)) return 'display.brightness: 10..100';
  if (![10, 15, 20].includes(d.chartMinutes)) return 'display.chartMinutes: 10, 15 or 20';
  if (!(d.dimAfterMin >= 0 && d.dimAfterMin <= 120)) return 'display.dimAfterMin: 0..120';
  if (d.tempDecimals !== 0 && d.tempDecimals !== 1) return 'display.tempDecimals: 0 or 1';
  if (s.resumeLimitSec !== 0 && !(s.resumeLimitSec >= 60 && s.resumeLimitSec <= 300)) return 'resumeLimitSec: 0 or 60..300';
  return '';
}

/** Tile value for the display settings: percent, or setpoint / rpm. undefined = unknown (show "--"). */
export function tileValue(
  mode: DisplaySettings['heat'],
  pct: number,
  opts: { maxRpm?: number; setpoint?: number },
): { value: number | undefined; unit: '%' | 'rpm' | 'C' } {
  if (mode === 'percent') return { value: pct, unit: '%' };
  if (opts.maxRpm !== undefined) return { value: opts.maxRpm > 0 ? Math.round((pct * opts.maxRpm) / 100) : undefined, unit: 'rpm' };
  return { value: opts.setpoint, unit: 'C' };
}

/** Fills keys an older firmware does not send with the defaults. */
export function normalizeSettings(s: Settings): Settings {
  const sound = { ...defaultSoundSettings(), ...s.sound };
  const alerts = defaultSoundSettings().alerts.map((a, i) => ({ ...a, ...(s.sound?.alerts?.[i] ?? {}) })) as SoundSettings['alerts'];
  return { ...s, sound: { ...sound, alerts }, display: { ...defaultDisplaySettings(), ...s.display }, resumeLimitSec: s.resumeLimitSec ?? 120 };
}
