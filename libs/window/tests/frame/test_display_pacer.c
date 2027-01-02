/* test_display_pacer.c — the frame-cadence state machine (ADR-0122).
 *
 * Headless: display_pacer.{h,c} has no clock, no platform header, and no
 * allocation, so the whole cadence policy is exercised here without a
 * compositor or a GPU. These tests are the acceptance evidence for the
 * ADR-0122 invariants:
 *
 *   - INV-PACE-01/02: cadence is driven by the display, never by a client
 *     period. A pulse-per-refresh drive paints exactly once per pulse and
 *     honours 60 / 120 / 144 Hz refresh periods without a hardcoded target.
 *
 *   - INV-PACE-03: a non-quiescent tick ALWAYS returns a poll budget of at
 *     least 1 ns, and the schedule never moves backwards. The regression
 *     this pins down is the pre-pacer bug: a run of zero-render skips left
 *     the scheduling baseline frozen at the last *paint*, so
 *     `next_deadline = last_render_ns + period` landed in the past, the poll
 *     budget went to 0, and the loop spun a CPU core at 100%.
 *
 *   - INV-PACE-04: the simulation clock is the compositor's pulse time when
 *     one was delivered, not the wall clock at build time.
 */

#include "frame/display_pacer.h"

#include "optics_test.h"

#define NS_PER_MS 1000000LL
#define NS_PER_S 1000000000LL

#define HZ60_NS 16666667LL
#define HZ120_NS 8333333LL
#define HZ144_NS 6944444LL

/* A baseline "the window is alive" input. Overlays are applied per scenario.
 * Deliberately a *ui-only* host (no cfg->record): that is the configuration
 * that can reach full quiescence, so scenarios that want the low tick or the
 * pulse cadence opt in explicitly. */
static portico_window_pace_inputs base_inputs(int64_t now) {
    return (portico_window_pace_inputs){
        .now_ns = now,
        .refresh_ns = 0,
        .have_pulse_source = true,
        .has_host_content = false,
    };
}

/* Assert the hard postcondition on every decision the pacer can return. */
static void check_no_spin(const portico_window_pace_decision *d, int line) {
    OT_MANUAL_CHECK();
    if (d->action == PORTICO_WINDOW_PACE_QUIESCE) {
        /* Quiesced: the caller blocks (wait 0 == "no deadline"). */
        if (d->wait_timeout_ns != 0) {
            OT_MANUAL_FAIL();
            fprintf(stderr, "FAIL %s:%d: quiesced decision must have wait 0, got %lld\n", __FILE__,
                    line, (long long)d->wait_timeout_ns);
        }
        return;
    }
    if (d->wait_timeout_ns < 1) {
        OT_MANUAL_FAIL();
        fprintf(stderr, "FAIL %s:%d: non-quiescent budget %lld <= 0 (0ms poll spin)\n", __FILE__,
                line, (long long)d->wait_timeout_ns);
    }
}
#define CHECK_NO_SPIN(d) check_no_spin(&(d), __LINE__)

/* ------------------------------------------------------------------ */

static void test_refresh_configuration(void) {
    portico_window_pacer p;
    portico_window_pacer_init(&p);

    /* The 60 Hz default is only a "refresh rate not learned yet" fallback
     * (INV-PACE-02): it must be replaced the moment the display reports. */
    OT_EXPECT(portico_window_pacer_refresh_ns(&p) == PORTICO_WINDOW_PACE_DEFAULT_REFRESH_NS);

    portico_window_pacer_set_refresh(&p, HZ120_NS);
    OT_EXPECT(portico_window_pacer_refresh_ns(&p) == HZ120_NS);

    /* 0 / negative means "unknown" — keep the last known period. */
    portico_window_pacer_set_refresh(&p, 0);
    OT_EXPECT(portico_window_pacer_refresh_ns(&p) == HZ120_NS);
    portico_window_pacer_set_refresh(&p, -1);
    OT_EXPECT(portico_window_pacer_refresh_ns(&p) == HZ120_NS);

    /* Garbage cannot drive the pacer into a spin: clamp to the sane band. */
    portico_window_pacer_set_refresh(&p, 1);
    OT_EXPECT(portico_window_pacer_refresh_ns(&p) == PORTICO_WINDOW_PACE_REFRESH_MIN_NS);
    portico_window_pacer_set_refresh(&p, 60LL * NS_PER_S);
    OT_EXPECT(portico_window_pacer_refresh_ns(&p) == PORTICO_WINDOW_PACE_REFRESH_MAX_NS);
}

