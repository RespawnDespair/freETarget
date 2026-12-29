// Talks to a target. It keeps the state; this only fetches it, twice a second while the page is visible.
const EVERY = 500, LOST_AFTER = 3000;

// base: '' for the target this page comes from, '//address' for the one next to it.
export function connect(base) {
  let refresh = () => {};

  async function ask(path, options = {}) {
    const r = await fetch(base + path, { ...options, signal: AbortSignal.timeout(options.patience ?? 2500), cache: 'no-store' });
    if (r.status === 204) return null;
    if (!r.ok && r.status !== 400) throw new Error(`status ${r.status}`);
    return r.json();
  }

  // Returns null when it worked, otherwise the code of what went wrong.
  async function act(what, more = {}) {
    try {
      const answer = await ask('/api/action', { method: 'POST', body: JSON.stringify({ do: what, ...more }), patience: 6000 });
      refresh();
      return answer.ok ? null : answer.error;
    } catch {
      return 'connection';
    }
  }

  // Returns a function that ends it.
  function follow(onState, onConnection) {
    let rev = 0, heard = Date.now(), timer = 0, busy = false, again = false, ended = false;

    async function look() {
      clearTimeout(timer);
      if (ended) return;
      if (busy) { again = true; return; }
      busy = true;
      try {
        const state = await ask(`/api/state?rev=${rev}`);
        if (ended) return;
        heard = Date.now();
        onConnection(true);
        if (state) {
          await onState(state);
          rev = state.rev;                        // only now: when showing it failed, it is asked again
          if (!state.clock) act('time', { epoch_ms: Date.now() });
        }
      } catch (e) {
        if (!ended && Date.now() - heard > LOST_AFTER) onConnection(false);
      }
      busy = false;
      if (!document.hidden) timer = setTimeout(look, again ? 0 : EVERY);
      again = false;
    }
    const awake = () => { if (!document.hidden) { heard = Date.now(); look(); } };
    refresh = look;
    document.addEventListener('visibilitychange', awake);
    look();
    return () => { ended = true; clearTimeout(timer); document.removeEventListener('visibilitychange', awake); };
  }
  return { ask, act, follow };
}
