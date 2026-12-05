"""Reference model of the relay's protection logic (utils/source/functions.c).

The integration tests feed the same packet stream to this model and to the
real relay, then compare the events. Keep the constants and the arithmetic in
step with functions.h / functions.c: a change there must be mirrored here.

It also gives the closed-form IEC trip time, so the tests can check the model
itself against the standard curve and not only the C code against the model.
"""

from dataclasses import dataclass, field

EPS = 1e-6
TIMESTAMP_TO_SEC = 1e-3     # timestamps are milliseconds
DT_LIM = 2000               # ms; longer gaps reset the 51 accumulator


@dataclass
class Params:
    pickup50: float = 50.0
    dropout50: float = 0.95
    pickup51: float = 10.0
    tms: float = 0.5
    k: float = 0.14         # IEC 60255 standard inverse
    alpha: float = 0.02
    k_reset: float = 13.5


DEFAULT = Params()


def iec_trip_time(m, p=DEFAULT):
    """Seconds to trip at a constant multiple m of the 51 pickup."""
    if m <= 1.0:
        return float('inf')
    return p.k * p.tms / (m ** p.alpha - 1.0)


def iec_reset_time(m, p=DEFAULT):
    """Seconds for a full accumulator to drain at a constant m < 1."""
    return p.k_reset * p.tms / (1.0 - m * m)


@dataclass
class _State:
    acc: float = 0.0
    last_ts: int = 0
    initialized: bool = False
    t50: bool = False
    t51: bool = False


@dataclass
class RelayModel:
    """Per-IED state machine; mirrors worker_loop + evaluate_overcurrent_protection."""
    params: Params = field(default_factory=Params)
    states: dict = field(default_factory=dict)

    def _f50(self, rms, was):
        p = self.params
        if rms >= p.pickup50:
            return True
        ratio = p.dropout50 if 0.0 < p.dropout50 <= 1.0 else 1.0
        return was and rms >= ratio * p.pickup50

    def _f51(self, rms, dt_sec, st):
        p = self.params
        if p.pickup51 <= 0.0:
            st.acc = 0.0
            return False
        m = rms / p.pickup51
        if m - 1.0 <= EPS:
            if p.k_reset > 0.0 and st.acc > 0.0:
                denom = max(1.0 - m * m, EPS)
                st.acc -= dt_sec / (p.k_reset * p.tms / denom)
                st.acc = max(st.acc, 0.0)
            else:
                st.acc = 0.0
            return False
        st.acc += dt_sec / (p.k * p.tms / (m ** p.alpha - 1.0))
        if st.acc >= 1.0 - EPS:
            st.acc = 1.0
            return True
        return False

    def feed(self, mcu_id, ts, rms):
        """Process one packet. Returns a list of (function, event, ts) edges."""
        st = self.states.setdefault(mcu_id, _State())
        if st.initialized and ts <= st.last_ts:
            return []                       # older or duplicate: dropped
        was50, was51 = st.t50, st.t51
        st.t50 = self._f50(rms, st.t50)
        if not st.initialized:
            st.last_ts, st.initialized = ts, True
        else:
            dt = ts - st.last_ts
            st.last_ts = ts
            if dt > DT_LIM:
                st.acc, st.t51 = 0.0, False
            elif dt > 0:
                st.t51 = self._f51(rms, dt * TIMESTAMP_TO_SEC, st)
        out = []
        if st.t50 != was50:
            out.append((50, 'start' if st.t50 else 'end', ts))
        if st.t51 != was51:
            out.append((51, 'start' if st.t51 else 'end', ts))
        return out


def expected_events(packets, params=DEFAULT):
    """{mcu_id: [(function, event, ts), ...]} for a list of packet dicts,
    in the order the relay would receive them."""
    model = RelayModel(params)
    out = {}
    for p in packets:
        for ev in model.feed(p['id'], p['ts'], p['current']):
            out.setdefault(p['id'], []).append(ev)
    return out