/* One paint per compositor pulse, at whatever refresh the display runs. */
static void test_pulse_lockstep(void) {
    const int64_t periods[] = {HZ60_NS, HZ120_NS, HZ144_NS};
    for (size_t k = 0; k < sizeof periods / sizeof periods[0]; k++) {
        const int64_t refresh = periods[k];
        portico_window_pacer p;
        portico_window_pacer_init(&p);
        portico_window_pacer_set_refresh(&p, refresh);

        int paints = 0, skips = 0;
        int64_t t = 0;
        for (int i = 0; i < 240; i++) {
            /* First tick: no pulse outstanding yet, so the pacer grants a
             * draw to make the first commit (which starts the pulse train). */
            portico_window_pace_inputs in = base_inputs(t);
            in.refresh_ns = refresh;
            in.host_animating = true;
            in.has_host_content = true;
            in.input_changed = (i == 0);
            in.pulse_fired = (i != 0);
            in.pulse_time_ns = (i != 0) ? t : 0;
            /* The prior subscription has just fired; a new one is requested
             * as part of this cycle. */
            in.pulse_pending = false;

            portico_window_pace_decision d = portico_window_pacer_tick(&p, &in);
            CHECK_NO_SPIN(d);

            if (i == 0) {
                OT_EXPECT(d.action == PORTICO_WINDOW_PACE_PAINT);
                OT_EXPECT(d.request_pulse);
            } else {
                OT_EXPECT(d.action == PORTICO_WINDOW_PACE_PAINT);
                /* INV-PACE-04: sim time is the pulse time, not "now". */
                OT_EXPECT(d.sim_time_ns == t);
                paints++;
            }
            if (d.action == PORTICO_WINDOW_PACE_SKIP)
                skips++;

            /* Wake-ups that are not a pulse must never publish a frame: with
             * a subscription outstanding the pacer stays in lockstep. */
            portico_window_pace_inputs spurious = base_inputs(t + refresh / 4);
            spurious.refresh_ns = refresh;
            spurious.host_animating = true;
            spurious.pulse_fired = false;
            spurious.pulse_pending = true;
            portico_window_pace_decision s = portico_window_pacer_tick(&p, &spurious);
            CHECK_NO_SPIN(s);
            OT_EXPECT(s.action == PORTICO_WINDOW_PACE_SKIP);
            OT_EXPECT(s.request_pulse);

            t += refresh;
        }
        OT_EXPECT(paints == 239);
        OT_EXPECT(skips == 0);
    }
}

/* INV-PACE-03 regression: a storm of zero-render skips must never produce a
 * non-positive poll budget. Under the pre-pacer schedule this is precisely
 * where `next_deadline` decayed into the past and poll(0) spun. */
static void test_skip_render_storm_never_spins(void) {
    portico_window_pacer p;
    portico_window_pacer_init(&p);
    portico_window_pacer_set_refresh(&p, HZ120_NS);

    int64_t t = 0;
    int paints = 0, skips = 0;
    for (int i = 0; i < 2000; i++) {
        portico_window_pace_inputs in = base_inputs(t);
        in.refresh_ns = HZ120_NS;
        /* The media-host pattern: the cadence must keep running, the canvas
         * content is declared unchanged, nothing is animating. */
        in.frame_policy = PORTICO_WINDOW_FRAME_SKIP;
        in.has_host_content = true;
        in.have_pulse_source = true;
        in.pulse_pending = true; /* a subscription is outstanding */
        in.pulse_fired = (i % 2) == 0;
        in.pulse_time_ns = in.pulse_fired ? t : 0;

        portico_window_pace_decision d = portico_window_pacer_tick(&p, &in);
        CHECK_NO_SPIN(d);
        OT_EXPECT(d.action != PORTICO_WINDOW_PACE_QUIESCE); /* skip-streaming keeps cadence */
        OT_EXPECT(d.request_pulse);
        OT_EXPECT(d.wait_timeout_ns > 0);

        if (d.action == PORTICO_WINDOW_PACE_PAINT)
            paints++;
        else
            skips++;
        t += HZ120_NS;
    }
    OT_EXPECT(paints == 0); /* every declared skip was honoured   */
    OT_EXPECT(skips == 2000);
}

/* A backend with no pulse source must still be display-aligned and spin-free:
 * the timer period is derived from the learned refresh, never hardcoded. */
static void test_timer_fallback_is_display_aligned(void) {
    /* Descending: high refresh (small ns) up to 60 Hz (large ns). */
    const int64_t periods[] = {HZ144_NS, HZ120_NS, HZ60_NS};
    for (size_t k = 0; k < sizeof periods / sizeof periods[0]; k++) {
        const int64_t refresh = periods[k];
        portico_window_pacer p;
        portico_window_pacer_init(&p);
        portico_window_pacer_set_refresh(&p, refresh);

        int64_t t = 0;
        int paints = 0;
        for (int i = 0; i < 200; i++) {
            portico_window_pace_inputs in = base_inputs(t);
            in.refresh_ns = refresh;
            in.have_pulse_source = false; /* no compositor pulse available */
            in.host_animating = true;

            portico_window_pace_decision d = portico_window_pacer_tick(&p, &in);
            CHECK_NO_SPIN(d);
            OT_EXPECT(d.wait_timeout_ns > 0);
            /* Active cadence with no pulse source: exactly one refresh. */
            OT_EXPECT(d.wait_timeout_ns == portico_window_pacer_refresh_ns(&p));
            if (d.action == PORTICO_WINDOW_PACE_PAINT)
                paints++;
            t += d.wait_timeout_ns;
        }
        OT_EXPECT(paints >= 199);
    }
}

