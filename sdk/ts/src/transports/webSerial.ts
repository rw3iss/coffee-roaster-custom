// USB through Web Serial (Chrome / Edge, and Tauri's webview on Windows / Linux with the serial permission).
import { LineBuffer, type Transport } from './transport';

export class WebSerialTransport implements Transport {
  readonly kind = 'usb';
  private port?: SerialPort;
  private writer?: WritableStreamDefaultWriter<Uint8Array>;
  private reading = false;
  private lineCb: (line: string) => void = () => {};
  private closeCb: () => void = () => {};
  private readonly encoder = new TextEncoder();

  static supported() {
    return typeof navigator !== 'undefined' && 'serial' in navigator;
  }

  /** Asks the user to pick the roaster's port (needs a click). Pass a port to reuse one already granted. */
  async connect(port?: SerialPort) {
    this.port = port ?? (await navigator.serial.requestPort({ filters: [{ usbVendorId: 0x303a }] }));  // Espressif
    await this.port.open({ baudRate: 115200 });
    this.writer = this.port.writable!.getWriter();
    void this.readLoop();
  }

  async disconnect() {
    this.reading = false;
    try {
      this.writer?.releaseLock();
      await this.port?.close();
    } finally {
      this.closeCb();
    }
  }

  async send(line: string) {
    await this.writer?.write(this.encoder.encode(line + '\n'));
  }

  onLine(cb: (line: string) => void) {
    this.lineCb = cb;
  }
  onClose(cb: () => void) {
    this.closeCb = cb;
  }

  private async readLoop() {
    const decoder = new TextDecoder();
    const lines = new LineBuffer((l) => this.lineCb(l));
    this.reading = true;
    while (this.reading && this.port?.readable) {
      const reader = this.port.readable.getReader();
      try {
        for (;;) {
          const { value, done } = await reader.read();
          if (done) break;
          if (value) lines.push(decoder.decode(value, { stream: true }));
        }
      } catch {
        break;  // unplugged
      } finally {
        reader.releaseLock();
      }
    }
    if (this.reading) this.closeCb();
  }
}
