import { useEffect, useState } from 'preact/hooks';
import { Pencil, Plus, Save, Send, Shuffle, Trash2, X } from 'lucide-preact';
import { getJson, postJson } from '../api.js';
import {
  KIND_METER,
  KIND_RECOVERY,
  PERIODS,
  RULE_KINDS,
  formRule,
  meterUnit,
  newRule,
  ntfyFormView,
  ntfySavePayload,
  ntfyStatusText,
  randomTopic,
  ruleForm,
  ruleSummary,
  rulesPayload,
  suggestions,
  timeText,
} from '../ntfy.js';
import { FormMessages as Messages } from '../ui.jsx';
import { LANGUAGES, getLocale, t } from '../i18n.js';

const langName = (code) => LANGUAGES.find(([c]) => c === code)?.[1] ?? code;

export function NtfySettings({ ntfy, onSaved }) {
  const [edits, setEdits] = useState({});  // tylko pola zmienione przez użytkownika od ostatniego zapisu
  const [cleared, setCleared] = useState(false);
  const [state, setState] = useState({ busy: false, error: '', done: '' });
  const form = ntfyFormView(ntfy, edits);
  const set = (key) => (e) => {
    const el = e.currentTarget;
    const value = el.type === 'checkbox' ? el.checked : el.value;
    setEdits((x) => ({ ...x, [key]: value }));
    if (key === 'password' && value) setCleared(false);  // nowe hasło zamiast usunięcia
  };

  async function submit(e) {
    e.preventDefault();
    setState({ busy: true, error: '', done: '' });
    try {
      await postJson('/api/integrations/ntfy', ntfySavePayload(form, cleared));
      await onSaved();  // stan z urządzenia, zanim formularz przestanie pokazywać zmiany
      setEdits({});
      setCleared(false);
      setState({ busy: false, error: '', done: t(form.enabled ? 'ntfy.savedOn' : 'ntfy.savedOff') });
    } catch (err) {
      setState({ busy: false, error: err.message, done: '' });
    }
  }

  async function test() {
    setState({ busy: true, error: '', done: '' });
    try {
      await postJson('/api/integrations/ntfy/test');
      setState({ busy: false, error: '', done: t('ntfy.testQueued') });
      onSaved();
    } catch (err) {
      setState({ busy: false, error: err.message, done: '' });
    }
  }

  const passwordSet = ntfy.password_set && !cleared;
  return (
    <form class="panel-form" onSubmit={submit} noValidate>
      <div class="ha-head">
        <h2>{t('ntfy.title')}</h2>
        <p class="ha-status">
          <span class={`dot st-ha-${ntfy.status}`} aria-hidden="true" />
          {ntfyStatusText(ntfy)}
        </p>
      </div>
      <p class="lead-text">{t('ntfy.lead')}</p>
      {ntfy.dropped > 0 && <p class="hint">{t('common.dropped', { n: ntfy.dropped })}</p>}
      {ntfy.enabled && ntfy.lang !== getLocale() && <p class="hint">{t('ntfy.langHint', { lang: langName(ntfy.lang) })}</p>}
      <label class="check">
        <input type="checkbox" checked={form.enabled} onChange={set('enabled')} />
        <span>{t('ntfy.enable')}</span>
      </label>
      <label>
        <span>{t('ntfy.server')}</span>
        <input type="text" value={form.server} onInput={set('server')} placeholder="https://ntfy.sh" autocapitalize="off" spellcheck={false} />
        <small>{t('ntfy.serverHint')}</small>
      </label>
      <div class="nt-topic">
        <label>
          <span>{t('ntfy.topic')}</span>
          <span class="nt-row">
            <input type="text" value={form.topic} onInput={set('topic')} autocapitalize="off" spellcheck={false} />
            <button type="button" class="quiet" onClick={() => setEdits((x) => ({ ...x, topic: randomTopic() }))}>
              <Shuffle />
              {t('ntfy.topicRandom')}
            </button>
          </span>
          <small>{t('ntfy.topicHint')}</small>
        </label>
      </div>
      <details class="advanced" open={!!ntfy.user || ntfy.password_set}>
        <summary>{t('ntfy.login')}</summary>
        <div class="panel-form">
          <label>
            <span>{t('ntfy.user')}</span>
            <input type="text" value={form.user} onInput={set('user')} autocomplete="off" autocapitalize="off" spellcheck={false} />
            <small>{t('ntfy.userHint')}</small>
          </label>
          <div class="ha-password">
            <label>
              <span>{t('ntfy.password')}</span>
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
        </div>
      </details>
      <label class="check">
        <input type="checkbox" checked={form.quiet} onChange={set('quiet')} />
        <span>{t('ntfy.quiet')}</span>
      </label>
      {form.quiet && (
        <div>
          <div class="nt-row">
            <label>
              <span>{t('ntfy.quietFrom')}</span>
              <input type="time" value={form.quietFrom} onInput={set('quietFrom')} />
            </label>
            <label>
              <span>{t('ntfy.quietTo')}</span>
              <input type="time" value={form.quietTo} onInput={set('quietTo')} />
            </label>
          </div>
          <p class="hint muted">{t('ntfy.quietHint')}</p>
        </div>
      )}
      <Messages error={state.error} done={state.done} />
      <div class="form-actions">
        <button type="submit" disabled={state.busy}>
          <Save />
          {t('common.save')}
        </button>
        <button type="button" class="quiet" onClick={test} disabled={state.busy || !ntfy.enabled}>
          <Send />
          {t('ntfy.test')}
        </button>
      </div>
    </form>
  );
}

