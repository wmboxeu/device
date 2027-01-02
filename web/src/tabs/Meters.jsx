import { useEffect, useRef, useState } from 'preact/hooks';
import { Check, ExternalLink, Pencil, Plus, Save, Trash2, X } from 'lucide-preact';
import { getJson, postJson } from '../api.js';
import { usePoll } from '../usePoll.js';
import { ageText, mediaInfo, statusText } from '../format.js';
import { normalizeId, normalizeKey } from '../validate.js';
import { retryUntilOk } from '../retry.js';
import { meterDeleteText } from '../integrations.js';
import { ErrorText, MediaIcon, Notice, StatusIcon } from '../ui.jsx';
import { t } from '../i18n.js';

const EMPTY_FORM = { mode: 'add', originalId: '', id: '', key: '', name: '', driver: 'auto' };

function driverText(m) {
  if (m.driver !== 'auto') return m.driver;
  return m.detected ? t('meters.driverAutoDetected', { d: m.detected }) : t('meters.driverAuto');
}

export function MeterRow({ meter, onEdit, onDelete }) {
  const media = mediaInfo(meter.media);
  return (
    <li class={`meter tone-${media.tone}`}>
      <div class="meter-main">
        <h3>
          <MediaIcon tone={media.tone} />
          {meter.name || meter.id}
        </h3>
        <p class="meter-facts">
          {meter.name && <span>ID {meter.id}</span>}
          <span>{t('meters.driver', { d: driverText(meter) })}</span>
          <span class={meter.key_auto ? 'key-auto' : undefined}>
            {t(meter.key_auto ? 'meters.keyAuto' : meter.key_set ? 'meters.keySet' : 'meters.noKey')}
          </span>
        </p>
        <p class={`meter-status st-${meter.status}`}>
          <StatusIcon status={meter.status} />
          {statusText(meter.status)}
        </p>
        {meter.rejected > 0 && <p class="hint">{t('meters.rejected', { n: meter.rejected })}</p>}
        {meter.status === 'unknown_driver' && (
          <p class="hint">
            {meter.hint && t('meters.telegram', { hint: meter.hint })}
            {meter.analyze_hex && (
              <a href={`https://wmbusmeters.org/analyze/${meter.analyze_hex}`} target="_blank" rel="noopener noreferrer">
                {t('meters.analyze')}
                <ExternalLink class="ext" />
              </a>
            )}
          </p>
        )}
      </div>
      <div class="meter-actions">
        <button type="button" class="quiet" onClick={() => onEdit(meter)}>
          <Pencil />
          {t('common.edit')}
        </button>
        <button type="button" class="quiet danger" onClick={() => onDelete(meter)}>
          <Trash2 />
          {t('common.delete')}
        </button>
      </div>
    </li>
  );
}

/** Pole wyboru sterownika: "automatycznie" domyślnie, potem lista z firmware (null = jeszcze nie wczytana). */
export function DriverField({ value, drivers, error, onChange }) {
  const list = drivers ?? [];
  // bieżący sterownik zawsze na liście: inaczej pole pokazałoby "automatycznie", a zapis zostawiłby stary
  const extra = value !== 'auto' && !list.includes(value);
  let hint = t('meters.driverHint');
  if (!drivers) hint = error ? t('meters.driversFail') : t('meters.driversLoading');
  return (
    <label>
      <span>{t('meters.driverLabel')}</span>
      <select value={value} onChange={onChange}>
        <option value="auto">{t('meters.driverAuto')}</option>
        {extra && <option value={value}>{value}</option>}
        {list.map((d) => (
          <option key={d} value={d}>
            {d}
          </option>
        ))}
      </select>
      <small class={!drivers && error ? 'warn' : undefined}>{hint}</small>
    </label>
  );
}

