import { useState } from 'preact/hooks';
import { ErrorText, Notice } from './ui.jsx';

/** Formularz z jednym działaniem: run() zwraca tekst sukcesu albo rzuca Error. */
export function useAction() {
  const [state, setState] = useState({ busy: false, error: '', done: '' });
  async function run(fn) {
    setState({ busy: true, error: '', done: '' });
    try {
      setState({ busy: false, error: '', done: await fn() });
    } catch (err) {
      setState({ busy: false, error: err.message, done: '' });
    }
  }
  const messages = (
    <>
      {state.error && <ErrorText alert>{state.error}</ErrorText>}
      {state.done && <Notice>{state.done}</Notice>}
    </>
  );
  return [state, run, messages];
}