const PRIORITIES = [1, 2, 3, 4, 5];

function RuleEditor({ initial, meters, busy, error, onCancel, onSubmit }) {
  const [f, setF] = useState(initial);
  const [fields, setFields] = useState(null);  // pola liczbowe licznika (reguła wartości)
  const set = (key) => (e) => {
    const el = e.currentTarget;
    const value = el.type === 'checkbox' ? el.checked : el.value;
    setF((x) => ({ ...x, [key]: value }));
  };
  const mode = KIND_METER[f.kind];

  useEffect(() => {
    if (f.kind !== 'value' || !f.meter) return undefined;
    let alive = true;
    setFields(null);
    getJson(`/api/integrations/ha/fields?id=${encodeURIComponent(f.meter)}`).then(
      (d) => alive && setFields(d.fields.filter((x) => x.kind === 'number' && x.group !== 'history')),
      () => alive && setFields([]),
    );
    return () => {
      alive = false;
    };
  }, [f.kind, f.meter]);

  const pickField = (e) => {
    const name = e.currentTarget.value;
    const known = (fields ?? []).find((x) => x.field === name);
    setF((x) => ({ ...x, field: name, label: x.label && x.label !== x.field ? x.label : known?.label ?? '' }));
  };
  const fieldOptions = [...(fields ?? [])];
  if (f.field && !fieldOptions.some((x) => x.field === f.field)) fieldOptions.unshift({ field: f.field, label: f.label || f.field });
  const unit = meterUnit(f.meter, meters);

  return (
    <form
      class="panel-form nt-editor"
      noValidate
      onSubmit={(e) => {
        e.preventDefault();
        onSubmit(f);
      }}
    >
      <h3>{f.uid ? t('ntfy.editRule') : t('ntfy.addRule')}: {t(`ntfy.kind.${f.kind}`)}</h3>
      <p class="hint muted">{t(`ntfy.kindHint.${f.kind}`)}</p>
      {mode !== 'none' && (
        <label>
          <span>{t('ntfy.meter')}</span>
          <select value={f.meter} onChange={set('meter')}>
            {mode === 'optional' && <option value="">{t('ntfy.allMeters')}</option>}
            {mode === 'required' && !f.meter && <option value="">–</option>}
            {(meters ?? []).map((m) => (
              <option key={m.id} value={m.id}>
                {m.name ? `${m.name} · ${m.id}` : m.id}
              </option>
            ))}
          </select>
        </label>
      )}
      {(f.kind === 'silent' || f.kind === 'flow') && (
        <label class="bl-interval">
          <span>{t('ntfy.hours')}</span>
          <span class="bl-every">
            <input type="text" inputmode="numeric" value={f.hours} onInput={set('hours')} />
            <span>h</span>
          </span>
        </label>
      )}
      {f.kind === 'usage' && (
        <div class="nt-row">
          <label>
            <span>{t('ntfy.period')}</span>
            <select value={f.period} onChange={set('period')}>
              {PERIODS.map((p) => (
                <option key={p} value={p}>
                  {t(`ntfy.period.${p}`)}
                </option>
              ))}
            </select>
          </label>
          <label>
            <span>{t('ntfy.limit')}{unit ? ` (${unit})` : ''}</span>
            <input type="text" inputmode="decimal" value={f.high} onInput={set('high')} />
          </label>
        </div>
      )}
      {f.kind === 'value' && (
        <>
          <label>
            <span>{t('ntfy.field')}</span>
            {fields === null && f.meter ? (
              <span class="muted">{t('common.loading')}</span>
            ) : fieldOptions.length === 0 ? (
              <span class="muted">{t('ntfy.noFields')}</span>
            ) : (
              <select value={f.field} onChange={pickField}>
                {!f.field && <option value="">–</option>}
                {fieldOptions.map((x) => (
                  <option key={x.field} value={x.field}>
                    {x.label && x.label !== x.field ? `${x.label} (${x.field})` : x.field}
                    {x.unit ? `, ${x.unit}` : ''}
                  </option>
                ))}
              </select>
            )}
          </label>
          <label>
            <span>{t('ntfy.label')}</span>
            <input type="text" value={f.label} onInput={set('label')} />
          </label>
          <div>
            <div class="nt-row">
              <label>
                <span>{t('ntfy.low')}</span>
                <input type="text" inputmode="decimal" value={f.low} onInput={set('low')} />
              </label>
              <label>
                <span>{t('ntfy.high')}</span>
                <input type="text" inputmode="decimal" value={f.high} onInput={set('high')} />
              </label>
            </div>
            <p class="hint muted">{t('ntfy.boundHint')}</p>
          </div>
        </>
      )}
      {f.kind === 'summary' && (
        <label>
          <span>{t('ntfy.hour')}</span>
          <select value={f.hours} onChange={set('hours')}>
            {Array.from({ length: 24 }, (_, h) => (
              <option key={h} value={String(h)}>
                {timeText(h * 60)}
              </option>
            ))}
          </select>
        </label>
      )}
      <label>
        <span>{t('ntfy.priority')}</span>
        <select value={f.priority} onChange={set('priority')}>
          {PRIORITIES.map((p) => (
            <option key={p} value={String(p)}>
              {p} – {t(`ntfy.prio.${p}`)}
            </option>
          ))}
        </select>
      </label>
      {KIND_RECOVERY.has(f.kind) && (
        <label class="check">
          <input type="checkbox" checked={f.recovery} onChange={set('recovery')} />
          <span>{t('ntfy.recovery')}</span>
        </label>
      )}
      <Messages error={error} done="" />
      <div class="form-actions">
        <button type="submit" disabled={busy}>
          <Save />
          {t('common.save')}
        </button>
        <button type="button" class="quiet" onClick={onCancel} disabled={busy}>
          {t('common.cancel')}
        </button>
      </div>
    </form>
  );
}

