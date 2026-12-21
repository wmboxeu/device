/**
 * Woła load() aż się uda: po błędzie onError i kolejna próba za delayMs, po sukcesie onOk i koniec.
 * Dla danych pobieranych raz (np. lista sterowników): urządzenie przy wielu połączeniach naraz
 * potrafi zamknąć jedno z nich, a jednorazowe zapytanie bez ponowienia zostawiłoby pustą listę.
 * Zwraca funkcję anulującą (do sprzątania w useEffect).
 */
export function retryUntilOk(load, { onOk, onError, delayMs }) {
  let cancelled = false;
  let timer = null;
  const attempt = () => {
    load().then(
      (data) => {
        if (!cancelled) onOk(data);
      },
      (err) => {
        if (cancelled) return;
        onError(err);
        timer = setTimeout(attempt, delayMs);
      },
    );
  };
  attempt();
  return () => {
    cancelled = true;
    clearTimeout(timer);
  };
}