/* Caret-only idle: a low-rate tick that is a whole multiple of the refresh,
 * so it cannot beat against the display, and still never spins.
 *
 * Two distinct signals must not be confused (ADR-0151):
 *   - `caret_ticking` is a *level*: a blink clock is live, so the low idle
 *     tick must keep running for the clock to advance. It never paints.
 *   - `chrome_damaged` is the *edge* ui reports on the frame a flip lands:
 *     that frame owes a real paint.
 * The defect this pins is the old contract, where a focused caret reported
 * itself as damage every frame and no host with a text field could quiesce. */
static void test_caret_idle_tick(void) {
    portico_window_pacer p;
    portico_window_pacer_init(&p);
    portico_window_pacer_set_refresh(&p, HZ60_NS);

    int64_t t = 0;
    int paints = 0, ticks = 0;
    int64_t first_wait = 0;
    for (int i = 0; i < 200; i++) {
        /* ui reports damage only on the frames where the phase flipped. */
        bool blink_flip = (i > 0) && (i % 2 == 0);

        portico_window_pace_inputs in = base_inputs(t);
        in.refresh_ns = HZ60_NS;
        in.caret_ticking = true; /* the clock is live: keep the idle tick */
        in.chrome_damaged = blink_flip;

        portico_window_pace_decision d = portico_window_pacer_tick(&p, &in);
        CHECK_NO_SPIN(d);

        if (blink_flip) {
            /* Chrome damage is active cadence: a real frame is published. */
            OT_EXPECT(d.action == PORTICO_WINDOW_PACE_PAINT);
        } else {
            /* Steady state: the blink clock advances, the GPU sleeps. */
            OT_EXPECT(d.action == PORTICO_WINDOW_PACE_SKIP);
            OT_EXPECT(!d.request_pulse); /* caret tick is timer-driven, not pulsed */
            OT_EXPECT(d.wait_timeout_ns > 0);
            /* Display-aligned: an exact multiple of the refresh period. */
            OT_EXPECT(d.wait_timeout_ns % HZ60_NS == 0);
            if (ticks == 0)
                first_wait = d.wait_timeout_ns;
            else
                OT_EXPECT(d.wait_timeout_ns == first_wait);
            ticks++;
        }
        if (d.action == PORTICO_WINDOW_PACE_PAINT)
            paints++;
        t += d.wait_timeout_ns > 0 ? d.wait_timeout_ns : HZ60_NS;
    }
    /* The idle tick is display-aligned: a whole number of 60 Hz refreshes
     * (15 x 16.667 ms ≈ 250 ms), not the literal 250 ms target. */
    OT_EXPECT(first_wait == 15 * HZ60_NS);
    OT_EXPECT(first_wait >= 250 * NS_PER_MS);
    OT_EXPECT(paints == 99);
}

/* No caret clock and no canvas: nothing is pending, so the loop blocks. This
 * is the quiescence a host without focus must reach — and the state the old
 * "caret exists ⇒ damage" contract made unreachable. */
static void test_quiet_caret_quiesces(void) {
    portico_window_pacer p;
    portico_window_pacer_init(&p);
    portico_window_pacer_set_refresh(&p, HZ60_NS);

    int64_t t = 0;
    for (int i = 0; i < 8; i++) {
        portico_window_pace_inputs in = base_inputs(t);
        in.refresh_ns = HZ60_NS;
        in.caret_ticking = false;
        in.has_host_content = false;
        in.chrome_damaged = false;
        portico_window_pace_decision d = portico_window_pacer_tick(&p, &in);
        OT_EXPECT(d.action == PORTICO_WINDOW_PACE_QUIESCE);
        OT_EXPECT(d.wait_timeout_ns == 0);
        t += HZ60_NS;
    }
}

/* A live caret clock is a level, so it must never buy the active-rate cadence:
 * the tick that keeps the clock advancing stays at the idle period. This is
 * what separates "blink the caret" from "render a 120 Hz animation". */
static void test_caret_clock_never_raises_the_cadence(void) {
    portico_window_pacer p;
    portico_window_pacer_init(&p);
    portico_window_pacer_set_refresh(&p, HZ60_NS);

    portico_window_pace_inputs in = base_inputs(0);
    in.refresh_ns = HZ60_NS;
    in.caret_ticking = true;
    in.has_host_content = false;
    in.chrome_damaged = false;

    portico_window_pace_decision d = portico_window_pacer_tick(&p, &in);
    OT_EXPECT(d.action == PORTICO_WINDOW_PACE_SKIP);
    OT_EXPECT(!d.request_pulse);                  /* never subscribes to the pulse train */
    OT_EXPECT(d.wait_timeout_ns == 15 * HZ60_NS); /* the idle period, not the refresh */
}

