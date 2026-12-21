import { useEffect, useRef, useState } from 'preact/hooks';
import { Download } from 'lucide-preact';
import { ErrorText } from '../ui.jsx';
import uPlot from 'uplot';
import 'uplot/dist/uPlot.min.css';
import { getJson } from '../api.js';
import { usePoll } from '../usePoll.js';
import { fwText } from '../fwmsg.js';
import { formatNumber, monthShort, t, useLocale } from '../i18n.js';
import { amountText, mediaInfo, unitText } from '../format.js';
import { chartData, csvUrl, historyNotice, tableRows } from '../history.js';

const DAY = 86400;
const CHART_HEIGHT = 220;
const START_DAYS = 31;  // start wykresu dni: ostatni miesiąc, reszta po oddaleniu (dwuklik)

// Data nie łamie się na myślnikach; "dziś (do teraz)" łamie się tylko przed nawiasem.
function periodCell(label) {
  const open = label.indexOf(' (');
  if (open < 0) return <span class="nowrap">{label}</span>;
  return (
    <>
      {label.slice(0, open + 1)}
      <span class="nowrap">{label.slice(open + 1)}</span>
    </>
  );
}

export function HistoryTable({ history, months }) {
  const rows = tableRows(history, months);
  const unit = unitText(history.unit);
  const head = (text) => (unit ? `${text} [${unit}]` : text);
  return (
    <table class="history">
      <thead>
        <tr>
          <th scope="col">{t(months ? 'history.month' : 'history.day')}</th>
          <th scope="col" class="num">
            {head(t('history.use'))}
          </th>
          <th scope="col" class="num">
            {head(t('history.state'))}
          </th>
        </tr>
      </thead>
      <tbody>
        {rows.map((r) => (
          <tr key={r.label}>
            <th scope="row">
              {periodCell(r.label)}
              {r.note && <small class="note">{r.note}</small>}
            </th>
            <td class="num">
              {amountText(r.use[0], history.unit)}
              {history.tariffs && (Number.isFinite(r.use[1]) || Number.isFinite(r.use[2])) && (
                <small class="tariffs">
                  <span>T1 {amountText(r.use[1], history.unit)}</span>
                  <span>T2 {amountText(r.use[2], history.unit)}</span>
                </small>
              )}
            </td>
            <td class="num">{amountText(r.state[0], history.unit)}</td>
          </tr>
        ))}
      </tbody>
    </table>
  );
}

function useDarkScheme() {
  const query = typeof matchMedia === 'function' ? matchMedia('(prefers-color-scheme: dark)') : null;
  const [dark, setDark] = useState(() => !!query?.matches);
  useEffect(() => {
    if (!query) return undefined;
    const onChange = () => setDark(query.matches);
    query.addEventListener('change', onChange);
    return () => query.removeEventListener('change', onChange);
  }, []);
  return dark;
}

function tickLabel(ts, months) {
  const d = new Date(ts * 1000);
  return months ? `${monthShort(d.getUTCMonth())} ${d.getUTCFullYear()}` : `${d.getUTCDate()}.${d.getUTCMonth() + 1}`;
}

function chartOptions(history, months, tone, width) {
  const css = getComputedStyle(document.documentElement);
  const color = (name) => css.getPropertyValue(name).trim();
  const font = `12px ${getComputedStyle(document.body).fontFamily}`;
  const base = color(`--${tone}`);
  const light = color(`--${tone}-2`);
  const muted = color('--muted');
  const line = color('--line');
  const step = months ? 28 * DAY : DAY;
  const half = months ? 15 * DAY : DAY / 2;
  const bars = uPlot.paths.bars({ size: [0.72, 48], align: 0 });
  const { top } = chartData(history);
  // bez kursora legenda pokazuje ostatni zamknięty okres
  const last = history.dates.length - 1;
  const amount = (arr) => (u, v, si, i) => amountText(arr[i ?? last], history.unit);
  const barSeries = (label, fill, value) => ({ label, fill, stroke: fill, width: 0, paths: bars, points: { show: false }, value });

  const series = [{ label: t(months ? 'history.seriesMonth' : 'history.seriesDay'), value: (u, v, si, i) => history.dates[i ?? last] }];
  if (history.tariffs) {
    // T2 to widoczna część słupka "razem" ponad T1; legenda pokazuje wartości stref, nie sumy
    series.push(
      { label: t('history.seriesAll'), stroke: 'transparent', width: 0, paths: () => null, points: { show: false }, value: amount(top) },
      barSeries('T2', light, amount(history.use[2])),
      barSeries('T1', base, amount(history.use[1])),
    );
  } else {
    series.push(barSeries(t('history.seriesUse'), base, amount(history.use[0])));
  }

  return {
    width,
    height: CHART_HEIGHT,
    tzDate: (ts) => uPlot.tzDate(new Date(ts * 1e3), 'Etc/UTC'),
    scales: {
      x: { time: true, range: (u, min, max) => [min - half, max + half] },
      // słupki zawsze od zera
      y: { range: (u, min, max) => uPlot.rangeNum(0, max > 0 ? max : 1, 0.1, true) },
    },
    series,
    axes: [
      {
        font,
        stroke: muted,
        grid: { show: false },
        ticks: { stroke: line },
        // co najmniej jeden okres między podpisami
        space: (u, ai, min, max, dim) => Math.max(44, (dim / Math.max(1, (max - min) / DAY)) * (step / DAY)),
        values: (u, splits) => splits.map((s) => tickLabel(s, months)),
      },
      {
        font,
        stroke: muted,
        grid: { stroke: line, width: 1 },
        ticks: { show: false },
        values: (u, splits) => splits.map((v) => formatNumber(v)),
      },
    ],
  };
}