export function NearbyTable({ entries, onAdd }) {
  if (entries.length === 0) {
    return <p class="muted">{t('meters.nearbyEmpty')}</p>;
  }
  return (
    <table class="nearby">
      <thead>
        <tr>
          <th scope="col">ID</th>
          <th scope="col">{t('meters.colMfct')}</th>
          <th scope="col">{t('meters.colKind')}</th>
          <th scope="col">{t('meters.colSignal')}</th>
          <th scope="col">{t('meters.colLast')}</th>
          <th scope="col">{t('meters.colDriver')}</th>
          <th scope="col">{t('meters.colCrypt')}</th>
          <th scope="col">
            <span class="sr-only">{t('meters.colAction')}</span>
          </th>
        </tr>
      </thead>
      <tbody>
        {entries.map((n) => (
          <tr key={n.id}>
            <td data-label="ID" class="mono">
              {n.id}
            </td>
            <td data-label={t('meters.colMfct')}>{n.mfct}</td>
            <td data-label={t('meters.colKind')} class={`tone-${mediaInfo(n.media).tone}`}>
              <MediaIcon tone={mediaInfo(n.media).tone} />
              {mediaInfo(n.media).label}
            </td>
            <td data-label={t('meters.colSignal')}>{n.rssi} dBm</td>
            <td data-label={t('meters.colLast')}>{ageText(n.age_s)}</td>
            <td data-label={t('meters.colDriver')}>{n.suggested || t('meters.unknown')}</td>
            <td data-label={t('meters.colCrypt')}>{t(n.encrypted ? 'meters.encrypted' : 'meters.plain')}</td>
            <td class="act">
              {n.configured ? (
                <span class="tag">
                  <Check />
                  {t('meters.added')}
                </span>
              ) : (
                <button type="button" class="quiet" onClick={() => onAdd(n)}>
                  <Plus />
                  {t('common.add')}
                </button>
              )}
            </td>
          </tr>
        ))}
      </tbody>
    </table>
  );
}

function MeterForm({ form, setForm, drivers, driversError, onSaved, onCancel }) {
  const [error, setError] = useState('');
  const [busy, setBusy] = useState(false);
  const first = useRef(null);
  const editing = form.mode === 'edit';
  const set = (k) => (e) => setForm({ ...form, [k]: e.currentTarget.value });

  useEffect(() => {
    first.current?.focus();
  }, [form.mode, form.originalId]);

  async function submit(e) {
    e.preventDefault();
    const id = normalizeId(form.id);
    if (!id) return setError(t('meters.badId'));
    const key = normalizeKey(form.key);
    if (key === null) return setError(t('meters.badKey'));
    const body = { id, key, name: form.name.trim(), driver: form.driver };
    setBusy(true);
    setError('');
    try {
      await postJson(editing ? `/api/meters/${encodeURIComponent(form.originalId)}` : '/api/meters', body);
      onSaved(t(editing ? 'meters.savedEdit' : 'meters.savedNew', { id }));
    } catch (err) {
      setError(err.message);
    } finally {
      setBusy(false);
    }
  }

  return (
    <form class="panel-form" onSubmit={submit} noValidate>
      <h3>{editing ? t('meters.editTitle', { id: form.originalId }) : t('meters.newTitle')}</h3>
      <label>
        <span>{t('meters.idLabel')}</span>
        <input ref={first} class="mono" value={form.id} onInput={set('id')} autocomplete="off" spellcheck={false}
          autocapitalize="off" placeholder={t('meters.idPlaceholder')} />
        <small>{t('meters.idHint')}</small>
      </label>
      <label>
        <span>{t('meters.keyLabel')}</span>
        <input class="mono" value={form.key} onInput={set('key')} autocomplete="off" spellcheck={false}
          autocapitalize="off" placeholder={t(editing ? 'meters.keyPlaceholderEdit' : 'meters.keyPlaceholderNew')} />
        <small>{t(editing ? 'meters.keyHintEdit' : 'meters.keyHintNew')}</small>
      </label>
      <label>
        <span>{t('meters.nameLabel')}</span>
        <input value={form.name} onInput={set('name')} maxLength={32} placeholder={t('meters.namePlaceholder')} />
      </label>
      <details class="advanced" open={form.driver !== 'auto'}>
        <summary>{t('common.advanced')}</summary>
        <DriverField value={form.driver} drivers={drivers} error={driversError} onChange={set('driver')} />
      </details>
      {error && <ErrorText alert>{error}</ErrorText>}
      <div class="form-actions">
        <button type="submit" disabled={busy}>
          {editing ? <Save /> : <Plus />}
          {t(editing ? 'meters.saveChanges' : 'common.addMeter')}
        </button>
        <button type="button" class="quiet" onClick={onCancel}>
          <X />
          {t('common.cancel')}
        </button>
      </div>
    </form>
  );
}

