import { useEffect, useState } from 'preact/hooks';
import { Save, X } from 'lucide-preact';
import { postJson } from '../api.js';
import { fieldValueText, selectionSummary } from '../integrations.js';
import {
  blynkFormView,
  blynkSavePayload,
  blynkStatusText,
  msgsText,
  overFree,
  streamError,
  streamKey,
  streamsList,
  streamsPayload,
  suggestStream,
} from '../blynk.js';
import { ErrorText, FormMessages as Messages, MediaIcon, breakable } from '../ui.jsx';
import { mediaInfo } from '../format.js';
import { t } from '../i18n.js';

// odstęp wpisany w formularzu, jeśli firmware by go przyjął; inaczej zapisany
function intervalOf(form, blynk) {
  const v = String(form.interval).trim();
  return /^\d{1,4}$/.test(v) && Number(v) >= 30 && Number(v) <= 3600 ? Number(v) : blynk.interval_s;
}

export function BlynkSettings({ blynk, onSaved }) {
  const [edits, setEdits] = useState({});  // tylko pola zmienione przez użytkownika od ostatniego zapisu
  const [cleared, setCleared] = useState(false);
  const [state, setState] = useState({ busy: false, error: '', done: '' });
  const form = blynkFormView(blynk, edits);
  const set = (key) => (e) => {
    const t = e.currentTarget;
    const value = t.type === 'checkbox' ? t.checked : t.value;
    setEdits((x) => ({ ...x, [key]: value }));
    if (key === 'token' && value) setCleared(false);  // nowy token zamiast usunięcia
  };

  async function submit(e) {
    e.preventDefault();
    setState({ busy: true, error: '', done: '' });
    try {
      await postJson('/api/integrations/blynk', blynkSavePayload(form, cleared));
      await onSaved();  // stan z urządzenia, zanim formularz przestanie pokazywać zmiany
      setEdits({});
      setCleared(false);
      setState({ busy: false, error: '', done: t(form.enabled ? 'blynk.savedOn' : 'blynk.savedOff') });
    } catch (err) {
      setState({ busy: false, error: err.message, done: '' });
    }
  }

  const tokenSet = blynk.token_set && !cleared;
  const interval = intervalOf(form, blynk);
  return (
    <form class="panel-form" onSubmit={submit} noValidate>
      <div class="ha-head">
        <h2>{t('blynk.title')}</h2>
        <p class="ha-status">
          <span class={`dot st-ha-${blynk.status}`} aria-hidden="true" />
          {blynkStatusText(blynk)}
        </p>
      </div>
      {blynk.diag && <p class="hint">{t('blynk.diag', { diag: blynk.diag })}</p>}
      {blynk.token_conflict && <p class="hint warn">{t('blynk.conflict')}</p>}
      {blynk.dropped > 0 && <p class="hint">{t('common.dropped', { n: blynk.dropped })}</p>}
      <label class="check">
        <input type="checkbox" checked={form.enabled} onChange={set('enabled')} />
        <span>{t('blynk.enable')}</span>
      </label>
      <div class="ha-password">
        <label>
          <span>{t('blynk.token')}</span>
          <input type="password" value={form.token} onInput={set('token')} autocomplete="off" autocapitalize="off" spellcheck={false} />
          <small>{t('blynk.tokenHint')}</small>
        </label>
        <p class="ha-password-state">
          {tokenSet ? (
            <>
              {t('blynk.tokenSet')}{' '}
              <button type="button" class="quiet small" onClick={() => setCleared(true)}>
                <X />
                {t('common.remove')}
              </button>
            </>
          ) : cleared ? (
            t('blynk.tokenClear')
          ) : (
            t('common.none')
          )}
        </p>
      </div>
      <label class="bl-interval">
        <span>{t('blynk.every')}</span>
        <span class="bl-every">
          <input type="text" inputmode="numeric" value={form.interval} onInput={set('interval')} />
          <span>{t('blynk.seconds')}</span>
        </span>
      </label>
      <div>
        <p class="hint">
          {blynk.parts > 0 ? msgsText(blynk.parts, interval) : t('blynk.nothing')}{' '}
          <span class="muted">{t('blynk.freePlan')}</span>
        </p>
        {overFree(blynk.parts, interval) && <p class="hint warn">{t('blynk.overFree')}</p>}
      </div>
      <details class="advanced">
        <summary>{t('blynk.advanced', { server: blynk.server })}</summary>
        <label>
          <span>{t('blynk.server')}</span>
          <input type="text" value={form.server} onInput={set('server')} placeholder="blynk.cloud" autocapitalize="off" spellcheck={false} />
          <small>{t('blynk.serverHint')}</small>
        </label>
      </details>
      <Messages error={state.error} done={state.done} />
      <div class="form-actions">
        <button type="submit" disabled={state.busy}>
          <Save />
          {t('common.save')}
        </button>
      </div>
    </form>
  );
}