/* Nothing pending: drop the subscription and block. */
static void test_quiescence(void) {
    portico_window_pacer p;
    portico_window_pacer_init(&p);

    portico_window_pace_inputs in = base_inputs(1000);
    portico_window_pace_decision d = portico_window_pacer_tick(&p, &in);
    OT_EXPECT(d.action == PORTICO_WINDOW_PACE_QUIESCE);
    OT_EXPECT(!d.request_pulse);
    OT_EXPECT(d.wait_timeout_ns == 0);

    /* Stable: repeated ticks stay quiesced. */
    for (int i = 0; i < 10; i++) {
        in.now_ns += 500 * NS_PER_MS;
        d = portico_window_pacer_tick(&p, &in);
        OT_EXPECT(d.action == PORTICO_WINDOW_PACE_QUIESCE);
    }

    /* Input wakes it back into a display-driven cadence. */
    in.now_ns += NS_PER_MS;
    in.input_changed = true;
    d = portico_window_pacer_tick(&p, &in);
    OT_EXPECT(d.action != PORTICO_WINDOW_PACE_QUIESCE);
    OT_EXPECT(d.request_pulse);
    CHECK_NO_SPIN(d);
}

/* Forced conditions outrank every "nothing changed" declaration. */
static void test_forced_paint_precedence(void) {
    portico_window_pacer p;
    portico_window_pacer_init(&p);

    /* SKIP alone: skip honoured, cadence kept. */
    portico_window_pace_inputs in = base_inputs(0);
    in.has_host_content = true;
    in.frame_policy = PORTICO_WINDOW_FRAME_SKIP;
    in.host_animating = true; /* a stale request must not veto the skip  */
    in.pulse_fired = true;
    in.pulse_time_ns = 0;
    in.pulse_pending = false;
    portico_window_pace_decision d = portico_window_pacer_tick(&p, &in);
    OT_EXPECT(d.action == PORTICO_WINDOW_PACE_SKIP);

    /* ...but chrome damage outranks the skip. */
    in.now_ns += HZ60_NS;
    in.chrome_damaged = true;
    in.pulse_fired = true;
    in.pulse_time_ns = in.now_ns;
    d = portico_window_pacer_tick(&p, &in);
    OT_EXPECT(d.action == PORTICO_WINDOW_PACE_PAINT);

    /* ...and so does a discarded swapchain. */
    in.now_ns += HZ60_NS;
    in.chrome_damaged = false;
    in.surface_needs_paint = true;
    in.pulse_fired = true;
    in.pulse_time_ns = in.now_ns;
    d = portico_window_pacer_tick(&p, &in);
    OT_EXPECT(d.action == PORTICO_WINDOW_PACE_PAINT);

    /* A static declaration plus a live animation request is not static:
     * the host announced its content is about to change. */
    portico_window_pacer p2;
    portico_window_pacer_init(&p2);
    portico_window_pace_inputs st = base_inputs(0);
    st.has_host_content = true;
    st.frame_policy = PORTICO_WINDOW_FRAME_STATIC;
    st.pulse_fired = true;
    st.pulse_pending = false;
    OT_EXPECT(portico_window_pacer_tick(&p2, &st).action == PORTICO_WINDOW_PACE_SKIP);
    st.now_ns += HZ60_NS;
    st.host_animating = true;
    st.pulse_fired = true;
    st.pulse_time_ns = st.now_ns;
    OT_EXPECT(portico_window_pacer_tick(&p2, &st).action == PORTICO_WINDOW_PACE_PAINT);
}

/* A ui-only host (no cfg->record) paints on chrome damage and quiesces the
 * moment the chrome stops changing. */
static void test_ui_only_host(void) {
    portico_window_pacer p;
    portico_window_pacer_init(&p);

    portico_window_pace_inputs in = base_inputs(0);
    in.has_host_content = false;
    in.chrome_damaged = true;
    in.pulse_fired = true;
    in.pulse_pending = false;
    OT_EXPECT(portico_window_pacer_tick(&p, &in).action == PORTICO_WINDOW_PACE_PAINT);

    in.now_ns += HZ60_NS;
    in.chrome_damaged = false;
    in.pulse_fired = true;
    in.pulse_time_ns = in.now_ns;
    portico_window_pace_decision d = portico_window_pacer_tick(&p, &in);
    OT_EXPECT(d.action == PORTICO_WINDOW_PACE_QUIESCE);
}

/* The simulation clock never walks backwards, even if a pulse timestamp is
 * stale (a compositor clock that lags the local monotonic clock). */
