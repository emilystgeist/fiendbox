/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments
 * Copyright (C) 2026 Juan Ignacio Antonucci (Juan Jiant)
 * Copyright (C) 2026 bemily (FIENDBOX) */
/* DRUM-X host test (src/drumx_voice.c + src/eng_drum.c) */
#include <math.h>
#include <stdarg.h>
#define main hostsim_main
#include "hostsim.c"
#undef main

static int fails;
static void check(const char *what, int ok, const char *fmt, ...)
{
    printf("drum_test: %-62s %s", what, ok ? "ok" : "FAIL");
    if (fmt) {
        va_list ap;
        va_start(ap, fmt);
        printf("  (");
        vprintf(fmt, ap);
        printf(")");
        va_end(ap);
    }
    printf("\n");
    fails += !ok;
}

#define MAXN (FS * 3u)
static int32_t buf[MAXN];
static const uint8_t NOTE[8] = {36, 38, 39, 42, 46, 45, 37, 56};
static void render_mono(int32_t *dst, uint32_t n)
{
    uint32_t i;
    int32_t o[2 * CTL];
    for (i = 0; i < n; i += CTL) {
        uint32_t m = n - i < CTL ? n - i : CTL, j;
        mix_block(o, m);
        for (j = 0; j < m; j++)
            dst[i + j] = (o[2u * j] + o[2u * j + 1u]) >> 1;
    }
}
static void setup_drum(uint32_t preset)
{
    uint32_t i;
    host_tracks_init();
    trk[0].eng_req = trk[0].engine = ENGI_DRUM;
    trk[0].preset = (uint8_t)preset;
    for (i = 0; i < 8u; i++)
        trk[0].p[P_E0 + i] = ENG_DRUM.presets[preset].e[i];
    eng_mem_claim(&trk[0]);
    trk[0].p[P_REV] = 0;
    trk[0].p[P_DLY] = 0;
    trk[0].p[P_CHRD] = 0;
    song.g[G_TAPE] = 0;
}

static uint32_t zcross(const int32_t *x, uint32_t a, uint32_t b)
{
    uint32_t i, c = 0;
    for (i = a + 1u; i < b; i++)
        if ((x[i - 1u] < 0 && x[i] >= 0) || (x[i - 1u] >= 0 && x[i] < 0))
            c++;
    return c;
}

static double rms_win(const int32_t *x, uint32_t a, uint32_t b)
{
    uint32_t i;
    double s = 0.0;
    for (i = a; i < b; i++) {
        double v = x[i] / 32768.0;
        s += v * v;
    }
    return sqrt(s / (double)(b - a));
}

static uint32_t voices_on(const track_t *t)
{
    uint32_t i, n = 0;
    for (i = 0; i < NVOICE; i++)
        n += t->v[i].active != 0;
    return n;
}


int main(void)
{
    uint32_t l, k, i;

    /* 1. All 8 lanes sound, stay within full scale, low DC, and auto-free within 3s */
    for (l = 0; l < 8u; l++) {
        int32_t pk = 0;
        int64_t sum = 0;
        setup_drum(0);
        trk_note_on(&trk[0], NOTE[l], 127);
        render_mono(buf, MAXN);
        for (i = 0; i < MAXN; i++) {
            int32_t a = buf[i] < 0 ? -buf[i] : buf[i];
            if (a > pk)
                pk = a;
            sum += buf[i];
        }
        double dc = pk ? fabs((double)sum / (double)MAXN) / (double)pk : 0.0;
        check(drum_lane_name(&trk[0], l), pk > 1000 && pk < 32767 && dc < 0.02 && voices_on(&trk[0]) == 0u,
              "peak %d, dc %.3f, voices %u", pk, dc, voices_on(&trk[0]));
    }

    /* 2. MORPH 0 vs 127 produces distinct timbres */
    {
        double r0, r1, diff = 0.0;
        setup_drum(0);
        trk[0].p[P_E0] = 0;
        trk_note_on(&trk[0], 36, 127);
        render_mono(buf, FS / 2u);
        r0 = rms_win(buf, 0, FS / 2u);
        int32_t ref[FS / 2u];
        memcpy(ref, buf, sizeof ref);

        setup_drum(0);
        trk[0].p[P_E0] = 127;
        trk_note_on(&trk[0], 36, 127);
        render_mono(buf, FS / 2u);
        r1 = rms_win(buf, 0, FS / 2u);
        for (i = 0; i < FS / 2u; i++)
            diff += fabs((double)(buf[i] - ref[i])) / 32768.0;
        diff /= (double)(FS / 2u);
        check("MORPH 0 vs 127 renders distinct kick", diff > 0.01 && r0 > 0.01 && r1 > 0.01, "diff %.4f", diff);
    }

    /* 3. TUNE +12 semitones doubles tom pitch; kick pitch envelope sweeps downward */
    {
        uint32_t z_lo, z_hi, z_early, z_late;
        setup_drum(0);
        trk[0].p[P_E0] = 0;
        trk_note_on(&trk[0], 45, 127);
        render_mono(buf, FS / 4u);
        z_lo = zcross(buf, FS / 50u, FS / 10u);

        setup_drum(0);
        trk[0].p[P_E0] = 0;
        trk[0].p[P_E1] = 115; /* ~+12 st */
        trk_note_on(&trk[0], 45, 127);
        render_mono(buf, FS / 4u);
        z_hi = zcross(buf, FS / 50u, FS / 10u);

        setup_drum(0);
        trk_note_on(&trk[0], 36, 127);
        render_mono(buf, FS / 4u);
        z_early = zcross(buf, 0, FS / 50u);
        z_late = zcross(buf, FS / 10u, FS / 10u + FS / 50u);

        check("TUNE up raises pitch and kick pitch envelope sweeps down",
              z_hi > z_lo * 16u / 10u && z_early > z_late, "z_lo %u z_hi %u, kick %u->%u", z_lo, z_hi, z_early, z_late);
    }

    /* 4. Closed hat chokes open hat */
    {
        double before, after;
        setup_drum(0);
        trk_note_on(&trk[0], 46, 127);
        render_mono(buf, FS / 20u);
        before = rms_win(buf, FS / 40u, FS / 20u);
        trk_note_on(&trk[0], 42, 127);
        render_mono(buf, FS / 20u);
        after = rms_win(buf, FS / 40u, FS / 20u);
        check("closed hat chokes open hat", before > 0.02 && after < before * 0.4, "before %.4f after %.4f", before, after);
    }

    /* 5. All factory kits (including CRYPT KIT) render cleanly */
    for (k = 0; k < ENG_DRUM.npresets; k++) {
        int32_t pk = 0;
        setup_drum(k);
        for (l = 0; l < 8u; l++)
            trk_note_on(&trk[0], NOTE[l], 110);
        render_mono(buf, FS / 2u);
        for (i = 0; i < FS / 2u; i++) {
            int32_t a = buf[i] < 0 ? -buf[i] : buf[i];
            if (a > pk)
                pk = a;
        }
        check(ENG_DRUM.presets[k].name, pk > 2000 && pk < 32767, "peak %d", pk);
    }

    printf("drum_test: %d failures\n", fails);
    return fails ? 1 : 0;
}



