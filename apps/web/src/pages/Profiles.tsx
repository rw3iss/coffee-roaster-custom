// Profile list + preview. The timeline editor (DESIGN.md) replaces the preview later.
import { useEffect, useState } from 'preact/hooks';
import { fanAt, roastLength, setpointAt, type Profile, type ProfileInfo } from '@roaster/sdk';
import { CurveChart } from '../components/CurveChart';
import { useConnection } from '../state';

export function Profiles() {
  const conn = useConnection();
  const [list, setList] = useState<ProfileInfo[]>([]);
  const [active, setActive] = useState('');
  const [shown, setShown] = useState<Profile>();
  const [error, setError] = useState('');

  const reload = () =>
    conn.client?.listProfiles().then(({ profiles, active }) => {
      setList(profiles);
      setActive(active);
    });
  useEffect(() => void reload(), [conn.client]);

  const show = (id: string) => conn.client?.getProfile(id).then(setShown);
  const use = async (id: string) => {
    try {
      await conn.client?.selectProfile(id);
      setError('');
      await reload();
    } catch (e) {
      setError((e as Error).message);
    }
  };

  const len = shown ? roastLength(shown) : 900;
  const sample = (f: (p: Profile, t: number) => number) =>
    shown ? Array.from({ length: 100 }, (_, i): [number, number] => [(len * i) / 99, f(shown, (len * i) / 99)]) : [];

  return (
    <section class="profiles">
      <ul class="list">
        {list.map((p) => (
          <li key={p.id} class={shown?.id === p.id ? 'selected' : ''} onClick={() => show(p.id)}>
            {p.id === active ? '● ' : ''}
            {p.name}
          </li>
        ))}
      </ul>
      <div class="detail">
        {shown ? (
          <>
            <h2>{shown.name}</h2>
            <p class="muted">{shown.notes}</p>
            <CurveChart maxT={len} series={[{ className: 'sp', points: sample(setpointAt) }, { className: 'fan', points: sample(fanAt) }]} />
            <p class="muted">
              Charge {shown.preheat?.temp ?? 200}° · drop {shown.drop?.temp ? `${shown.drop.temp}°` : 'by time'} · max{' '}
              {Math.round(len / 60)} min · {shown.temp.length} points
            </p>
            <button class="primary" disabled={shown.id === active} onClick={() => use(shown.id)}>
              {shown.id === active ? 'Active profile' : 'Use this profile'}
            </button>
            {error && <p class="banner fault">{error}</p>}
          </>
        ) : (
          <p class="muted">Pick a profile.</p>
        )}
      </div>
    </section>
  );
}
