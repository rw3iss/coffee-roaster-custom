// A connection that carries protocol lines. USB (Web Serial), Bluetooth (Web Bluetooth) and the simulator
// implement it; a native wrapper (Tauri) can add one for its own serial / BLE plugins.
export interface Transport {
  readonly kind: 'usb' | 'ble' | 'sim' | string;
  connect(): Promise<void>;
  disconnect(): Promise<void>;
  /** One JSON message (without the newline). */
  send(line: string): Promise<void>;
  onLine(cb: (line: string) => void): void;
  onClose(cb: () => void): void;
}

/** Splits a byte / text stream into lines. */
export class LineBuffer {
  private buf = '';
  constructor(private readonly emit: (line: string) => void) {}
  push(text: string) {
    this.buf += text;
    let nl: number;
    while ((nl = this.buf.indexOf('\n')) >= 0) {
      const line = this.buf.slice(0, nl).replace(/\r$/, '');
      this.buf = this.buf.slice(nl + 1);
      if (line) this.emit(line);
    }
  }
}
