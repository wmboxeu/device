// Ten sam kształt co history_json w components/wmbox/history_views.cpp.
// Wspólne dla history.test.js i ui.test.jsx.
export const h = {
  id: '20202020', unit: 'kwh', tariffs: true, period: 'days',
  dates: ['2026-12-12', '2026-12-13', '2026-12-14', '2026-12-15', '2026-12-16'],
  state: [[100, null, null, 130, 120], [60, null, null, 75, 70], [40, null, null, 55, 50]],
  use: [[null, null, null, 30, null], [null, null, null, 15, null], [null, null, null, 15, null]],
  since: [null, null, null, '2026-12-13', null],
  current: { date: '2026-12-17', state: [121, 70.5, 50.5], use: [1, 0.5, 0.5], since: null },
};
