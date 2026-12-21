// Wspólne piktogramy (Lucide) i komunikaty z ikoną.
import { CircleAlert, CircleCheck, Droplet, Flame, Gauge, Hourglass, TriangleAlert, Zap } from 'lucide-preact';

const MEDIA_ICONS = { el: Zap, water: Droplet, heat: Flame, other: Gauge };

/** Piktogram rodzaju licznika w jego kolorze (kolor z klasy tone-* rodzica). */
export function MediaIcon({ tone }) {
  const Icon = MEDIA_ICONS[tone] || Gauge;
  return <Icon class="media-icon" />;
}

/** Piktogram stanu licznika: odbiera, czeka albo problem do naprawienia. */
export function StatusIcon({ status }) {
  if (status === 'ok') return <CircleCheck />;
  if (status === 'waiting') return <Hourglass />;
  return <TriangleAlert />;
}

/** Błąd z ikoną. alert: ogłoś od razu czytnikowi ekranu (błąd po akcji użytkownika). */
export function ErrorText({ children, alert = false }) {
  return (
    <p class="error" role={alert ? 'alert' : undefined}>
      <CircleAlert />
      <span>{children}</span>
    </p>
  );
}

/** Potwierdzenie albo informacja z ikoną (domyślnie ptaszek). */
export function Notice({ children, icon: Icon = CircleCheck, class: cls = '' }) {
  return (
    <p class={`notice ${cls}`.trim()} role="status">
      <Icon />
      <span>{children}</span>
    </p>
  );
}

/** Komunikaty jednego formularza: błąd z API (role="alert") albo potwierdzenie. */
export function FormMessages({ error, done }) {
  return (
    <>
      {error && <ErrorText alert>{error}</ErrorText>}
      {done && <Notice>{done}</Notice>}
    </>
  );
}

/** Nazwa techniczna łamie się po „_”, nie w środku słowa. */
export const breakable = (name) =>
  name.split('_').flatMap((part, i) => (i === 0 ? [part] : [<wbr key={i} />, '_' + part]));