export function NtfyRules({ ntfy, meters, onSaved }) {
  const rules = ntfy.rules ?? [];
  const [editing, setEditing] = useState(null);  // { index (-1 = nowa), form }
  const [kind, setKind] = useState('silent');
  const [state, setState] = useState({ busy: false, error: '', done: '' });
  const full = rules.length >= (ntfy.max_rules ?? 24);

  async function save(list) {
    setState({ busy: true, error: '', done: '' });
    try {
      await postJson('/api/integrations/ntfy/rules', rulesPayload(list));
      await onSaved();
      setEditing(null);
      setState({ busy: false, error: '', done: t('common.saved') });
      return true;
    } catch (err) {
      setState({ busy: false, error: err.message, done: '' });
      return false;
    }
  }

  function submitEditor(form) {
    const res = formRule(form);
    if (res.error) {
      setState({ busy: false, error: res.error, done: '' });
      return;
    }
    const list = editing.index < 0 ? [...rules, res.rule] : rules.map((r, i) => (i === editing.index ? res.rule : r));
    save(list);
  }

  const open = (index, rule) => {
    setState({ busy: false, error: '', done: '' });
    setEditing({ index, form: ruleForm(rule) });
  };
  const sugg = editing ? [] : suggestions(rules, meters ?? []);

  return (
    <>
      <h2>{t('ntfy.rulesTitle')}</h2>
      <p class="lead-text">{t('ntfy.rulesLead')}</p>
      {!ntfy.enabled && <p class="hint warn">{t('ntfy.rulesOff')}</p>}
      {rules.length === 0 && !editing && <p class="muted">{t('ntfy.noRules')}</p>}
      {rules.length > 0 && (
        <ul class="nt-rules">
          {rules.map((r, i) => (
            <li key={r.uid || i} class={r.enabled ? '' : 'off'}>
              <label class="check nt-rule-name">
                <input
                  type="checkbox"
                  checked={r.enabled}
                  aria-label={t('ntfy.ruleOn')}
                  disabled={state.busy || !!editing}
                  onChange={() => save(rules.map((x, j) => (j === i ? { ...x, enabled: !x.enabled } : x)))}
                />
                <span>
                  {ruleSummary(r, meters)}
                  <small>
                    {t(`ntfy.kind.${r.kind}`)} · {t('ntfy.priority')}: {t(`ntfy.prio.${r.priority}`)}
                  </small>
                </span>
              </label>
              <span class="nt-rule-actions">
                <button type="button" class="quiet small" disabled={state.busy || !!editing} onClick={() => open(i, r)}>
                  <Pencil />
                  {t('common.edit')}
                </button>
                <button
                  type="button"
                  class="quiet small danger"
                  disabled={state.busy || !!editing}
                  onClick={() => save(rules.filter((_, j) => j !== i))}
                >
                  <Trash2 />
                  {t('common.delete')}
                </button>
              </span>
            </li>
          ))}
        </ul>
      )}
      {editing ? (
        <RuleEditor
          initial={editing.form}
          meters={meters}
          busy={state.busy}
          error={state.error}
          onCancel={() => {
            setEditing(null);
            setState({ busy: false, error: '', done: '' });
          }}
          onSubmit={submitEditor}
        />
      ) : (
        <>
          {full ? (
            <p class="hint">{t('ntfy.limitRules', { n: ntfy.max_rules ?? 24 })}</p>
          ) : (
            <div class="nt-add">
              <label>
                <span>{t('ntfy.kind')}</span>
                <select value={kind} onChange={(e) => setKind(e.currentTarget.value)}>
                  {RULE_KINDS.map((k) => (
                    <option key={k} value={k}>
                      {t(`ntfy.kind.${k}`)}
                    </option>
                  ))}
                </select>
              </label>
              <button type="button" disabled={state.busy || !meters} onClick={() => open(-1, newRule(kind, meters))}>
                <Plus />
                {t('ntfy.addRule')}
              </button>
            </div>
          )}
          {sugg.length > 0 && meters && (
            <div class="nt-suggest">
              <h3>{t('ntfy.suggest')}</h3>
              <ul>
                {sugg.map((s) => (
                  <li key={s.label}>
                    <button type="button" class="quiet small" disabled={state.busy} onClick={() => save([...rules, s.rule])}>
                      <Plus />
                      {s.label}
                    </button>
                  </li>
                ))}
              </ul>
            </div>
          )}
          <Messages error={state.error} done={state.done} />
        </>
      )}
    </>
  );
}

export function NtfyView({ ntfy, reload }) {
  const [meters, setMeters] = useState(null);
  useEffect(() => {
    let alive = true;
    getJson('/api/meters').then(
      (d) => alive && setMeters(d.meters),
      () => alive && setMeters([]),
    );
    return () => {
      alive = false;
    };
  }, []);
  return (
    <>
      <section>
        <NtfySettings ntfy={ntfy} onSaved={reload} />
      </section>
      <section>
        <NtfyRules ntfy={ntfy} meters={meters} onSaved={reload} />
      </section>
    </>
  );
}
