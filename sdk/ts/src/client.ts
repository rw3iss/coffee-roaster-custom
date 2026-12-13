// RoasterClient: requests with replies, status events, typed helpers. Works over any Transport.
import { CLIP_CHUNK_BYTES, checkWav, toBase64 } from './sound';
import type { Transport } from './transports/transport';
import type {
  ControlCommand,
  Hello,
  Profile,
  ProfileInfo,
  Response,
  RoastLog,
  Settings,
  SettingsPatch,
  SoundClip,
  SoundEventName,
  Status,
} from './types';

export class RoasterError extends Error {}

type Listener<T> = (v: T) => void;

export class RoasterClient {
  private nextId = 1;
  private pending = new Map<number, { resolve: (r: Response) => void; timer: ReturnType<typeof setTimeout> }>();
  private statusListeners = new Set<Listener<Status>>();
  private closeListeners = new Set<() => void>();
  status?: Status;
  hello?: Hello;

  constructor(
    readonly transport: Transport,
    private readonly timeoutMs = 4000,
  ) {
    transport.onLine((line) => this.onLine(line));
    transport.onClose(() => {
      for (const { resolve, timer } of this.pending.values()) {
        clearTimeout(timer);
        resolve({ ok: false, error: 'disconnected' });
      }
      this.pending.clear();
      this.closeListeners.forEach((cb) => cb());
    });
  }

  /** Connects, reads the device info and subscribes to status at `statusMs`. */
  async open(statusMs = 500) {
    await this.transport.connect();
    this.hello = await this.request<Hello>('hello');
    if (statusMs) await this.request('subscribe', { interval: statusMs });
    this.status = await this.request<Status>('status');
    this.statusListeners.forEach((cb) => cb(this.status!));
    return this.hello;
  }

  close() {
    return this.transport.disconnect();
  }

  onStatus(cb: Listener<Status>) {
    this.statusListeners.add(cb);
    return () => this.statusListeners.delete(cb);
  }
  onClose(cb: () => void) {
    this.closeListeners.add(cb);
    return () => this.closeListeners.delete(cb);
  }

  /** Sends a command; resolves with `data`, rejects with the roaster's reason. */
  async request<T = void>(cmd: string, args: Record<string, unknown> = {}): Promise<T> {
    const id = this.nextId++;
    const res = await new Promise<Response>((resolve) => {
      const timer = setTimeout(() => {
        this.pending.delete(id);
        resolve({ ok: false, error: 'no answer' });
      }, this.timeoutMs);
      this.pending.set(id, { resolve, timer });
      this.transport.send(JSON.stringify({ id, cmd, ...args })).catch((e) => resolve({ ok: false, error: String(e) }));
    });
    if (!res.ok) throw new RoasterError(res.error ?? 'failed');
    return res.data as T;
  }

  control(c: ControlCommand) {
    const { cmd, ...args } = c;
    return this.request(cmd, args);
  }

  listProfiles() {
    return this.request<{ profiles: ProfileInfo[]; active: string }>('profile.list');
  }
  getProfile(profileId?: string) {
    return this.request<Profile>('profile.get', profileId ? { profileId } : {});
  }
  saveProfile(profile: Profile) {
    return this.request('profile.put', { profile });
  }
  deleteProfile(profileId: string) {
    return this.request('profile.delete', { profileId });
  }
  selectProfile(profileId: string) {
    return this.request('profile.select', { profileId });
  }
  getSettings() {
    return this.request<Settings>('settings.get');
  }
  saveSettings(settings: SettingsPatch) {
    return this.request('settings.put', { settings });
  }
  /** Stopped / e-stop -> roasting (within settings.resumeLimitSec). */
  resume() {
    return this.request('resume');
  }
  /** Preheat / roast: heater by hand (`true`, then `control({cmd: 'heat', value})`) or back to the PID (`false`). */
  setHeatMode(manual: boolean) {
    return this.request('heat_mode', { value: manual });
  }
  /** Drop every live override (heat mode, fan, drum, ...): the profile drives again. */
  followProfile() {
    return this.request('follow');
  }
  /** Emergency stop: every output off. */
  estop() {
    return this.request('estop');
  }

  listSounds() {
    return this.request<SoundClip[]>('sound.list');
  }
  deleteSound(event: SoundEventName) {
    return this.request('sound.delete', { event });
  }
  /** Plays the event's clip (or tone) on the roaster's speaker. */
  testSound(event: SoundEventName) {
    return this.request('sound.test', { event });
  }
  /** Uploads a WAV clip (16-bit PCM mono, 8..22.05 kHz, max 256 KB) in 2 KB chunks. */
  async uploadSound(event: SoundEventName, wav: ArrayBuffer, onProgress?: (sent: number, total: number) => void) {
    const err = checkWav(wav);
    if (err) throw new RoasterError(err);
    const bytes = new Uint8Array(wav);
    for (let offset = 0; offset < bytes.length; offset += CLIP_CHUNK_BYTES) {
      const chunk = bytes.subarray(offset, offset + CLIP_CHUNK_BYTES);
      const final = offset + chunk.length >= bytes.length;
      await this.request('sound.put', { event, offset, data: toBase64(chunk), final });
      onProgress?.(offset + chunk.length, bytes.length);
    }
  }

  currentLog() {
    return this.request<RoastLog>('log.current');
  }
  listLogs() {
    return this.request<{ logs: string[] }>('log.list');
  }
  getLog(name: string) {
    return this.request<RoastLog>('log.get', { name });
  }

  private onLine(line: string) {
    if (!line.startsWith('{')) return;  // log text, Artisan replies
    let msg: { id?: number; event?: string; data?: unknown };
    try {
      msg = JSON.parse(line);
    } catch {
      return;
    }
    if (msg.event === 'status') {
      this.status = msg.data as Status;
      this.statusListeners.forEach((cb) => cb(this.status!));
      return;
    }
    if (msg.id !== undefined) {
      const p = this.pending.get(msg.id);
      if (!p) return;
      clearTimeout(p.timer);
      this.pending.delete(msg.id);
      p.resolve(msg as Response);
    }
  }
}
