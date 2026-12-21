import { Clock, Plus, Signal, TriangleAlert } from 'lucide-preact';
import { usePoll } from '../usePoll.js';
import { formatNumber, t } from '../i18n.js';
import { ErrorText, MediaIcon, StatusIcon } from '../ui.jsx';
import { ageText, mediaInfo, registerDigits, statusText, unitText } from '../format.js';

function Cells({ chars, cls }) {
  return [...chars].map((c, i) => (
    <span key={i} class={cls}>
      {c}
    </span>
  ));
}

/** Liczydło jak w liczniku: całość w ciemnych okienkach, część ułamkowa na czerwono. */
export function Register({ value, unit }) {
  const d = registerDigits(value, unit);
  const u = unitText(unit);
  return (
    <p class="register" aria-label={`${value} ${u}`.trim()}>
      <span class="reg-int" aria-hidden="true">
        <Cells chars={d.lead} cls="cell lead" />
        <Cells chars={d.int} cls="cell" />
      </span>
      {d.frac && (
        <span class="reg-frac" aria-hidden="true">
          <Cells chars={d.frac} cls="cell" />
        </span>
      )}
      {u && <span class="reg-unit">{u}</span>}
    </p>
  );
}

function fieldValue(v) {
  if (typeof v === 'number') return formatNumber(v, { maximumFractionDigits: 3 });
  if (v === null || v === undefined) return '';
  return String(v);
}

export function MeterReading({ meter }) {
  const media = mediaInfo(meter.media);
  const ok = meter.main !== null;
  return (
    <article class={`reading tone-${media.tone}`}>
      <div class="reading-head">
        <h2>
          <MediaIcon tone={media.tone} />
          {meter.name || meter.id}
        </h2>
        {meter.media && <span class="kind">{media.label}</span>}
      </div>
      {ok ? <Register value={meter.main.value} unit={meter.main.unit} /> : (
        <p class={`reading-state st-${meter.status}`}>
          <StatusIcon status={meter.status} />
          {statusText(meter.status)}
        </p>
      )}
      <p class="meta">
        <span>
          <Clock />
          {ageText(meter.age_s)}
        </span>
        {meter.telegrams > 0 && (
          <span>
            <Signal />
            {t('reading.signal', { rssi: meter.rssi })}
          </span>
        )}
        {ok && meter.status !== 'ok' && (
          <span class="warn">
            <TriangleAlert />
            {statusText(meter.status)}
          </span>
        )}
      </p>
      {meter.fields && (
        <details class="fields">
          <summary>{t('reading.allFields')}</summary>
          <table>
            <tbody>
              {Object.entries(meter.fields).map(([k, v]) => (
                <tr key={k}>
                  <th scope="row">{k}</th>
                  <td>{fieldValue(v)}</td>
                </tr>
              ))}
            </tbody>
          </table>
        </details>
      )}
    </article>
  );
}

export function Readings() {
  const { data, error } = usePoll('/api/meters', 5000);
  if (!data) return <p class="muted">{error || t('common.loading')}</p>;
  if (data.meters.length === 0) {
    return (
      <section class="empty">
        <h1>{t('reading.emptyTitle')}</h1>
        <p>{t('reading.emptyText')}</p>
        <p>
          <a class="button" href="#liczniki">
            <Plus />
            {t('common.addMeter')}
          </a>
        </p>
      </section>
    );
  }
  return (
    <section class="readings">
      {error && <ErrorText>{error}</ErrorText>}
      {data.meters.map((m) => (
        <MeterReading key={m.id} meter={m} />
      ))}
    </section>
  );
}
