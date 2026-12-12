// Bluetooth LE through Web Bluetooth (Chrome / Edge on desktop and Android).
import { LineBuffer, type Transport } from './transport';

export const BLE_SERVICE = '6e2d0001-5c1a-4c8e-9a39-7f3b1e5a0c11';
export const BLE_RX = '6e2d0002-5c1a-4c8e-9a39-7f3b1e5a0c11';
export const BLE_TX = '6e2d0003-5c1a-4c8e-9a39-7f3b1e5a0c11';
const CHUNK = 180;

export class WebBluetoothTransport implements Transport {
  readonly kind = 'ble';
  private device?: BluetoothDevice;
  private rx?: BluetoothRemoteGATTCharacteristic;
  private lineCb: (line: string) => void = () => {};
  private closeCb: () => void = () => {};
  private readonly encoder = new TextEncoder();
  private queue: Promise<void> = Promise.resolve();

  static supported() {
    return typeof navigator !== 'undefined' && 'bluetooth' in navigator;
  }

  async connect() {
    this.device = await navigator.bluetooth.requestDevice({ filters: [{ services: [BLE_SERVICE] }] });
    this.device.addEventListener('gattserverdisconnected', () => this.closeCb());
    const server = await this.device.gatt!.connect();
    const svc = await server.getPrimaryService(BLE_SERVICE);
    this.rx = await svc.getCharacteristic(BLE_RX);
    const tx = await svc.getCharacteristic(BLE_TX);
    const decoder = new TextDecoder();
    const lines = new LineBuffer((l) => this.lineCb(l));
    tx.addEventListener('characteristicvaluechanged', (e) => {
      const v = (e.target as BluetoothRemoteGATTCharacteristic).value!;
      lines.push(decoder.decode(v, { stream: true }));
    });
    await tx.startNotifications();
  }

  async disconnect() {
    this.device?.gatt?.disconnect();
  }

  /** Writes are queued: GATT allows one operation at a time. */
  send(line: string) {
    const bytes = this.encoder.encode(line + '\n');
    this.queue = this.queue.then(async () => {
      for (let i = 0; i < bytes.length; i += CHUNK) await this.rx!.writeValueWithResponse(bytes.slice(i, i + CHUNK));
    });
    return this.queue;
  }

  onLine(cb: (line: string) => void) {
    this.lineCb = cb;
  }
  onClose(cb: () => void) {
    this.closeCb = cb;
  }
}