const chosen = (v) => v !== null && v !== undefined;  // pole ze strumieniem (także pustym w trakcie wpisywania)
const pickStreams = (fields) => Object.fromEntries(fields.map((f) => [f.field, f.stream]));

function StreamRow({ f, name, error, onToggle, onName }) {
  return (
    <li>
      <label class="ha-field">
        <input type="checkbox" checked={f.selected} onChange={onToggle} />
        <span class="ha-field-name">
          {f.label}
          <small class="mono">{breakable(f.field)}</small>
        </span>
        <span class="ha-field-value">{fieldValueText(f)}</span>
      </label>
      {f.selected && (
        <label class="bl-stream">
          <span>{t('blynk.stream')}</span>
          <input
            type="text"
            value={name}
            onInput={onName}
            autocapitalize="off"
            spellcheck={false}
            aria-invalid={error ? 'true' : undefined}
          />
          {error && <small class="warn">{error}</small>}
        </label>
      )}
    </li>
  );
}

/**
 * Wybór pól licznika z nazwami strumieni. takenKeys: klucze nazw (streamKey) w innych licznikach, z niezapisanymi zmianami.
 * onDraft(names): bieżące nazwy tego licznika (dla podpowiedzi i sprawdzania w pozostałych listach).
 */
export function BlynkFieldList({ meter, fields, takenKeys, onSaved, onDraft }) {
  const [streams, setStreams] = useState(() => pickStreams(fields));
  const [state, setState] = useState({ busy: false, error: '', done: '' });
  useEffect(() => {
    // po zapisie lista przychodzi od nowa z urządzenia
    setStreams(pickStreams(fields));
  }, [fields]);
  useEffect(() => {
    onDraft?.(Object.values(streams).filter(chosen));
  }, [streams]);

  const current = fields.map((f) => ({ ...f, selected: chosen(streams[f.field]) }));
  const own = current.filter((f) => f.group !== 'history');
  const history = current.filter((f) => f.group === 'history');
  const picked = current.filter((f) => f.selected);

  const errorOf = (f) => {
    const name = streams[f.field] ?? '';
    const err = streamError(name);
    if (err) return err;
    const key = streamKey(name);
    const dup = picked.some((o) => o.field !== f.field && streamKey(streams[o.field]) === key);
    return takenKeys.has(key) || dup ? t('blynk.nameTaken') : '';
  };

  const toggle = (f) => () =>
    setStreams((s) => {
      if (chosen(s[f.field])) return { ...s, [f.field]: null };  // odznaczenie usuwa nazwę
      const taken = new Set(takenKeys);
      for (const [k, v] of Object.entries(s)) if (k !== f.field && chosen(v)) taken.add(streamKey(v));
      return { ...s, [f.field]: suggestStream(f.label, meter.name || meter.id, taken) };
    });
  const rename = (f) => (e) => {
    const v = e.currentTarget.value;
    setStreams((s) => ({ ...s, [f.field]: v }));
  };

  async function submit(e) {
    e.preventDefault();
    if (picked.some((f) => errorOf(f))) {
      setState({ busy: false, error: t('blynk.fixNames'), done: '' });
      return;
    }
    setState({ busy: true, error: '', done: '' });
    try {
      await postJson(`/api/integrations/blynk/fields?id=${encodeURIComponent(meter.id)}`, streamsPayload(current, streams));
      setState({ busy: false, error: '', done: t('common.saved') });
      onSaved();
    } catch (err) {
      setState({ busy: false, error: err.message, done: '' });
    }
  }

  const row = (f) => (
    <StreamRow key={f.field} f={f} name={streams[f.field] ?? ''} error={f.selected ? errorOf(f) : ''} onToggle={toggle(f)} onName={rename(f)} />
  );
  const tone = mediaInfo(meter.media).tone;
  return (
    <details class="ha-meter">
      <summary>
        <span class={`ha-meter-name tone-${tone}`}>
          <MediaIcon tone={tone} />
          {meter.name || meter.id} · {meter.id}
        </span>
        <span class="muted">{selectionSummary(current)}</span>
      </summary>
      {fields.length === 0 ? (
        <p class="muted">{t('common.waitingFirst')}</p>
      ) : (
        <form class="ha-fields-form" onSubmit={submit} noValidate>
          <ul class="ha-fields">{own.map(row)}</ul>
          {history.length > 0 && (
            <>
              <h4>{t('common.fromHistory')}</h4>
              <ul class="ha-fields">{history.map(row)}</ul>
            </>
          )}
          <Messages error={state.error} done={state.done} />
          <div class="form-actions">
            <button type="submit" disabled={state.busy}>
              <Save />
              {t('common.saveChoice')}
            </button>
          </div>
        </form>
      )}
    </details>
  );
}

