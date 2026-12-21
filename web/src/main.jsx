import { render } from 'preact';
import { App } from './App.jsx';
import { initialLocale, setLocale } from './i18n.js';
import './style.css';

// język wybiera się przed pierwszym rysowaniem, żeby panel nie mignął po polsku; błąd pobrania = polski
setLocale(initialLocale(), { persist: false }).finally(() => render(<App />, document.getElementById('app')));
