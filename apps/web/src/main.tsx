import { render } from 'preact';
import { useState } from 'preact/hooks';
import { WebBluetoothTransport, WebSerialTransport } from '@roaster/sdk';
import { Dashboard } from './pages/Dashboard';
import { Profiles } from './pages/Profiles';
import { Settings } from './pages/Settings';
import { connection, useConnection } from './state';
import './styles/app.scss';

function App() {
  const conn = useConnection();
  const [page, setPage] = useState<'roast' | 'profiles' | 'settings'>('roast');

  if (!conn.client) {
    return (
      <main class="connect">
        <h1>Roaster</h1>
        <p class="muted">Connect to your roaster.</p>
        <div class="row">
          <button class="primary" disabled={!WebSerialTransport.supported()} onClick={() => connection.connect('usb')}>USB</button>
          <button disabled={!WebBluetoothTransport.supported()} onClick={() => connection.connect('ble')}>Bluetooth</button>
          <button onClick={() => connection.connect('ws')} title="The firmware running in sim/lvgl on this PC">PC simulator</button>
          <button onClick={() => connection.connect('sim')}>Demo (simulator)</button>
        </div>
        {!WebSerialTransport.supported() && <p class="muted">USB and Bluetooth need Chrome or Edge (or the desktop app).</p>}
        {conn.error && <p class="banner fault">{conn.error}</p>}
      </main>
    );
  }
  return (
    <main>
      <nav class="row">
        <button class={page === 'roast' ? 'tab on' : 'tab'} onClick={() => setPage('roast')}>Roast</button>
        <button class={page === 'profiles' ? 'tab on' : 'tab'} onClick={() => setPage('profiles')}>Profiles</button>
        <button class={page === 'settings' ? 'tab on' : 'tab'} onClick={() => setPage('settings')}>Settings</button>
        <span class="grow" />
        <span class="muted">
          {conn.hello?.name} · {conn.client.transport.kind} · fw {conn.hello?.firmware}
        </span>
        <button onClick={() => connection.disconnect()}>Disconnect</button>
      </nav>
      {page === 'roast' ? <Dashboard /> : page === 'profiles' ? <Profiles /> : <Settings />}
    </main>
  );
}

render(<App />, document.getElementById('root')!);
