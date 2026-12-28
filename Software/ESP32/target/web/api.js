// Talks to the target. It keeps the state; this only fetches it, twice a second while the page is visible.
const EVERY = 500, LOST_AFTER = 3000;

export async function ask(path, options = {}) {
  const r = await fetch(path, { ...options, signal: AbortSignal.timeout(options.patience ?? 2500), cache: 'no-store' });
  if (r.status === 204) return null;
  if (!r.ok && r.status !== 400) throw new Error(`status ${r.status}`);
  return r.json();
}

// Returns null when it worked, otherwise the code of what went wrong.
export async function act(what, more = {}) {
  try {
    const answer = await ask('/api/action', { method: 'POST', body: JSON.stringify({ do: what, ...more }), patience: 6000 });
    refresh();
    return answer.ok ? null : answer.error;
  } catch {
    return 'connection';
  }
}

let refresh = () => {};

export function follow(onState, onConnection) {
  let rev = 0, heard = Date.now(), timer = 0, busy = false, again = false;

  async function look() {
    clearTimeout(timer);
    if (busy) { again = true; return; }
    busy = true;
    try {
      const state = await ask(`/api/state?rev=${rev}`);
      heard = Date.now();
      onConnection(true);
      if (state) {
        await onState(state);
        rev = state.rev;                        // only now: when showing it failed, it is asked again
        if (!state.clock) act('time', { epoch_ms: Date.now() });
      }
    } catch (e) {
      if (Date.now() - heard > LOST_AFTER) onConnection(false);
    }
    busy = false;
    if (!document.hidden) timer = setTimeout(look, again ? 0 : EVERY);
    again = false;
  }
  refresh = look;
  document.addEventListener('visibilitychange', () => { if (!document.hidden) { heard = Date.now(); look(); } });
  look();
}
