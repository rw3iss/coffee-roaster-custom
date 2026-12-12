import { useEffect, useState } from 'preact/hooks';
import { formatClock, formatTemp, setpointAt, type BeanMode, type ControlCommand, type Profile, type RoastLog } from '@roaster/sdk';
import { CurveChart } from '../components/CurveChart';
import { connection, useConnection } from '../state';

const PRIMARY: Record<string, { label: string; cmd?: ControlCommand['cmd'] }> = {
  idle: { label: 'Preheat', cmd: 'preheat' },
  done: { label: 'Preheat', cmd: 'preheat' },
  preheat: { label: 'Charge', cmd: 'charge' },
  ready: { label: 'Charge', cmd: 'charge' },
  roasting: { label: 'Drop', cmd: 'drop' },
  fault: { label: 'Reset', cmd: 'reset' },
  dropping: { label: 'Dropping' },
  cooling: { label: 'Cooling' },
  manual: { label: 'Manual' },
};

const BEAN_MODES: Record<BeanMode, string> = { average: 'average', bean1: 'bean 1', bean2: 'bean 2' };

export function Dashboard() {
  const conn = useConnection();
  const s = conn.status;
  const [profile, setProfile] = useState<Profile>();
  const [log, setLog] = useState<RoastLog>();
  const [error, setError] = useState('');

  useEffect(() => {
    void conn.client?.getProfile().then(setProfile);
  }, [s?.profile]);
  useEffect(() => {
    const t = setInterval(() => void conn.client?.currentLog().then(setLog).catch(() => {}), 2000);
    return () => clearInterval(t);
  }, [conn.client]);

  if (!s) return <p class="muted">Waiting for status…</p>;
  const send = (c: ControlCommand) => connection.client?.control(c).then(() => setError('')).catch((e) => setError(e.message));
  const primary = PRIMARY[s.phase];
  const twoBeans = s.beanProbes === 2;
  const column = (i: number): [number, number][] =>
    log?.samples.filter((r) => r[i]).map((r) => [r[0], r[i] as number]) ?? [];
  const chargeAt = log && log.chargeAt >= 0 ? log.chargeAt : (log?.samples.length ?? 0);
  const maxT = Math.max(log?.samples.length ?? 0, chargeAt + (profile?.drop?.maxSec ?? 900) + 60);
  const plan: [number, number][] = profile
    ? Array.from({ length: 120 }, (_, i) => {
        const t = (maxT * i) / 119;
        return [t, t < chargeAt ? (profile.preheat?.temp ?? 200) : setpointAt(profile, t - chargeAt)];
      })
    : [];

  return (
    <section class="dashboard">
      <header class="row">
        <span class={`phase phase-${s.phase}`}>{s.phase}</span>
        <span class="muted grow">{profile?.name}</span>
        <span class="clock">{formatClock(s.roastSec || s.phaseSec)}</span>
      </header>
      {(s.fault || s.notice) && <p class={s.fault ? 'banner fault' : 'banner'}>{s.fault ? `Fault: ${s.fault}` : s.notice}</p>}
      <div class="readings">
        <Reading label={twoBeans ? `Bean (${BEAN_MODES[s.beanMode ?? 'average']})` : 'Bean'} value={formatTemp(s.bt)} class="bt" />
        {twoBeans && <Reading label="Bean 1" value={formatTemp(s.bean1)} class={s.beanSplit ? 'b1 split' : 'b1'} />}
        {twoBeans && <Reading label="Bean 2" value={formatTemp(s.bean2)} class={s.beanSplit ? 'b2 split' : 'b2'} />}
        <Reading label="Env" value={formatTemp(s.et)} class="et" />
        <Reading label="Target" value={formatTemp(s.sp)} class="sp" />
        <Reading label="RoR" value={`${s.ror.toFixed(1)}/min`} />
        <Reading label="Heat" value={`${Math.round(s.out.heat)}%${s.amps !== undefined ? ` · ${s.amps.toFixed(1)} A` : ''}`} class="heat" />
      </div>
      <CurveChart
        maxT={maxT}
        series={[
          { className: 'sp', points: plan },
          ...(twoBeans ? [{ className: 'b1', points: column(6) }, { className: 'b2', points: column(7) }] : []),
          { className: 'et', points: column(2) },
          { className: 'bt', points: column(1) },
        ]}
      />
      <div class="chips">
        <Chip on={s.out.drum > 0}>Drum {s.out.drum}%</Chip>
        <Chip on={s.out.fan > 0}>Fan {s.out.fan}%</Chip>
        <Chip on={s.out.convection > 0}>Convection {s.out.convection}%</Chip>
        <Chip on={s.out.coolMotor > 0 || s.out.coolFan > 0}>Cooling</Chip>
        <Chip on={s.out.eject}>Eject</Chip>
        <Chip on={s.out.light > 0}>Light</Chip>
      </div>
      <div class="row actions">
        <button class="primary" disabled={!primary?.cmd} onClick={() => primary?.cmd && send({ cmd: primary.cmd } as ControlCommand)}>
          {primary?.label}
        </button>
        <button disabled={s.phase !== 'roasting'} onClick={() => send({ cmd: 'mark', event: 'first_crack' })}>First crack</button>
        <button onClick={() => send({ cmd: 'adjust', value: -1 })}>−1°</button>
        <button onClick={() => send({ cmd: 'adjust', value: 1 })}>+1°</button>
        <button class="danger" onClick={() => send({ cmd: s.alarm ? 'silence' : 'stop' })}>{s.alarm ? 'Silence' : 'Stop'}</button>
      </div>
      {error && <p class="banner fault">{error}</p>}
      <details class="settings">
        <summary>Settings</summary>
        <label class="row">
          BT from
          <select
            value={s.beanMode ?? 'average'}
            disabled={!twoBeans}
            onChange={(e) =>
              connection.client
                ?.saveSettings({ beanMode: e.currentTarget.value as BeanMode })
                .then(() => setError(''))
                .catch((err) => setError(err.message))
            }
          >
            {Object.entries(BEAN_MODES).map(([v, label]) => (
              <option key={v} value={v}>{label}</option>
            ))}
          </select>
          {!twoBeans && <span class="muted">(needs two bean probes: set beanProbes to 2)</span>}
        </label>
      </details>
    </section>
  );
}

function Reading(props: { label: string; value: string; class?: string }) {
  return (
    <div class={`reading ${props.class ?? ''}`}>
      <span class="muted">{props.label}</span>
      <strong>{props.value}</strong>
    </div>
  );
}

function Chip(props: { on: boolean; children: preact.ComponentChildren }) {
  return <span class={props.on ? 'chip on' : 'chip'}>{props.children}</span>;
}
