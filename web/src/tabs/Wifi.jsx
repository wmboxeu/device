import { useEffect, useState } from 'preact/hooks';
import { LockOpen, RefreshCw, Save, Wifi as WifiIcon, WifiHigh, WifiLow, WifiOff, WifiZero } from 'lucide-preact';
import { postJson } from '../api.js';
import { useAction } from '../useAction.jsx';
import { usePoll } from '../usePoll.js';
import { ErrorText, Notice } from '../ui.jsx';
import { t } from '../i18n.js';

function signal(rssi) {
  if (rssi >= -60) return t('wifi.strong');
  if (rssi >= -72) return t('wifi.good');
  if (rssi >= -82) return t('wifi.weak');
  return t('wifi.veryWeak');
}

/** Piktogram siły sygnału: wyraźne łuki na tle bladego pełnego wachlarza, jak kreski zasięgu w telefonie. */
function SignalIcon({ rssi }) {
  let Level = WifiZero;
  if (rssi >= -60) Level = WifiIcon;
  else if (rssi >= -72) Level = WifiHigh;
  else if (rssi >= -82) Level = WifiLow;
  return (
    <span class="sig">
      <WifiIcon class="sig-all" />
      <Level />
    </span>
  );
}

function State({ w }) {
  return (
    <dl class="facts">
      <dt>{t('wifi.network')}</dt>
      <dd>
        {w.connected ? (
          w.ssid
        ) : (
          <span class="with-icon">
            <WifiOff />
            {t('wifi.noConn')}
          </span>
        )}
      </dd>
      {w.connected && (
        <>
          <dt>{t('wifi.ip')}</dt>
          <dd class="mono">{w.ip || t('common.none')}</dd>
          <dt>{t('wifi.signal')}</dt>
          <dd class="with-icon">
            <SignalIcon rssi={w.rssi} />
            {signal(w.rssi)} ({w.rssi} dBm)
          </dd>
        </>
      )}
      <dt>{t('wifi.ap')}</dt>
      <dd>{w.ap_active ? t(w.ap_password_set ? 'wifi.apOnPw' : 'wifi.apOnOpen') : t('wifi.apOff')}</dd>
    </dl>
  );
}

function ApPassword() {
  const [pw, setPw] = useState('');
  const [state, run, messages] = useAction();

  const submit = (e) => {
    e.preventDefault();
    run(async () => {
      await postJson('/api/system/ap-password', { password: pw });
      setPw('');
      return t(pw ? 'system.apSavedPw' : 'system.apSavedOpen');
    });
  };

  return (
    <form class="panel-form" onSubmit={submit} noValidate>
      <h2>{t('system.apTitle')}</h2>
      <p class="lead-text">{t('system.apLead')}</p>
      <label>
        <span>{t('system.apLabel')}</span>
        <input type="password" value={pw} onInput={(e) => setPw(e.currentTarget.value)} autocomplete="new-password" />
        <small>{t('system.apHint')}</small>
      </label>
      {messages}
      <div class="form-actions">
        <button type="submit" disabled={state.busy}>
          <Save />
          {t('system.apSave')}
        </button>
      </div>
    </form>
  );
}

export function Wifi() {
  const [scanning, setScanning] = useState(false);
  const [scanSending, setScanSending] = useState(false);
  const [scanError, setScanError] = useState('');
  const wifi = usePoll('/api/wifi', scanning ? 1000 : 10000);
  const [ssid, setSsid] = useState('');
  const [password, setPassword] = useState('');
  const [error, setError] = useState('');
  const [saved, setSaved] = useState('');
  const [busy, setBusy] = useState(false);

  async function submit(e) {
    e.preventDefault();
    setBusy(true);
    setError('');
    setSaved('');
    try {
      await postJson('/api/wifi', { ssid: ssid.trim(), password });
      setSaved(ssid.trim());
      setPassword('');
    } catch (err) {
      setError(err.message);
    } finally {
      setBusy(false);
    }
  }

  const w = wifi.data;
  // o końcu skanowania mówi urządzenie
  useEffect(() => {
    if (w) setScanning(!!w.scanning);
  }, [w]);

  async function scan() {
    setScanSending(true);
    setScanError('');
    try {
      await postJson('/api/wifi/scan');
      await wifi.reload();
    } catch (err) {
      setScanError(err.message);
    } finally {
      setScanSending(false);
    }
  }

  return (
    <>
      <section>
        <h1>{t('wifi.title')}</h1>
        {w ? <State w={w} /> : <p class="muted">{wifi.error || t('common.loading')}</p>}
      </section>
      <section>
        <h2>{t('wifi.change')}</h2>
        {w && w.networks.length > 0 ? (
          <>
            <p class="lead-text">{t('wifi.scanLead')}</p>
            <ul class="networks">
              {w.networks.map((n) => (
                <li key={n.ssid}>
                  <button type="button" class="network" aria-pressed={n.ssid === ssid} onClick={() => setSsid(n.ssid)}>
                    <span class="net-name">
                      <SignalIcon rssi={n.rssi} />
                      {n.ssid}
                    </span>
                    <span class="net-meta">
                      {!n.secure && <LockOpen />}
                      {n.secure ? signal(n.rssi) : `${signal(n.rssi)}, ${t('wifi.noPassword')}`}
                    </span>
                  </button>
                </li>
              ))}
            </ul>
          </>
        ) : (
          w && <p class="lead-text">{t('wifi.noScan')}</p>
        )}
        {scanError && <ErrorText alert>{scanError}</ErrorText>}
        {w && (
          <div class="form-actions scan-actions">
            <button type="button" class="quiet" onClick={scan} disabled={scanning || scanSending}>
              <RefreshCw />
              {t(scanning || scanSending ? 'wifi.scanning' : 'wifi.scan')}
            </button>
          </div>
        )}
        <form class="panel-form" onSubmit={submit} noValidate>
          <label>
            <span>{t('wifi.ssid')}</span>
            <input value={ssid} onInput={(e) => setSsid(e.currentTarget.value)} maxLength={32} autocomplete="off"
              autocapitalize="off" spellcheck={false} />
          </label>
          <label>
            <span>{t('wifi.password')}</span>
            <input type="password" value={password} onInput={(e) => setPassword(e.currentTarget.value)}
              autocomplete="new-password" />
            <small>{t('wifi.passwordHint')}</small>
          </label>
          {error && <ErrorText alert>{error}</ErrorText>}
          {saved && (
            <Notice>{t('wifi.savedMsg', { ssid: saved })}</Notice>
          )}
          <div class="form-actions">
            <button type="submit" disabled={busy}>
              <Save />
              {t('wifi.submit')}
            </button>
          </div>
        </form>
      </section>
      <section>
        <ApPassword />
      </section>
    </>
  );
}
