import { useCallback, useEffect, useState } from 'preact/hooks';
import { getJson } from './api.js';

/** Pobiera path od razu i co intervalMs (pomija, gdy karta jest w tle). */
export function usePoll(path, intervalMs) {
  const [data, setData] = useState(null);
  const [error, setError] = useState('');

  const reload = useCallback(
    () =>
      getJson(path).then(
        (d) => {
          setData(d);
          setError('');
        },
        (e) => setError(e.message),
      ),
    [path],
  );

  useEffect(() => {
    reload();
    const t = setInterval(() => {
      if (!document.hidden) reload();
    }, intervalMs);
    return () => clearInterval(t);
  }, [reload, intervalMs]);

  return { data, error, reload };
}
