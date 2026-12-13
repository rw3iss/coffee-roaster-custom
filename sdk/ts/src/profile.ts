// Profile math, the same as the firmware's (roaster/Profile.cpp): charts and editors show exactly what the
// roaster will do.
import type { CurvePoint, Profile } from './types';

export function curveAt(points: CurvePoint[] | undefined, t: number, fallback = 0): number {
  if (!points || points.length === 0) return fallback;
  if (t <= points[0][0]) return points[0][1];
  const last = points[points.length - 1];
  if (t >= last[0]) return last[1];
  for (let i = 1; i < points.length; i++) {
    const [tb, vb] = points[i];
    if (t > tb) continue;
    const [ta, va] = points[i - 1];
    const span = tb - ta;
    return span <= 0 ? vb : va + ((vb - va) * (t - ta)) / span;
  }
  return last[1];
}

export const preheatTemp = (p: Profile) => p.preheat?.temp ?? 200;
export const setpointAt = (p: Profile, t: number) => curveAt(p.temp, t, preheatTemp(p));
export const fanAt = (p: Profile, t: number) => curveAt(p.fan, t, p.preheat?.fan ?? 15);
export const drumAt = (p: Profile, t: number) => curveAt(p.drum, t, p.preheat?.drum ?? 100);
export const convectionAt = (p: Profile, t: number) => curveAt(p.convection, t, 0);
export const roastLength = (p: Profile) => p.drop?.maxSec ?? 900;

/** Empty string when the roaster will accept the profile, else the first problem (same rules as the firmware). */
export function validateProfile(p: Profile): string {
  if (!/^[a-z0-9_-]{1,32}$/.test(p.id)) return "id: 1-32 characters a-z, 0-9, '-' or '_'";
  if (!p.name) return 'name is empty';
  const pre = preheatTemp(p);
  if (pre < 50 || pre > 260) return 'preheat.temp: 50..260 C';
  if (!p.temp?.length) return 'temp curve has no points';
  for (const c of [p.temp, p.fan, p.drum, p.convection]) {
    if (!c) continue;
    for (let i = 0; i < c.length; i++) {
      if (c[i][0] < 0 || c[i][0] > 3600) return 'curve time: 0..3600 s';
      if (i && c[i][0] < c[i - 1][0]) return 'curve points must be in time order';
    }
  }
  if (p.temp.some(([, v]) => v < 0 || v > 260)) return 'temp curve: 0..260 C';
  for (const c of [p.fan, p.drum, p.convection])
    if (c?.some(([, v]) => v < 0 || v > 100)) return 'fan / drum / convection curves: 0..100 %';
  const maxSec = roastLength(p);
  if (maxSec < 60 || maxSec > 3600) return 'drop.maxSec: 60..3600 s';
  return '';
}

/** Sorts points by time and keeps values in range (for editors). */
export function normalizeCurve(points: CurvePoint[], min: number, max: number): CurvePoint[] {
  return points
    .map(([t, v]) => [Math.max(0, Math.min(3600, t)), Math.max(min, Math.min(max, v))] as CurvePoint)
    .sort((a, b) => a[0] - b[0]);
}

export const toFahrenheit = (c: number) => (c * 9) / 5 + 32;
export const formatTemp = (c: number | undefined, fahrenheit = false, decimals = 0) =>
  c === undefined ? '--' : `${(fahrenheit ? toFahrenheit(c) : c).toFixed(decimals)}°`;
export const formatClock = (sec: number) => {
  const s = Math.max(0, Math.floor(sec));
  return `${Math.floor(s / 60)}:${String(s % 60).padStart(2, '0')}`;
};