static void test_sim_clock_monotonic_under_stale_pulses(void) {
    portico_window_pacer p;
    portico_window_pacer_init(&p);
    portico_window_pacer_set_refresh(&p, HZ60_NS);

    int64_t now = 10 * NS_PER_S;
    int64_t last_sim = 0;
    for (int i = 0; i < 500; i++) {
        portico_window_pace_inputs in = base_inputs(now);
        in.refresh_ns = HZ60_NS;
        in.host_animating = true;
        in.pulse_fired = true;
        /* Stale by 5 ms: the pulse clock trails the local clock. */
        in.pulse_time_ns = now - 5 * NS_PER_MS;
        in.pulse_pending = false;
        in.pulse_fired = false; /* no grant: must not regress either */

        portico_window_pace_decision d = portico_window_pacer_tick(&p, &in);
        CHECK_NO_SPIN(d);
        OT_EXPECT(d.sim_time_ns >= now); /* sim falls back to now, never older */
        OT_EXPECT(d.sim_time_ns >= last_sim);
        last_sim = d.sim_time_ns;
        now += HZ60_NS;
    }
}

/* The host's animation request is raised from cfg->record, which a skip
 * iteration never runs. If the pacer treated it as edge-triggered, one
 * lockstep skip would look like "the host stopped animating" and the cadence
 * would collapse to the idle tick in the middle of an animation. */
static void test_animation_request_survives_skips(void) {
    portico_window_pacer p;
    portico_window_pacer_init(&p);
    portico_window_pacer_set_refresh(&p, HZ120_NS);

    int64_t t = 0;

    /* Frame 1: a grant is available, so the frame is produced. The host's
     * record callback asks for the next one. */
    portico_window_pace_inputs in = base_inputs(t);
    in.has_host_content = true;
    in.host_animating = true; /* request raised by the previous paint */
    in.pulse_fired = true;
    in.pulse_time_ns = t;
    in.pulse_pending = false;
    OT_EXPECT(portico_window_pacer_tick(&p, &in).action == PORTICO_WINDOW_PACE_PAINT);
    t += HZ120_NS;

    /* Frame 2: the paint's request has arrived, but the compositor has not
     * granted a frame yet, so this iteration skips. This is where the latch
     * must engage. */
    in = base_inputs(t);
    in.refresh_ns = HZ120_NS;
    in.has_host_content = true;
    in.host_animating = true;
    in.pulse_fired = false;
    in.pulse_pending = true;
    portico_window_pace_decision d = portico_window_pacer_tick(&p, &in);
    CHECK_NO_SPIN(d);
    OT_EXPECT(d.action == PORTICO_WINDOW_PACE_SKIP);
    t += HZ120_NS;

    /* Frames 3..N: paint never ran again, so no fresh request arrives. The
     * latch must keep the display cadence alive rather than let it fall back
     * to the idle tick. */
    for (int i = 0; i < 8; i++) {
        portico_window_pace_inputs skip = base_inputs(t);
        skip.refresh_ns = HZ120_NS;
        skip.has_host_content = true;
        skip.host_animating = false; /* paint did not run: no fresh request */
        skip.pulse_fired = false;
        skip.pulse_pending = true;

        d = portico_window_pacer_tick(&p, &skip);
        CHECK_NO_SPIN(d);
        OT_EXPECT(d.action == PORTICO_WINDOW_PACE_SKIP);
        OT_EXPECT(d.request_pulse);                    /* still subscribed       */
        OT_EXPECT(d.wait_timeout_ns == p.poll_cap_ns); /* not the idle tick      */
        t += HZ120_NS;
    }

    /* The grant finally arrives: the owed frame is produced, retiring the
     * latch. */
    in = base_inputs(t);
    in.refresh_ns = HZ120_NS;
    in.has_host_content = true;
    in.host_animating = false;
    in.pulse_fired = true;
    in.pulse_time_ns = t;
    in.pulse_pending = false;
    OT_EXPECT(portico_window_pacer_tick(&p, &in).action == PORTICO_WINDOW_PACE_PAINT);
    t += HZ120_NS;

    /* Latch retired and no further request: the animation really did stop, so
     * the cadence drops to the display-aligned idle tick. */
    in = base_inputs(t);
    in.refresh_ns = HZ120_NS;
    in.has_host_content = true;
    d = portico_window_pacer_tick(&p, &in);
    CHECK_NO_SPIN(d);
    OT_EXPECT(!d.request_pulse);
    OT_EXPECT(d.wait_timeout_ns % HZ120_NS == 0);
}

/* Host wake deadlines (portico_window_schedule_wake_ms, ADR-0178): the earliest
 * request wins, a zero delay never becomes a busy poll, an indefinite wait is
 * bounded by the deadline, and a reached deadline is consumed exactly once. */