export function Meters() {
  const meters = usePoll('/api/meters', 5000);
  const nearby = usePoll('/api/nearby', 5000);
  const [drivers, setDrivers] = useState(null);
  const [driversError, setDriversError] = useState('');
  const [form, setForm] = useState(null);
  const [notice, setNotice] = useState('');
  const [error, setError] = useState('');
  const [haEnabled, setHaEnabled] = useState(false);
  const [blynkEnabled, setBlynkEnabled] = useState(false);

  // pytanie przed usunięciem wspomina o encjach w HA i strumieniach w Blynku tylko przy włączonej integracji
  // (błąd = wyłączone)
  useEffect(() => {
    getJson('/api/integrations').then(
      (d) => {
        setHaEnabled(!!d?.ha?.enabled);
        setBlynkEnabled(!!d?.blynk?.enabled);
      },
      () => {
        setHaEnabled(false);
        setBlynkEnabled(false);
      },
    );
  }, []);

  useEffect(
    () =>
      retryUntilOk(() => getJson('/api/drivers'), {
        onOk: (d) => {
          setDrivers(d.drivers);
          setDriversError('');
        },
        onError: (e) => setDriversError(e.message),
        delayMs: 5000,
      }),
    [],
  );

  const openAdd = (id = '') => {
    setNotice('');
    setForm({ ...EMPTY_FORM, id });
    scrollTo({ top: 0, behavior: 'smooth' });
  };
  const openEdit = (m) => {
    setNotice('');
    setForm({ mode: 'edit', originalId: m.id, id: m.id, key: '', name: m.name, driver: m.driver });
    scrollTo({ top: 0, behavior: 'smooth' });
  };

  async function remove(m) {
    if (!confirm(meterDeleteText(m, haEnabled, blynkEnabled))) return;
    setError('');
    try {
      await postJson(`/api/meters/${encodeURIComponent(m.id)}/delete`);
      setNotice(t('meters.deleted', { id: m.id }));
      if (form?.originalId === m.id) setForm(null);
      meters.reload();
      nearby.reload();
    } catch (err) {
      setError(err.message);
    }
  }

  const list = meters.data?.meters ?? [];
  const full = meters.data && list.length >= meters.data.max;

  return (
    <>
      <section>
        <div class="section-head">
          <h1>{t('meters.title')}</h1>
          {!form && (
            <button type="button" onClick={() => openAdd()} disabled={full}>
              <Plus />
              {t('common.addMeter')}
            </button>
          )}
        </div>
        {full && !form && <p class="muted">{t('meters.max', { n: meters.data.max })}</p>}
        {notice && <Notice>{notice}</Notice>}
        {(error || meters.error) && <ErrorText>{error || meters.error}</ErrorText>}
        {form && (
          <MeterForm
            form={form}
            setForm={setForm}
            drivers={drivers}
            driversError={driversError}
            onCancel={() => setForm(null)}
            onSaved={(msg) => {
              setForm(null);
              setNotice(msg);
              meters.reload();
              nearby.reload();
            }}
          />
        )}
        {!meters.data && !meters.error && <p class="muted">{t('common.loading')}</p>}
        {meters.data && list.length === 0 && !form && <p class="muted">{t('meters.none')}</p>}
        {list.length > 0 && (
          <ul class="meters">
            {list.map((m) => (
              <MeterRow key={m.id} meter={m} onEdit={openEdit} onDelete={remove} />
            ))}
          </ul>
        )}
      </section>
      <section>
        <h2>{t('meters.nearbyTitle')}</h2>
        <p class="lead-text">{t('meters.nearbyLead')}</p>
        {nearby.data ? <NearbyTable entries={nearby.data.nearby} onAdd={(n) => openAdd(n.id)} /> : <p class="muted">{nearby.error || t('common.loading')}</p>}
      </section>
    </>
  );
}