/** Zapisane strumienie w kolejności wysyłki: to trzeba utworzyć w szablonie Blynka. */
export function BlynkStreams({ meters }) {
  const list = streamsList(meters);
  return (
    <details class="advanced bl-streams">
      <summary>{t('blynk.streamsTitle', { n: list.length })}</summary>
      {list.length === 0 ? (
        <p class="muted">{t('blynk.streamsFirst')}</p>
      ) : (
        <table class="bl-streams-table">
          <thead>
            <tr>
              <th>{t('blynk.colName')}</th>
              <th>{t('blynk.colType')}</th>
              <th>{t('blynk.colUnit')}</th>
              <th>{t('blynk.colPin')}</th>
            </tr>
          </thead>
          <tbody>
            {list.map((s) => (
              <tr key={s.pin}>
                <td class="bl-stream-name">{s.stream}</td>
                <td>{s.type}</td>
                <td>{s.unit}</td>
                <td class="nowrap">{t('blynk.pinEg', { pin: s.pin })}</td>
              </tr>
            ))}
          </tbody>
        </table>
      )}
      <p class="hint">{t('blynk.streamsSame')}</p>
    </details>
  );
}

/**
 * Sekcja Blynk w zakładce Integracje. meters: [{ id, name, media, fields, error, reload }] albo null przed wczytaniem;
 * metersError: lista liczników się nie wczytała (błąd pokazuje sekcja HA).
 */
export function BlynkSection({ blynk, meters, metersError = false, onReload }) {
  const [drafts, setDrafts] = useState({});  // id → bieżące nazwy (z niezapisanymi zmianami)
  const namesOf = (m) => drafts[m.id] ?? (m.fields ?? []).map((f) => f.stream).filter(chosen);
  const takenFor = (id) => new Set((meters ?? []).filter((m) => m.id !== id).flatMap(namesOf).map(streamKey));
  const loaded = (meters ?? []).filter((m) => m.fields);
  return (
    <>
      <section>
        <BlynkSettings blynk={blynk} onSaved={onReload} />
      </section>
      <section>
        <h2>{t('blynk.fieldsTitle')}</h2>
        <p class="lead-text">{t('blynk.fieldsLead')}</p>
        {!meters && !metersError && <p class="muted">{t('common.loading')}</p>}
        {meters && meters.length === 0 && (
          <p class="muted">
            {t('common.noMeters')} <a href="#liczniki">{t('common.addMeter')}</a>
          </p>
        )}
        {meters && meters.length > 0 && (
          <div class="ha-meters">
            {meters.map((m) =>
              m.fields ? (
                <BlynkFieldList
                  key={m.id}
                  meter={m}
                  fields={m.fields}
                  takenKeys={takenFor(m.id)}
                  onSaved={m.reload}
                  onDraft={(names) => setDrafts((d) => ({ ...d, [m.id]: names }))}
                />
              ) : m.error ? (
                <ErrorText key={m.id} alert>
                  {m.name || m.id} · {m.id}: {m.error}
                </ErrorText>
              ) : (
                <p key={m.id} class="muted">
                  {m.name || m.id} · {m.id}: {t('common.loadingLower')}
                </p>
              ),
            )}
          </div>
        )}
        {loaded.length > 0 && <BlynkStreams meters={loaded} />}
      </section>
    </>
  );
}
