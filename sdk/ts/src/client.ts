// RoasterClient: requests with replies, status events, typed helpers. Works over any Transport.
import type { Transport } from './transports/transport';
import type {
  ControlCommand,
  Hello,
  Profile,
  ProfileInfo,
  Response,
  RoastLog,
  Settings,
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
  saveSettings(settings: Partial<Settings>) {
    return this.request('settings.put', { settings });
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
