import { useState } from 'preact/hooks';
import { Download, Info, RefreshCw, RotateCw, Save, Trash2, Upload } from 'lucide-preact';
import { postJson } from '../api.js';
import { importText, uptimeText } from '../format.js';
import { ErrorText, Notice } from '../ui.jsx';
import { formatNumber, t } from '../i18n.js';

const kb = (b) => `${Math.round(b / 1024)} kB`;

/** Formularz z jednym działaniem: run() zwraca tekst sukcesu albo rzuca Error. */
function useAction() {
  const [state, setState] = useState({ busy: false, error: '', done: '' });
  async function run(fn) {
    setState({ busy: true, error: '', done: '' });
    try {
      setState({ busy: false, error: '', done: await fn() });
    } catch (err) {
      setState({ busy: false, error: err.message, done: '' });
    }
  }
  const messages = (
    <>
      {state.error && <ErrorText alert>{state.error}</ErrorText>}
      {state.done && <Notice>{state.done}</Notice>}
    </>
  );
  return [state, run, messages];
}

function PanelPassword({ reloadStatus }) {
  const [pw, setPw] = useState('');
  const [pw2, setPw2] = useState('');
  const [state, run, messages] = useAction();

  const submit = (e) => {
    e.preventDefault();
    run(async () => {
      if (pw !== pw2) throw new Error(t('system.pwMismatch'));
      await postJson('/api/system/password', { password: pw });
      setPw('');
      setPw2('');
      reloadStatus();
      return t('system.pwSaved');
    });
  };

  return (
    <form class="panel-form" onSubmit={submit} noValidate>
      <h2>{t('system.pwTitle')}</h2>
      <p class="lead-text">{t('system.pwLead')}</p>
      <label>
        <span>{t('system.pwNew')}</span>
        <input type="password" value={pw} onInput={(e) => setPw(e.currentTarget.value)} autocomplete="new-password" />
        <small>{t('system.pwNewHint')}</small>
      </label>
      <label>
        <span>{t('system.pwRepeat')}</span>
        <input type="password" value={pw2} onInput={(e) => setPw2(e.currentTarget.value)} autocomplete="new-password" />
      </label>
      {messages}
      <div class="form-actions">
        <button type="submit" disabled={state.busy}>
          <Save />
          {t('system.pwSave')}
        </button>
      </div>
    </form>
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

function Buzzer({ status, reloadStatus }) {
  const [state, run, messages] = useAction();
  const on = !!(status && status.buzzer);

  const toggle = (e) => {
    const enabled = e.currentTarget.checked;
    run(async () => {
      await postJson('/api/system/buzzer', { enabled });
      reloadStatus();
      return t(enabled ? 'system.buzzerOn' : 'system.buzzerOff');
    });
  };

  return (
    <div class="panel-form">
      <h2>{t('system.buzzerTitle')}</h2>
      <p class="lead-text">{t('system.buzzerLead')}</p>
      <label class="check">
        <input type="checkbox" checked={on} onChange={toggle} disabled={!status || state.busy} />
        <span>{t('system.buzzerLabel')}</span>
      </label>
      {messages}
    </div>
  );
}

/** Wysyła plik na /update (ota: web_server). XHR, bo fetch nie raportuje postępu wysyłania. */
function sendFirmware(file, onProgress) {
  return new Promise((resolve, reject) => {
    const xhr = new XMLHttpRequest();
    xhr.open('POST', '/update');
    xhr.upload.onprogress = (e) => e.lengthComputable && onProgress(Math.round((e.loaded / e.total) * 100));
    xhr.onload = () => (xhr.status >= 200 && xhr.status < 300 ? resolve() : reject(new Error(t('system.fwFail', { status: xhr.status }))));
    xhr.onerror = () => reject(new Error(t('api.noConnection')));
    const form = new FormData();
    form.append('update', file, file.name);
    xhr.send(form);
  });
}

/** Sprawdzanie i instalacja najnowszej wersji z wmbox.eu (firmware pobiera ją sam) oraz tryb automatyczny. */
function OnlineUpdate({ status, reloadStatus }) {
  const [state, run, messages] = useAction();
  const u = status && status.update;
  if (!u || !u.supported) return null;
  const installing = u.state === 'installing';
  const noPassword = !status.password_set;  // firmware nie instaluje bez hasła panelu
  const known = u.state === 'available' || u.state === 'up_to_date';

  const check = () =>
    run(async () => {
      await postJson('/api/system/update/check');
      // wynik sprawdzenia manifestu pojawia się w statusie po chwili
      setTimeout(reloadStatus, 2000);
      setTimeout(reloadStatus, 6000);
      return t('update.checked');
    });

  const install = () => {
    if (!confirm(t('update.installAsk', { version: u.latest }))) return;
    run(async () => {
      await postJson('/api/system/update/install');
      reloadStatus();
      return t('update.installStarted');
    });
  };

  const toggleAuto = (e) => {
    const enabled = e.currentTarget.checked;
    run(async () => {
      await postJson('/api/system/update/auto', { enabled });
      reloadStatus();
      return t(enabled ? 'update.autoOn' : 'update.autoOff');
    });
  };

  return (
    <div class="panel-form">
      <h2>{t('update.title')}</h2>
      <p class="lead-text">{t('update.lead')}</p>
      <dl class="facts">
        <dt>{t('update.current')}</dt>
        <dd>{u.current}</dd>
        <dt>{t('update.latest')}</dt>
        <dd>{u.latest || '—'}</dd>
      </dl>
      {installing ? (
        <Notice icon={Info}>{t('update.installing')}</Notice>
      ) : u.state === 'available' ? (
        <Notice icon={Info}>{t('update.available', { version: u.latest })}</Notice>
      ) : u.state === 'up_to_date' ? (
        <Notice>{t('update.upToDate')}</Notice>
      ) : (
        <p class="muted">{t('update.unknown')}</p>
      )}
      {u.state === 'available' && u.release_url && (
        <p>
          <a href={u.release_url} target="_blank" rel="noopener noreferrer">
            {t('update.releaseNotes')}
          </a>
        </p>
      )}
      {noPassword && <Notice icon={Info}>{t('fw.updNeedPw')}</Notice>}
      <label class="check">
        <input type="checkbox" checked={!!u.auto} onChange={toggleAuto} disabled={state.busy || installing || (noPassword && !u.auto)} />
        <span>{t('update.auto')}</span>
        <small>{t('update.autoHint')}</small>
      </label>
      {messages}
      <div class="form-actions">
        <button type="button" class="quiet" onClick={check} disabled={state.busy || installing}>
          <RefreshCw />
          {t('update.check')}
        </button>
        {u.state === 'available' && (
          <button type="button" onClick={install} disabled={state.busy || noPassword}>
            <Download />
            {t('update.install')}
          </button>
        )}
      </div>
    </div>
  );
}

function FirmwareUpdate({ status }) {
  const noPassword = !!status && !status.password_set;  // firmware odrzuca /update bez hasła panelu
  const [file, setFile] = useState(null);
  const [pct, setPct] = useState(null);
  const [state, run, messages] = useAction();

  const submit = (e) => {
    e.preventDefault();
    if (!file) return;
    if (!/\.bin$/i.test(file.name)) {
      run(async () => {
        throw new Error(t('system.fwBadFile'));
      });
      return;
    }
    if (!confirm(t('system.fwAsk'))) return;
    run(async () => {
      setPct(0);
      try {
        await sendFirmware(file, setPct);
      } finally {
        setPct(null);
      }
      return t('system.fwDone');
    });
  };

  return (
    <form class="panel-form" onSubmit={submit} noValidate>
      <h2>{t('system.fwTitle')}</h2>
      <p class="lead-text">{t('system.fwLead')}</p>
      <label>
        <span>{t('system.fwFile')}</span>
        <input type="file" accept=".bin" onChange={(e) => setFile(e.currentTarget.files[0] || null)} disabled={state.busy || noPassword} />
      </label>
      {noPassword && <Notice icon={Info}>{t('fw.otaNeedPw')}</Notice>}
      {pct !== null && <progress max="100" value={pct} aria-label={t('system.fwProgress', { pct })} />}
      {messages}
      <div class="form-actions">
        <button type="submit" disabled={state.busy || !file || noPassword}>
          <Upload />
          {t('system.fwUpload')}
        </button>
      </div>
    </form>
  );
}

function Maintenance() {
  const [state, run, messages] = useAction();

  const restart = () => {
    if (!confirm(t('system.restartAsk'))) return;
    run(async () => {
      await postJson('/api/system/restart');
      return t('system.restartDone');
    });
  };

  const reset = () => {
    if (!confirm(t('system.resetAsk1'))) return;
    if (!confirm(t('system.resetAsk2'))) return;
    run(async () => {
      await postJson('/api/system/factory-reset', { confirm: 'USUN' });
      return t('system.resetDone');
    });
  };

  return (
    <div class="panel-form">
      <h2>{t('system.maintTitle')}</h2>
      <p class="lead-text">{t('system.maintLead')}</p>
      {messages}
      <div class="form-actions">
        <button type="button" class="quiet" onClick={restart} disabled={state.busy}>
          <RotateCw />
          {t('system.restart')}
        </button>
        <button type="button" class="quiet danger" onClick={reset} disabled={state.busy}>
          <Trash2 />
          {t('system.reset')}
        </button>
      </div>
    </div>
  );
}

export function System({ status, reloadStatus }) {
  return (
    <>
      <section>
        <h1>{t('system.title')}</h1>
        {status ? (
          <dl class="facts">
            <dt>{t('system.version')}</dt>
            <dd>{status.version}</dd>
            <dt>{t('system.uptime')}</dt>
            <dd>{uptimeText(status.uptime_s)}</dd>
            <dt>{t('system.freeMem')}</dt>
            <dd>{t('system.freeMemValue', { free: kb(status.heap_free), min: kb(status.heap_min) })}</dd>
            <dt>{t('system.frames')}</dt>
            <dd>{formatNumber(status.frames)}</dd>
            <dt>{t('system.meters')}</dt>
            <dd>{t('system.metersValue', { n: status.meters, max: status.max_meters })}</dd>
          </dl>
        ) : (
          <p class="muted">{t('common.loading')}</p>
        )}
        {status && importText(status.history_import) && (
          <Notice icon={Info} class="history-import">
            {importText(status.history_import)}
          </Notice>
        )}
      </section>
      <section>
        <PanelPassword reloadStatus={reloadStatus} />
      </section>
      <section>
        <ApPassword />
      </section>
      <section>
        <Buzzer status={status} reloadStatus={reloadStatus} />
      </section>
      <section>
        <OnlineUpdate status={status} reloadStatus={reloadStatus} />
      </section>
      <section>
        <FirmwareUpdate status={status} />
      </section>
      <section>
        <Maintenance />
      </section>
    </>
  );
}