static void test_host_wake_deadline(void) {
    const int64_t ms = 1000000LL;
    int64_t d = 0;
    d = portico_window_wake_merge(d, 1000 * ms, 500);
    OT_EXPECT(d == 1500 * ms);
    d = portico_window_wake_merge(d, 1000 * ms, 800); /* later request: ignored */
    OT_EXPECT(d == 1500 * ms);
    d = portico_window_wake_merge(d, 1100 * ms, 100); /* earlier request: wins */
    OT_EXPECT(d == 1200 * ms);
    OT_EXPECT(portico_window_wake_merge(0, 0, 0) == PORTICO_WINDOW_WAKE_MIN_NS);

    /* No deadline: the wait is untouched (indefinite, due, timed). */
    OT_EXPECT(portico_window_wake_clamp(0, 0, -1) == -1);
    OT_EXPECT(portico_window_wake_clamp(0, 0, 0) == 0);
    OT_EXPECT(portico_window_wake_clamp(0, 0, 7 * ms) == 7 * ms);
    /* Deadline bounds an indefinite or longer wait, never extends a shorter one. */
    OT_EXPECT(portico_window_wake_clamp(1200 * ms, 1000 * ms, -1) == 200 * ms);
    OT_EXPECT(portico_window_wake_clamp(1200 * ms, 1000 * ms, 500 * ms) == 200 * ms);
    OT_EXPECT(portico_window_wake_clamp(1200 * ms, 1000 * ms, 50 * ms) == 50 * ms);
    /* A frame already due stays non-blocking. */
    OT_EXPECT(portico_window_wake_clamp(1200 * ms, 1000 * ms, 0) == 0);
    /* Overdue deadline: a minimal blocking wait, never poll(0). */
    OT_EXPECT(portico_window_wake_clamp(900 * ms, 1000 * ms, -1) == PORTICO_WINDOW_WAKE_MIN_NS);

    OT_EXPECT(portico_window_wake_ns_to_ms_ceil(-5) == -1);
    OT_EXPECT(portico_window_wake_ns_to_ms_ceil(0) == 0);
    OT_EXPECT(portico_window_wake_ns_to_ms_ceil(1) == 1);
    OT_EXPECT(portico_window_wake_ns_to_ms_ceil(2 * ms) == 2);
    OT_EXPECT(portico_window_wake_ns_to_ms_ceil(2 * ms + 1) == 3);

    int64_t pending = 1200 * ms;
    OT_EXPECT(!portico_window_wake_take_due(&pending, 1199 * ms));
    OT_EXPECT(pending == 1200 * ms);
    OT_EXPECT(portico_window_wake_take_due(&pending, 1200 * ms));
    OT_EXPECT(pending == 0);
    OT_EXPECT(!portico_window_wake_take_due(&pending, 5000 * ms)); /* one-shot */
    OT_EXPECT(!portico_window_wake_take_due(nullptr, 0));
}

/* ADR-0187: the pacer names the clock it used. A compositor pulse is
 * COMPOSITOR (or PRESENT when the backend supplied a real presented time); no
 * pulse is WALL. A backend can never make the pacer claim a clock it does not
 * have. */
static void test_time_source_is_named(void) {
    portico_window_pacer p;
    portico_window_pacer_init(&p);
    portico_window_pacer_set_refresh(&p, HZ120_NS);

    portico_window_pace_inputs in = base_inputs(1000000);
    in.refresh_ns = HZ120_NS;
    in.host_animating = true;
    in.have_pulse_source = true;
    in.pulse_fired = true;
    in.pulse_pending = false;
    in.pulse_time_ns = 500000;
    in.time_source = PORTICO_WINDOW_TIME_COMPOSITOR;
    portico_window_pace_decision d = portico_window_pacer_tick(&p, &in);
    OT_EXPECT(d.time_source == PORTICO_WINDOW_TIME_COMPOSITOR);
    OT_EXPECT(d.sim_time_ns == 500000);

    /* A real presented timestamp wins over the pulse instant. */
    p = (portico_window_pacer){};
    portico_window_pacer_init(&p);
    portico_window_pacer_set_refresh(&p, HZ120_NS);
    in = base_inputs(1000000);
    in.refresh_ns = HZ120_NS;
    in.host_animating = true;
    in.have_pulse_source = true;
    in.pulse_fired = true;
    in.pulse_time_ns = 500000;
    in.time_source = PORTICO_WINDOW_TIME_PRESENT;
    d = portico_window_pacer_tick(&p, &in);
    OT_EXPECT(d.time_source == PORTICO_WINDOW_TIME_PRESENT);

    /* No pulse: wall clock, and the pacer says so. */
    p = (portico_window_pacer){};
    portico_window_pacer_init(&p);
    portico_window_pacer_set_refresh(&p, HZ120_NS);
    in = base_inputs(2000000);
    in.refresh_ns = HZ120_NS;
    in.host_animating = true;
    in.have_pulse_source = false;
    in.time_source = PORTICO_WINDOW_TIME_PRESENT; /* ignored without a pulse */
    d = portico_window_pacer_tick(&p, &in);
    OT_EXPECT(d.time_source == PORTICO_WINDOW_TIME_WALL);
    OT_EXPECT(d.sim_time_ns == 2000000);
}