function HistoryChart({ history, months, tone }) {
  const box = useRef(null);
  const dark = useDarkScheme();
  const locale = useLocale();  // opisy wykresu powstają przy tworzeniu, więc zmiana języka tworzy go od nowa

  useEffect(() => {
    const el = box.current;
    const { x, top, bottom } = chartData(history);
    const data = history.tariffs ? [x, top, top, bottom] : [x, top];
    const plot = new uPlot(chartOptions(history, months, tone, el.clientWidth), data, el);
    if (!months && x.length > START_DAYS) {
      plot.setScale('x', { min: x[x.length - START_DAYS] - DAY / 2, max: x[x.length - 1] + DAY / 2 });
    }
    const resize = new ResizeObserver(() => plot.setSize({ width: el.clientWidth, height: CHART_HEIGHT }));
    resize.observe(el);
    return () => {
      resize.disconnect();
      plot.destroy();
    };
  }, [history, months, tone, dark, locale]);

  return (
    <figure class="history-chart">
      <div ref={box} />
      <figcaption class="muted">{t('history.chartHelp')}</figcaption>
    </figure>
  );
}

export function History({ status }) {
  const meters = usePoll('/api/meters', 30000);
  const [picked, setPicked] = useState('');
  const [months, setMonths] = useState(false);
  const [history, setHistory] = useState(null);
  const [error, setError] = useState('');

  const list = meters.data?.meters ?? [];
  const meter = list.find((m) => m.id === picked) || list[0];
  const id = meter?.id ?? '';
  const period = months ? 'months' : 'days';

  useEffect(() => {
    if (!id) return undefined;
    let current = true;
    setHistory(null);
    setError('');
    getJson(`/api/history?id=${encodeURIComponent(id)}&period=${period}`).then(
      (h) => current && setHistory(h),
      (e) => current && setError(e.message),
    );
    return () => {
      current = false;
    };
  }, [id, period]);

  const notice = meters.data
    ? historyNotice({ meters: list, timeValid: status?.time_valid ?? true, history, months })
    : '';
  const hasDays = history && history.dates.length > 0;

  return (
    <section>
      <div class="section-head">
        <h1>{t('history.title')}</h1>
        {hasDays && (
          <a class="button quiet" href={csvUrl(id, period)} download>
            <Download />
            {t('history.csv')}
          </a>
        )}
      </div>
      {status?.history_error && <ErrorText alert>{fwText(status.history_error)}</ErrorText>}
      {!meters.data && <p class="muted">{meters.error || t('common.loading')}</p>}
      {list.length > 0 && (
        <div class="history-controls">
          <label class="inline">
            <span>{t('history.meter')}</span>
            <select value={id} onChange={(e) => setPicked(e.currentTarget.value)}>
              {list.map((m) => (
                <option key={m.id} value={m.id}>
                  {m.name ? `${m.name} (${m.id})` : m.id}
                </option>
              ))}
            </select>
          </label>
          <div class="seg" role="group" aria-label={t('history.period')}>
            <button type="button" aria-pressed={!months} onClick={() => setMonths(false)}>
              {t('history.days')}
            </button>
            <button type="button" aria-pressed={months} onClick={() => setMonths(true)}>
              {t('history.months')}
            </button>
          </div>
        </div>
      )}
      {notice && <p class="empty muted">{notice}</p>}
      {error && <ErrorText>{error}</ErrorText>}
      {list.length > 0 && !history && !error && <p class="muted">{t('common.loading')}</p>}
      {hasDays && <HistoryChart history={history} months={months} tone={mediaInfo(meter.media).tone} />}
      {history && (hasDays || history.current) && <HistoryTable history={history} months={months} />}
    </section>
  );
}
