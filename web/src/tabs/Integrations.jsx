import { useEffect, useState } from 'preact/hooks';
import { Bell, ChevronRight, Cloud, House, Save, Unplug, X } from 'lucide-preact';
import { getJson, postJson } from '../api.js';
import { usePoll } from '../usePoll.js';
import {
  entityIdError,
  fieldValueText,
  fieldsPayload,
  haFormView,
  haSavePayload,
  haStatusText,
  selectionSummary,
} from '../integrations.js';
import { ErrorText, FormMessages as Messages, MediaIcon, breakable } from '../ui.jsx';
import { mediaInfo } from '../format.js';
import { t } from '../i18n.js';
import { BlynkSection } from './Blynk.jsx';
import { blynkStatusText } from '../blynk.js';
import { NtfyView } from './Ntfy.jsx';
import { ntfyStatusText } from '../ntfy.js';

export function HaSettings({ ha, onSaved }) {
  const [edits, setEdits] = useState({});  // tylko pola zmienione przez użytkownika od ostatniego zapisu
  const [cleared, setCleared] = useState(false);
  const [state, setState] = useState({ busy: false, error: '', done: '' });
  const form = haFormView(ha, edits);
  const set = (key) => (e) => {
    const t = e.currentTarget;
    const value = t.type === 'checkbox' ? t.checked : t.value;
    setEdits((x) => ({ ...x, [key]: value }));
    if (key === 'password' && value) setCleared(false);  // nowe hasło zamiast usunięcia
  };

  async function submit(e) {
    e.preventDefault();
    setState({ busy: true, error: '', done: '' });
    try {
      await postJson('/api/integrations/ha', haSavePayload(form, cleared));
      await onSaved();  // stan z urządzenia, zanim formularz przestanie pokazywać zmiany
      setEdits({});
      setCleared(false);
      setState({ busy: false, error: '', done: t(form.enabled ? 'integ.haSavedOn' : 'integ.haSavedOff') });
    } catch (err) {
      setState({ busy: false, error: err.message, done: '' });
    }
  }

  const passwordSet = ha.password_set && !cleared;
  return (
    <form class="panel-form" onSubmit={submit} noValidate>
      <div class="ha-head">
        <h2>{t('integ.haTitle')}</h2>
        <p class="ha-status">
          <span class={`dot st-ha-${ha.status}`} aria-hidden="true" />
          {haStatusText(ha)}
        </p>
      </div>
      {ha.dropped > 0 && <p class="hint">{t('common.dropped', { n: ha.dropped })}</p>}
      <label class="check">
        <input type="checkbox" checked={form.enabled} onChange={set('enabled')} />
        <span>{t('integ.haEnable')}</span>
      </label>
      <label>
        <span>{t('integ.haBroker')}</span>
        <input type="text" value={form.host} onInput={set('host')} placeholder="homeassistant.local" autocapitalize="off" spellcheck={false} />
        <small>{t('integ.haBrokerHint')}</small>
      </label>
      <label>
        <span>{t('integ.haPort')}</span>
        <input type="text" inputmode="numeric" value={form.port} onInput={set('port')} />
      </label>
      <label>
        <span>{t('integ.haUser')}</span>
        <input type="text" value={form.user} onInput={set('user')} autocomplete="off" autocapitalize="off" spellcheck={false} />
      </label>
      <div class="ha-password">
        <label>
          <span>{t('integ.haPassword')}</span>
          <input type="password" value={form.password} onInput={set('password')} autocomplete="new-password" />
        </label>
        <p class="ha-password-state">
          {passwordSet ? (
            <>
              {t('integ.passSet')}{' '}
              <button type="button" class="quiet small" onClick={() => setCleared(true)}>
                <X />
                {t('common.remove')}
              </button>
            </>
          ) : cleared ? (
            t('integ.passClear')
          ) : (
            t('common.none')
          )}
        </p>
      </div>
      <details class="advanced">
        <summary>{t('integ.haAdvanced')}</summary>
        <label>
          <span>{t('integ.haPrefix')}</span>
          <input type="text" value={form.prefix} onInput={set('prefix')} autocapitalize="off" spellcheck={false} />
          <small>{t('integ.haPrefixHint')}</small>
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

function FieldRow({ f, checked, onToggle }) {
  return (
    <li>
      <label class="ha-field">
        <input type="checkbox" checked={checked} onChange={onToggle} />
        <span class="ha-field-name">
          {f.label}
          <small class="mono">{breakable(f.field)}</small>
        </span>
        <span class="ha-field-value">{fieldValueText(f)}</span>
      </label>
    </li>
  );
}

const pickSelected = (fields) => Object.fromEntries(fields.map((f) => [f.field, f.selected]));
const pickEntityIds = (fields) => Object.fromEntries(fields.map((f) => [f.field, f.entity_id]));

export function HaFieldList({ meter, fields, onSaved }) {
  const [selected, setSelected] = useState(() => pickSelected(fields));
  const [entityIds, setEntityIds] = useState(() => pickEntityIds(fields));
  const [state, setState] = useState({ busy: false, error: '', done: '' });
  useEffect(() => {
    // po zapisie lista przychodzi od nowa z urządzenia
    setSelected(pickSelected(fields));
    setEntityIds(pickEntityIds(fields));
  }, [fields]);

  const current = fields.map((f) => ({ ...f, selected: !!selected[f.field] }));
  const own = current.filter((f) => f.group !== 'history');
  const history = current.filter((f) => f.group === 'history');
  const chosen = current.filter((f) => f.selected);
  const toggle = (name) => () => setSelected((s) => ({ ...s, [name]: !s[name] }));

  async function submit(e) {
    e.preventDefault();
    if (chosen.some((f) => entityIdError(entityIds[f.field] ?? ''))) {
      setState({ busy: false, error: t('integ.entityFix'), done: '' });
      return;
    }
    setState({ busy: true, error: '', done: '' });
    try {
      await postJson(`/api/integrations/ha/fields?id=${encodeURIComponent(meter.id)}`, fieldsPayload(current, entityIds));
      setState({ busy: false, error: '', done: t('common.saved') });
      onSaved();
    } catch (err) {
      setState({ busy: false, error: err.message, done: '' });
    }
  }

  return (
    <details class="ha-meter">
      <summary>
        <span class={`ha-meter-name tone-${mediaInfo(meter.media).tone}`}>
          <MediaIcon tone={mediaInfo(meter.media).tone} />
          {meter.name || meter.id} · {meter.id}
        </span>
        <span class="muted">{selectionSummary(current)}</span>
      </summary>
      {fields.length === 0 ? (
        <p class="muted">{t('common.waitingFirst')}</p>
      ) : (
        <form class="ha-fields-form" onSubmit={submit} noValidate>
          <ul class="ha-fields">
            {own.map((f) => (
              <FieldRow key={f.field} f={f} checked={f.selected} onToggle={toggle(f.field)} />
            ))}
          </ul>
          {history.length > 0 && (
            <>
              <h4>{t('common.fromHistory')}</h4>
              <ul class="ha-fields">
                {history.map((f) => (
                  <FieldRow key={f.field} f={f} checked={f.selected} onToggle={toggle(f.field)} />
                ))}
              </ul>
            </>
          )}
          <details class="advanced ha-entity">
            <summary>{t('integ.entitySummary')}</summary>
            <div class="ha-entity-list">
              <p class="hint">{t('integ.entityHint')}</p>
              {chosen.length === 0 && <p class="muted">{t('integ.entityFirst')}</p>}
              {chosen.map((f) => {
                const err = entityIdError(entityIds[f.field] ?? '');
                return (
                  <label key={f.field}>
                    <span>{f.label}</span>
                    <input
                      type="text"
                      value={entityIds[f.field] ?? ''}
                      onInput={(e) => {
                        const v = e.currentTarget.value;
                        setEntityIds((ids) => ({ ...ids, [f.field]: v }));
                      }}
                      placeholder="sensor.…"
                      autocapitalize="off"
                      spellcheck={false}
                      aria-invalid={err ? 'true' : undefined}
                    />
                    {err && <small class="warn">{err}</small>}
                  </label>
                );
              })}
            </div>
          </details>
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

function RemoveFromHa({ onDone }) {
  const [state, setState] = useState({ busy: false, error: '', done: '' });
  async function remove() {
    if (!confirm(t('integ.haRemoveAsk'))) return;
    setState({ busy: true, error: '', done: '' });
    try {
      await postJson('/api/integrations/ha/remove');
      setState({ busy: false, error: '', done: t('integ.haRemoveDone') });
      onDone();
    } catch (err) {
      setState({ busy: false, error: err.message, done: '' });
    }
  }
  return (
    <div class="panel-form">
      <Messages error={state.error} done={state.done} />
      <div class="form-actions">
        <button type="button" class="quiet danger" onClick={remove} disabled={state.busy}>
          <Unplug />
          {t('integ.haRemoveBtn')}
        </button>
      </div>
    </div>
  );
}

function useMeterFields(path) {
  const [meters, setMeters] = useState(null);
  const [fields, setFields] = useState({});
  const [errors, setErrors] = useState({});
  const [error, setError] = useState('');

  async function load(id) {
    try {
      const d = await getJson(`${path}?id=${encodeURIComponent(id)}`);
      setFields((all) => ({ ...all, [id]: d.fields }));
      setErrors((all) => ({ ...all, [id]: '' }));
    } catch (err) {
      setErrors((all) => ({ ...all, [id]: err.message }));
    }
  }

  useEffect(() => {
    let alive = true;
    (async () => {
      try {
        const d = await getJson('/api/meters');
        if (!alive) return;
        setMeters(d.meters);
        // po kolei: urządzenie składa każdą listę w pętli i czyta historię z NVS
        for (const m of d.meters) {
          if (!alive) return;
          await load(m.id);
        }
      } catch (err) {
        if (alive) setError(err.message);
      }
    })();
    return () => {
      alive = false;
    };
  }, []);

  return { meters, fields, errors, error, load };
}

function HaView({ ha, reload }) {
  const { meters, fields, errors, error, load } = useMeterFields('/api/integrations/ha/fields');
  return (
    <>
      <section>
        <HaSettings ha={ha} onSaved={reload} />
      </section>
      <section>
        <h2>{t('integ.haFieldsTitle')}</h2>
        <p class="lead-text">{t('integ.haFieldsLead')}</p>
        {error && <ErrorText alert>{error}</ErrorText>}
        {!meters && !error && <p class="muted">{t('common.loading')}</p>}
        {meters && meters.length === 0 && (
          <p class="muted">
            {t('common.noMeters')} <a href="#liczniki">{t('common.addMeter')}</a>
          </p>
        )}
        {meters && meters.length > 0 && (
          <div class="ha-meters">
            {meters.map((m) =>
              fields[m.id] ? (
                <HaFieldList key={m.id} meter={m} fields={fields[m.id]} onSaved={() => load(m.id)} />
              ) : errors[m.id] ? (
                <ErrorText key={m.id} alert>
                  {m.name || m.id} · {m.id}: {errors[m.id]}
                </ErrorText>
              ) : (
                <p key={m.id} class="muted">
                  {m.name || m.id} · {m.id}: {t('common.loadingLower')}
                </p>
              ),
            )}
          </div>
        )}
      </section>
      {ha.enabled && (
        <section>
          <h2>{t('integ.haRemoveTitle')}</h2>
          <p class="lead-text">{t('integ.haRemoveLead')}</p>
          <RemoveFromHa onDone={reload} />
        </section>
      )}
    </>
  );
}

function BlynkView({ blynk, reload }) {
  const { meters, fields, errors, error, load } = useMeterFields('/api/integrations/blynk/fields');
  const blMeters = meters && meters.map((m) => ({ ...m, fields: fields[m.id], error: errors[m.id], reload: () => load(m.id) }));
  return <BlynkSection blynk={blynk} meters={blMeters} metersError={!!error} onReload={reload} />;
}

export function IntegrationTile({ id, Icon, title, status, statusClass }) {
  return (
    <li>
      <a class="tile" href={`#integracje/${id}`}>
        <Icon aria-hidden="true" />
        <span class="tile-name">{title}</span>
        <span class="tile-status">
          <span class={`dot ${statusClass}`} aria-hidden="true" />
          {status}
        </span>
        <ChevronRight class="tile-go" aria-hidden="true" />
      </a>
    </li>
  );
}

// Dodając kolejną integrację: wpis tutaj i jej widok (View dostaje props z props()).
const INTEGRATIONS = [
  {
    id: 'ha',
    Icon: House,
    get title() { return t('integ.haTitle'); },
    data: (d) => d.ha,
    statusText: haStatusText,
    View: HaView,
    props: (data, reload) => ({ ha: data, reload }),
  },
  {
    id: 'blynk',
    Icon: Cloud,
    get title() { return t('blynk.title'); },
    data: (d) => d.blynk,
    statusText: blynkStatusText,
    View: BlynkView,
    props: (data, reload) => ({ blynk: data, reload }),
  },
  {
    id: 'ntfy',
    Icon: Bell,
    get title() { return t('ntfy.title'); },
    data: (d) => d.ntfy,
    statusText: ntfyStatusText,
    View: NtfyView,
    props: (data, reload) => ({ ntfy: data, reload }),
  },
];

export function Integrations({ sub = '' }) {
  const integ = usePoll('/api/integrations', 5000);
  const current = INTEGRATIONS.find((i) => i.id === sub);
  const data = current && integ.data ? current.data(integ.data) : null;
  const wait = integ.error && !integ.data ? <ErrorText alert>{integ.error}</ErrorText> : <p class="muted">{t('common.loading')}</p>;

  if (current) {
    return (
      <>
        <p class="back">
          <a href="#integracje">{t('integ.back')}</a>
        </p>
        {data ? <current.View {...current.props(data, integ.reload)} /> : wait}
      </>
    );
  }
  return (
    <section>
      <h1>{t('integ.title')}</h1>
      {!integ.data ? (
        wait
      ) : (
        <ul class="tiles">
          {INTEGRATIONS.map((i) => {
            const d = i.data(integ.data);
            return d ? (
              <IntegrationTile
                key={i.id}
                id={i.id}
                Icon={i.Icon}
                title={i.title}
                status={d.enabled ? i.statusText(d) : t('integ.status.off')}
                statusClass={d.enabled ? `st-ha-${d.status}` : ''}
              />
            ) : null;
          })}
        </ul>
      )}
    </section>
  );
}
