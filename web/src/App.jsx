import { useEffect, useRef, useState } from 'preact/hooks';
import { ChartColumn, ClipboardList, Gauge, Languages, Menu, Plug, Settings, ShieldAlert, Wifi as WifiIcon, X } from 'lucide-preact';
import { usePoll } from './usePoll.js';
import { LANGUAGES, setLocale, t, useLocale } from './i18n.js';
import { MARK_PATH } from './mark.js';
import { Readings } from './tabs/Readings.jsx';
import { History } from './tabs/History.jsx';
import { Meters } from './tabs/Meters.jsx';
import { Integrations } from './tabs/Integrations.jsx';
import { Wifi } from './tabs/Wifi.jsx';
import { System } from './tabs/System.jsx';

// label to getter: tekst w bieżącym języku w chwili użycia
const tab = (id, key, Icon, View) => ({ id, Icon, View, get label() { return t(key); } });

export const TABS = [
  tab('odczyty', 'tab.readings', Gauge, Readings),
  tab('historia', 'tab.history', ChartColumn, History),
  tab('liczniki', 'tab.meters', ClipboardList, Meters),
  tab('integracje', 'tab.integrations', Plug, Integrations),
  tab('wifi', 'tab.wifi', WifiIcon, Wifi),
  tab('system', 'tab.system', Settings, System),
];

function useHash() {
  const [hash, setHash] = useState(() => location.hash.slice(1));
  useEffect(() => {
    const onChange = () => setHash(location.hash.slice(1));
    addEventListener('hashchange', onChange);
    return () => removeEventListener('hashchange', onChange);
  }, []);
  return hash;
}

export function Mark() {
  return (
    <svg class="mark" viewBox="0 0 64 64" aria-hidden="true">
      <path d={MARK_PATH} />
    </svg>
  );
}

// Otwarte menu zamyka klik poza nagłówkiem i Escape (fokus wraca wtedy na przycisk).
function useMenuDismiss(open, setOpen, headerRef, buttonRef) {
  useEffect(() => {
    if (!open) return undefined;
    const onPointer = (e) => {
      if (!headerRef.current.contains(e.target)) setOpen(false);
    };
    const onKey = (e) => {
      if (e.key !== 'Escape') return;
      setOpen(false);
      buttonRef.current.focus();
    };
    document.addEventListener('pointerdown', onPointer);
    document.addEventListener('keydown', onKey);
    return () => {
      document.removeEventListener('pointerdown', onPointer);
      document.removeEventListener('keydown', onKey);
    };
  }, [open]);
}

/** Ikona języków (jak na landing) z listą języków: natywny select rozciągnięty na ikonę, więc na telefonie otwiera systemową listę. */
export function LanguageSwitch() {
  const code = useLocale();
  return (
    <label class="lang">
      <Languages aria-hidden="true" />
      <span class="lang-code" aria-hidden="true">
        {code.toUpperCase()}
      </span>
      <span class="sr-only">{t('lang.label')}</span>
      <select value={code} onChange={(e) => setLocale(e.currentTarget.value)}>
        {LANGUAGES.map(([c, name]) => (
          <option key={c} value={c} lang={c}>
            {name}
          </option>
        ))}
      </select>
    </label>
  );
}

// Nagłówek: logo, a po prawej przycisk menu z nazwą bieżącej sekcji. Lista sekcji rozwija się pod paskiem.
export function TopBar({ tabs, current, open = false, onToggle, onPick, headerRef, buttonRef }) {
  return (
    <header class="top" ref={headerRef}>
      <div class="top-in">
        <span class="brand">
          <Mark />
          wmbox
        </span>
        <div class="top-right">
          <LanguageSwitch />
          <button
            ref={buttonRef}
            type="button"
            class="menu-btn"
            aria-expanded={open ? 'true' : 'false'}
            aria-controls="menu"
            onClick={onToggle}
          >
            <span class="menu-cur">{current.label}</span>
            <span class="sr-only">{t('nav.menuSuffix')}</span>
            {open ? <X /> : <Menu />}
          </button>
        </div>
        <nav id="menu" class="menu" aria-label={t('nav.sections')} hidden={!open}>
          <ul>
            {tabs.map((t) => (
              <li key={t.id}>
                <a href={`#${t.id}`} aria-current={t.id === current.id ? 'page' : undefined} onClick={onPick}>
                  <t.Icon />
                  {t.label}
                </a>
              </li>
            ))}
          </ul>
        </nav>
      </div>
    </header>
  );
}

export function PasswordBanner({ status }) {
  if (!status || status.password_set) return null;
  return (
    <p class="banner">
      <ShieldAlert />
      <span>
        {t('banner.open')} <a href="#system">{t('banner.setPassword')}</a>
      </span>
    </p>
  );
}

export function App() {
  useLocale();  // zmiana języka przerysowuje cały panel
  const hash = useHash();
  const [tabId, sub = ''] = hash.split('/');  // „integracje/ha”: sekcja i podstrona
  const tab = TABS.find((t) => t.id === tabId) || TABS[0];
  const status = usePoll('/api/status', 10000);
  const [open, setOpen] = useState(false);
  const header = useRef(null);
  const button = useRef(null);
  useMenuDismiss(open, setOpen, header, button);
  // zmiana sekcji (także przyciskiem Wstecz) zamyka menu
  useEffect(() => setOpen(false), [tab.id]);

  return (
    <>
      <TopBar
        tabs={TABS}
        current={tab}
        open={open}
        onToggle={() => setOpen((o) => !o)}
        onPick={() => setOpen(false)}
        headerRef={header}
        buttonRef={button}
      />
      <div class="page">
        <PasswordBanner status={status.data} />
        <main>
          <tab.View status={status.data} reloadStatus={status.reload} sub={sub} />
        </main>
      </div>
    </>
  );
}
