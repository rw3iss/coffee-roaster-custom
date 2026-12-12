// A small SVG line chart: temperature series over time. The future profile editor builds on this
// (draggable points, see DESIGN.md).
export interface Series {
  points: [number, number][];  // [seconds, value]
  className: string;
}

interface Props {
  series: Series[];
  maxT: number;
  minV?: number;
  maxV?: number;
  height?: number;
}

export function CurveChart({ series, maxT, minV = 0, maxV = 250, height = 220 }: Props) {
  const w = 600;
  const x = (t: number) => (t / Math.max(1, maxT)) * w;
  const y = (v: number) => height - ((v - minV) / (maxV - minV)) * height;
  const minutes = Array.from({ length: Math.floor(maxT / 60) + 1 }, (_, i) => i * 60);
  return (
    <svg class="chart" viewBox={`0 0 ${w} ${height}`} preserveAspectRatio="none">
      {minutes.map((t) => (
        <line key={t} class="grid" x1={x(t)} x2={x(t)} y1={0} y2={height} />
      ))}
      {[50, 100, 150, 200].map((v) => (
        <line key={v} class="grid" x1={0} x2={w} y1={y(v)} y2={y(v)} />
      ))}
      {series.map((s) =>
        s.points.length ? (
          <polyline key={s.className} class={s.className} points={s.points.map(([t, v]) => `${x(t)},${y(v)}`).join(' ')} />
        ) : null,
      )}
    </svg>
  );
}