/* Motion events arriving while a compositor pulse is already pending must
 * coalesce instead of forcing mid-frame UI/a11y rebuilds, whereas discrete
 * inputs, geometry changes, poll timeouts, or the pulse itself must run. */
static void test_motion_coalescing_while_pulse_pending(void) {
    /* Pure pointer motion with a pulse in flight -> coalesce. */
    OT_EXPECT(portico_window_pace_coalesce_motion(
        /*pulse_pending=*/true, /*pulse_fired=*/false, /*woke_on_event=*/true,
        /*discrete_input=*/false, /*geometry_changed=*/false, /*host_wake_due=*/false,
        /*animation_requested=*/false));

    /* Pulse arrived -> must build and present. */
    OT_EXPECT(!portico_window_pace_coalesce_motion(true, true, true, false, false, false, false));
    /* No pulse in flight -> must build immediately. */
    OT_EXPECT(!portico_window_pace_coalesce_motion(false, false, true, false, false, false, false));
    /* Poll timed out (stale pulse recovery) -> must not coalesce. */
    OT_EXPECT(!portico_window_pace_coalesce_motion(true, false, false, false, false, false, false));
    /* Discrete input (click/key/scroll) -> must not coalesce. */
    OT_EXPECT(!portico_window_pace_coalesce_motion(true, false, true, true, false, false, false));
    /* Resize / scale change -> must not coalesce. */
    OT_EXPECT(!portico_window_pace_coalesce_motion(true, false, true, false, true, false, false));
    /* Host wake deadline due -> must not coalesce. */
    OT_EXPECT(!portico_window_pace_coalesce_motion(true, false, true, false, false, true, false));
    /* Explicit animation request -> must not coalesce. */
    OT_EXPECT(!portico_window_pace_coalesce_motion(true, false, true, false, false, false, true));
}

static void test_canvas_redraw_replaces_only_a_bufferless_grant(void) {
    portico_window_pacer pacer;
    portico_window_pacer_init(&pacer);
    portico_window_pace_inputs in = base_inputs(HZ120_NS);
    in.has_host_content = true;
    in.frame_policy = PORTICO_WINDOW_FRAME_STATIC;
    in.input_held = true;
    in.pulse_pending = true;
    in.pulse_without_buffer = true;
    portico_window_pace_decision d = portico_window_pacer_tick(&pacer, &in);
    OT_EXPECT(d.action == PORTICO_WINDOW_PACE_SKIP && !d.paint_deferred);

    in.now_ns++;
    in.host_animating = true;
    in.frame_policy = PORTICO_WINDOW_FRAME_SKIP;
    d = portico_window_pacer_tick(&pacer, &in);
    OT_EXPECT(d.action == PORTICO_WINDOW_PACE_SKIP && !d.paint_deferred);
    in.frame_policy = PORTICO_WINDOW_FRAME_STATIC;
    in.now_ns++;
    d = portico_window_pacer_tick(&pacer, &in);
    OT_EXPECT(d.action == PORTICO_WINDOW_PACE_PAINT && !d.paint_deferred && d.request_pulse);

    /* A canvas host that stops skipping replaces an idle bufferless grant even
     * without raising host_animating (e.g. one-shot redraw on focus change). */
    portico_window_pacer one_shot;
    portico_window_pacer_init(&one_shot);
    portico_window_pace_inputs os_in = base_inputs(HZ120_NS);
    os_in.has_host_content = true;
    os_in.frame_policy = PORTICO_WINDOW_FRAME_SKIP;
    os_in.pulse_pending = true;
    os_in.pulse_without_buffer = true;
    d = portico_window_pacer_tick(&one_shot, &os_in);
    OT_EXPECT(d.action == PORTICO_WINDOW_PACE_SKIP && !d.paint_deferred);
    os_in.now_ns++;
    os_in.frame_policy = PORTICO_WINDOW_FRAME_PRESENT;
    os_in.input_held = true;
    d = portico_window_pacer_tick(&one_shot, &os_in);
    OT_EXPECT(d.action == PORTICO_WINDOW_PACE_PAINT && !d.paint_deferred && d.request_pulse);

    /* Input keeps arriving after this paint was published. Its real buffer
     * owns the grant until the compositor acknowledges it. */
    in.pulse_without_buffer = false;
    in.now_ns++;
    d = portico_window_pacer_tick(&pacer, &in);
    OT_EXPECT(d.action == PORTICO_WINDOW_PACE_SKIP && d.paint_deferred && d.wait_timeout_ns > 0);
    in.pulse_fired = true;
    in.pulse_pending = false;
    in.now_ns += HZ120_NS;
    d = portico_window_pacer_tick(&pacer, &in);
    OT_EXPECT(d.action == PORTICO_WINDOW_PACE_PAINT && !d.paint_deferred);
}

/* Win32 drains resize and UI damage once. Its timer must carry a deferred
 * repaint into the next build even if the application becomes static. */
