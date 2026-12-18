// A WebSocket that carries the protocol lines, one text message per line. The PC simulator (sim/lvgl) serves
// ws://127.0.0.1:8765, so the apps can talk to the real firmware running on a virtual board.
import { LineBuffer, type Transport } from './transport';

export const SIM_WS_URL = 'ws://127.0.0.1:8765';

export class WebSocketTransport implements Transport {
  readonly kind = 'ws';
  private ws?: WebSocket;
  private lineCb: (line: string) => void = () => {};
  private closeCb: () => void = () => {};

  constructor(readonly url: string = SIM_WS_URL) {}

  static supported() {
    return typeof WebSocket !== 'undefined';
  }

  connect() {
    return new Promise<void>((resolve, reject) => {
      const ws = new WebSocket(this.url);
      const lines = new LineBuffer((l) => this.lineCb(l));
      let open = false;
      ws.onopen = () => {
        open = true;
        this.ws = ws;
        resolve();
      };
      ws.onmessage = (e) => lines.push(String(e.data) + '\n');
      ws.onerror = () => {
        if (!open) reject(new Error(`no simulator at ${this.url} (start it: cd sim/lvgl && pio run -t exec)`));
      };
      ws.onclose = () => {
        if (open) this.closeCb();
      };
    });
  }

  async disconnect() {
    this.ws?.close();
    this.ws = undefined;
  }

  async send(line: string) {
    if (!this.ws || this.ws.readyState !== WebSocket.OPEN) throw new Error('not connected');
    this.ws.send(line);
  }

  onLine(cb: (line: string) => void) {
    this.lineCb = cb;
  }
  onClose(cb: () => void) {
    this.closeCb = cb;
  }
}
