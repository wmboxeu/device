import { afterEach, describe, expect, test, vi } from 'vitest';
import { retryUntilOk } from './retry.js';

afterEach(() => vi.useRealTimers());

describe('retryUntilOk', () => {
  test('ponawia po błędzie aż do skutku, potem przestaje', async () => {
    vi.useFakeTimers();
    let calls = 0;
    const load = vi.fn(async () => {
      calls += 1;
      if (calls < 3) throw new Error('Brak połączenia z urządzeniem.');
      return { drivers: ['amiplus'] };
    });
    const onOk = vi.fn();
    const onError = vi.fn();
    retryUntilOk(load, { onOk, onError, delayMs: 5000 });
    await vi.advanceTimersByTimeAsync(0);
    expect(onError).toHaveBeenCalledTimes(1);
    await vi.advanceTimersByTimeAsync(5000);
    expect(onError).toHaveBeenCalledTimes(2);
    await vi.advanceTimersByTimeAsync(5000);
    expect(onOk).toHaveBeenCalledWith({ drivers: ['amiplus'] });
    await vi.advanceTimersByTimeAsync(20000);
    expect(load).toHaveBeenCalledTimes(3);
  });

  test('po anulowaniu nie pyta ponownie i nie woła onOk', async () => {
    vi.useFakeTimers();
    const load = vi.fn(async () => {
      throw new Error('Brak połączenia z urządzeniem.');
    });
    const onOk = vi.fn();
    const cancel = retryUntilOk(load, { onOk, onError: () => {}, delayMs: 5000 });
    await vi.advanceTimersByTimeAsync(0);
    cancel();
    await vi.advanceTimersByTimeAsync(30000);
    expect(load).toHaveBeenCalledTimes(1);
    expect(onOk).not.toHaveBeenCalled();
  });
});