static void check_timer_deferred_resize(portico_window_frame_policy policy) {
    portico_window_pacer pacer;
    portico_window_pacer_init(&pacer);
    portico_window_pace_inputs in = base_inputs(NS_PER_S);
    in.have_pulse_source = false;
    in.has_host_content = true;
    in.refresh_ns = HZ60_NS;
    in.surface_needs_paint = true;
    portico_window_pace_decision d = portico_window_pacer_tick(&pacer, &in);
    OT_REQUIRE(d.action == PORTICO_WINDOW_PACE_SKIP && d.paint_deferred);
    in.now_ns += d.wait_timeout_ns;
    in.surface_needs_paint = d.paint_deferred;
    in.frame_policy = policy;
    d = portico_window_pacer_tick(&pacer, &in);
    OT_EXPECT(d.action == PORTICO_WINDOW_PACE_PAINT && !d.paint_deferred);
    in.now_ns += d.wait_timeout_ns;
    in.surface_needs_paint = false;
    d = portico_window_pacer_tick(&pacer, &in);
    OT_EXPECT(d.action == PORTICO_WINDOW_PACE_SKIP && !d.paint_deferred);
}

/* Only custom content can opt out of a paint. A held button keeps the
 * cadence warm, while a new input edge must reach the display. */
static void test_frame_policy(void) {
    const portico_window_frame_policy policies[] = {PORTICO_WINDOW_FRAME_SKIP,
                                                    PORTICO_WINDOW_FRAME_STATIC};
    for (unsigned k = 0; k < 2; k++) {
        portico_window_pacer p;
        portico_window_pacer_init(&p);
        portico_window_pace_inputs in = base_inputs(NS_PER_S);
        portico_window_frame_policy slot = policies[k];
        in.frame_policy = portico_window_take_frame_policy(&slot);
        OT_EXPECT(in.frame_policy == policies[k]);
        OT_EXPECT(portico_window_take_frame_policy(&slot) == PORTICO_WINDOW_FRAME_PRESENT);
        OT_EXPECT(portico_window_pacer_tick(&p, &in).action == PORTICO_WINDOW_PACE_QUIESCE);
        in.has_host_content = true;
        in.input_held = true;
        in.pulse_fired = true;
        OT_EXPECT(portico_window_pacer_tick(&p, &in).action == PORTICO_WINDOW_PACE_SKIP);
        in.input_changed = true;
        OT_EXPECT(portico_window_pacer_tick(&p, &in).action == PORTICO_WINDOW_PACE_PAINT);
        in.input_changed = false;
        in.chrome_damaged = true;
        OT_EXPECT(portico_window_pacer_tick(&p, &in).action == PORTICO_WINDOW_PACE_PAINT);
    }
}

static void test_active_timer_wakes_from_static(void) {
    portico_window_pacer p;
    portico_window_pacer_init(&p);
    portico_window_pace_inputs in = base_inputs(NS_PER_S);
    in.has_host_content = true;
    in.have_pulse_source = false;
    in.refresh_ns = HZ60_NS;
    in.frame_policy = PORTICO_WINDOW_FRAME_STATIC;
    OT_REQUIRE(portico_window_pacer_tick(&p, &in).wait_timeout_ns > HZ60_NS);
    in.now_ns += NS_PER_MS;
    in.frame_policy = PORTICO_WINDOW_FRAME_SKIP;
    portico_window_pace_decision d = portico_window_pacer_tick(&p, &in);
    OT_EXPECT(d.action == PORTICO_WINDOW_PACE_SKIP && d.wait_timeout_ns == HZ60_NS);
    in.now_ns += NS_PER_MS;
    in.frame_policy = PORTICO_WINDOW_FRAME_PRESENT;
    d = portico_window_pacer_tick(&p, &in);
    OT_EXPECT(d.paint_deferred && d.wait_timeout_ns == HZ60_NS - NS_PER_MS);
    in.now_ns += d.wait_timeout_ns;
    OT_EXPECT(portico_window_pacer_tick(&p, &in).action == PORTICO_WINDOW_PACE_PAINT);
}

int main(void) {
    check_timer_deferred_resize(PORTICO_WINDOW_FRAME_STATIC);
    check_timer_deferred_resize(PORTICO_WINDOW_FRAME_SKIP);
    test_frame_policy();
    test_active_timer_wakes_from_static();
    test_canvas_redraw_replaces_only_a_bufferless_grant();
    test_motion_coalescing_while_pulse_pending();
    test_time_source_is_named();
    test_host_wake_deadline();
    test_refresh_configuration();
    test_pulse_lockstep();
    test_skip_render_storm_never_spins();
    test_timer_fallback_is_display_aligned();
    test_caret_idle_tick();
    test_quiet_caret_quiesces();
    test_caret_clock_never_raises_the_cadence();
    test_quiescence();
    test_forced_paint_precedence();
    test_ui_only_host();
    test_animation_request_survives_skips();
    test_sim_clock_monotonic_under_stale_pulses();
    return OT_REPORT();
}
