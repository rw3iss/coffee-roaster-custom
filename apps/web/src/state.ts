// App-wide connection state: one RoasterClient at a time, its status and device info.
import { useEffect, useState } from 'preact/hooks';
import {
  RoasterClient,
  SimTransport,
  WebBluetoothTransport,
  WebSerialTransport,
  WebSocketTransport,
  normalizeSettings,
  type Hello,
  type Settings,
  type SettingsPatch,
  type Status,
  type Transport,
} from '@roaster/sdk';

type Listener = () => void;

class Connection {
  client?: RoasterClient;
  hello?: Hello;
  status?: Status;
  settings?: Settings;
  error = '';
  private listeners = new Set<Listener>();

  async connect(kind: 'usb' | 'ble' | 'ws' | 'sim') {
    const transport: Transport =
      kind === 'usb'
        ? new WebSerialTransport()
        : kind === 'ble'
          ? new WebBluetoothTransport()
          : kind === 'ws'
            ? new WebSocketTransport()
            : new SimTransport();
    const client = new RoasterClient(transport);
    try {
      this.error = '';
      client.onStatus((s) => {
        this.status = s;
        this.emit();
      });
      client.onClose(() => {
        this.client = undefined;
        this.status = undefined;
        this.emit();
      });
      this.hello = await client.open(500);
      this.client = client;
      this.settings = normalizeSettings(await client.getSettings());
    } catch (e) {
      this.error = e instanceof Error ? e.message : String(e);
    }
    this.emit();
  }

  /** settings.put, then re-reads the settings (throws the roaster's reason). */
  async saveSettings(patch: SettingsPatch) {
    if (!this.client) return;
    await this.client.saveSettings(patch);
    this.settings = normalizeSettings(await this.client.getSettings());
    this.emit();
  }

  async disconnect() {
    await this.client?.close();
    this.client = undefined;
    this.emit();
  }

  subscribe(l: Listener) {
    this.listeners.add(l);
    return () => this.listeners.delete(l);
  }
  private emit() {
    this.listeners.forEach((l) => l());
  }
}

export const connection = new Connection();

/** Re-renders the component on every connection / status change. */
export function useConnection() {
  const [, tick] = useState(0);
  useEffect(() => {
    const off = connection.subscribe(() => tick((n) => n + 1));
    return () => {
      off();
    };
  }, []);
  return connection;
}
