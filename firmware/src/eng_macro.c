/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 bemily (FIENDBOX) */
/* MACRO: Plaits-inspired multi-model macro oscillator (8 fixed-point engines, 0 extra RAM). */
enum { MC_VA, MC_FOLD, MC_FM2, MC_HARM, MC_CHORD, MC_VOWEL, MC_SWARM, MC_BELL };

static const char *const N_MACRO_MODEL[] = {
    "VA", "FOLD", "FM2", "HARM", "CHORD", "VOWEL", "SWARM", "BELL"
};

static const int16_t MC_CHORDS[8][3] = {
    {3 * 16, 7 * 16, 12 * 16}, {3 * 16, 7 * 16, 10 * 16},
    {5 * 16, 7 * 16, 12 * 16}, {3 * 16, 6 * 16, 9 * 16},
    {4 * 16, 8 * 16, 12 * 16}, {7 * 16, 12 * 16, 19 * 16},
    {12 * 16, 24 * 16, -12 * 16}, {4 * 16, 7 * 16, 11 * 16},
};

static const uint16_t MC_FM_RAT[8] = {128, 256, 384, 512, 362, 543, 768, 1024};

static void macro_note_on(track_t *t, voice_t *v)
{
    (void)t;
    v->ph[0] = 0; v->ph[1] = 0x15555555u; v->ph[2] = 0x2AAAAAAAu;
    v->s[0] = v->s[1] = 0;
    if (!v->s[2]) v->s[2] = 0x13579BDF + (int32_t)v->age;
    v->s[3] = 0x40000000; v->s[4] = 0x55555555; v->s[5] = 0x6AAAAAAA;
    v->s[6] = 0; v->s[7] = 0;
}

static void macro_render(track_t *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    const int16_t *p = t->p;
    uint32_t model = (uint32_t)p[P_E0] & 7u;
    int32_t harm = clamp(p[P_E1], 0, 127);
    int32_t timb = clamp(p[P_E2] + (m->shape >> 8), 0, 127);
    int32_t morph = clamp(p[P_E3] + (m->shape >> 9), 0, 127);
    int32_t sub = clamp(p[P_E4], 0, 127), drift = clamp(p[P_E5], 0, 127);
    int32_t drive = clamp(p[P_E6], 0, 127), lpg = clamp(p[P_E7], 0, 127);

    uint32_t rnd = noise32(&v->s[2]);
    int32_t d_off = drift ? (((int32_t)(rnd & 0xFFu) - 128) * drift) >> 8 : 0;
    uint32_t inc0 = m->inc + (uint32_t)((int32_t)(m->inc >> 12) * d_off);
    uint32_t inc_sub = inc0 >> 1, inc1 = inc0, inc2 = inc0, inc3 = inc0;

    if (model == MC_VA || model == MC_SWARM) {
        int32_t det = 1 + ((harm * 48) >> 7);
        inc1 = inc0 + (inc0 >> 11) * (uint32_t)det;
        inc2 = inc0 - (inc0 >> 11) * (uint32_t)det;
        inc3 = inc0 + (inc0 >> 10) * (uint32_t)det;
    } else if (model == MC_FM2 || model == MC_BELL) {
        uint32_t r = MC_FM_RAT[(uint32_t)(harm >> 4) & 7u];
        inc1 = (inc0 >> 8) * r;
        inc2 = (inc0 >> 8) * (r + (uint32_t)(morph >> 1));
    } else if (model == MC_CHORD) {
        const int16_t *iv = MC_CHORDS[(uint32_t)(harm >> 4) & 7u];
        inc1 = pitch_inc(m->pitch16 + iv[0]);
        inc2 = pitch_inc(m->pitch16 + iv[1]);
        inc3 = pitch_inc(m->pitch16 + iv[2]);
    } else if (model == MC_VOWEL) {
        inc1 = pitch_inc((48 + (harm >> 2) + (timb >> 3)) * 16);
        inc2 = pitch_inc((64 + (harm >> 2) + ((127 - timb) >> 2)) * 16);
    }

    int32_t env_q15 = m->envq15;
    tsvf_t flt;
    tsvf_coef(&flt, (lpg << 8) + m->cutoff - (80 << 8) + (((127 - lpg) * env_q15) >> 7), 24 + (timb >> 2));
    int32_t ic1 = v->s[0], ic2 = v->s[1], drv_g = 32768 + (drive * 768);
    uint32_t ph0 = v->ph[0], ph1 = v->ph[1], ph2 = v->ph[2];
    uint32_t ph3 = (uint32_t)v->s[3], ph4 = (uint32_t)v->s[4], ph5 = (uint32_t)v->s[5];
    uint32_t phs = (uint32_t)v->s[6], pw = (uint32_t)(8 + morph) << 24;

    for (uint32_t i = 0; i < n; i++) {
        int32_t sig = 0;
        ph0 += inc0; ph1 += inc1; ph2 += inc2; ph3 += inc3; phs += inc_sub;
        switch (model) {
        case MC_VA: {
            int32_t saw = (osc_saw(ph0, inc0) + osc_saw(ph1, inc1)) >> 1;
            int32_t pls = osc_pulse(ph2, inc2, pw);
            sig = saw + (((pls - saw) * timb) >> 7);
            break;
        }
        case MC_FOLD: {
            int32_t base = osc_sine(ph0) + (((osc_tri(ph0) - osc_sine(ph0)) * morph) >> 7);
            int32_t x = ((base + ((harm - 64) << 7)) * (32 + timb * 3)) >> 5;
            while (x > 32767 || x < -32768) x = x > 32767 ? 65534 - x : -65536 - x;
            sig = x;
            break;
        }
        case MC_FM2: {
            int32_t mod = osc_sine(ph1 + (uint32_t)(((v->s[7] * morph) >> 9) << 16));
            v->s[7] = mod;
            sig = osc_sine(ph0 + (uint32_t)((mod * ((timb * 28) >> 1)) << 11));
            break;
        }
        case MC_HARM: {
            int32_t odd = (osc_sine(ph0) + ((osc_sine(ph0 * 3u) * timb) >> 7) + ((osc_sine(ph0 * 5u) * morph) >> 7)) >> 1;
            int32_t even = (((osc_sine(ph0 * 2u) * (127 - harm)) >> 7) + ((osc_sine(ph0 * 4u + (uint32_t)(morph << 23)) * harm) >> 7)) >> 1;
            sig = (odd + even) >> 1;
            break;
        }
        case MC_CHORD: {
            int32_t w0 = osc_sine(ph0) + (((osc_saw(ph0, inc0) - osc_sine(ph0)) * morph) >> 7);
            int32_t w1 = osc_sine(ph1) + (((osc_saw(ph1, inc1) - osc_sine(ph1)) * morph) >> 7);
            int32_t w2 = osc_sine(ph2) + (((osc_saw(ph2, inc2) - osc_sine(ph2)) * morph) >> 7);
            int32_t w3 = osc_sine(ph3) + (((osc_saw(ph3, inc3) - osc_sine(ph3)) * morph) >> 7);
            sig = (timb > 64 ? (w1 + w2 + w3 + (w0 >> 1)) : (w0 + w1 + w2 + (w3 >> 1))) >> 2;
            break;
        }
        case MC_VOWEL: {
            if (ph0 < inc0) { ph1 = 0; ph2 = 0; }
            int32_t win = 32767 - (int32_t)(ph0 >> 17);
            int32_t choir = osc_saw(ph0 + (uint32_t)(morph << 22), inc0) >> 2;
            sig = ((mulq15(osc_sine(ph1), win) * 3 + mulq15(osc_sine(ph2), win) * 2) >> 2) + ((choir * morph) >> 7);
            v->s[7] += (sig - v->s[7]) >> 8;
            sig -= v->s[7];
            break;
        }
        case MC_SWARM: {
            ph4 += inc0 - (inc0 >> 10) * (uint32_t)(1 + (harm >> 2));
            ph5 += inc0 + (inc0 >> 9) * (uint32_t)(1 + (harm >> 3));
            int32_t s5 = osc_saw(ph0, inc0) + osc_saw(ph1, inc1) + osc_saw(ph2, inc2) + osc_saw(ph3, inc3) + osc_saw(ph4, inc0);
            sig = (s5 / 5) + ((osc_pulse(ph5, inc0, pw) * morph) >> 8);
            break;
        }
        default: {
            int32_t m1 = osc_sine(ph1), m2 = osc_sine(ph2);
            int32_t car = osc_sine(ph0 + (uint32_t)(((m1 + m2) * ((timb * env_q15) >> 11)) << 10));
            sig = (car + ((m2 * morph) >> 8)) >> 1;
            break;
        }
        }
        if (sub) sig += (osc_sine(phs) * sub) >> 8;
        if (drive) sig = softclip((sig * drv_g) >> 15);
        sig = tsvf_lp(&flt, sig, &ic1, &ic2);
        int32_t y = (((sig * env_q15) >> 15) * VOICE_FS) >> 15;
        out[2 * i] += y; out[2 * i + 1] += y;
    }
    v->ph[0] = ph0; v->ph[1] = ph1; v->ph[2] = ph2;
    v->s[0] = ic1; v->s[1] = ic2;
    v->s[3] = (int32_t)ph3; v->s[4] = (int32_t)ph4; v->s[5] = (int32_t)ph5; v->s[6] = (int32_t)phs;
}

static const preset_t MACRO_PRESETS[] = {
    {"PLAITS LEAD", {MC_VA, 36, 72, 48, 40, 18, 25, 88}, {4, 72, 105, 35}, 25, 1, FX(10, 0, 35, 30), PAT(4)},
    {"WEST FOLD",   {MC_FOLD, 64, 96, 54, 65, 12, 35, 76}, {0, 65, 85, 25}, 30, 1, FX(15, 0, 20, 20), PAT(2)},
    {"2OP BELL",    {MC_FM2, 48, 84, 30, 0, 8, 10, 95}, {0, 92, 0, 85}, 0, 0, FX(0, 20, 30, 65), PAT(7)},
    {"ADDITIVE",    {MC_HARM, 70, 80, 60, 35, 22, 10, 84}, {65, 90, 115, 90}, 15, 0, FX(0, 60, 25, 80), PAT(5)},
    {"DARK CHORD",  {MC_CHORD, 16, 40, 68, 30, 15, 20, 72}, {12, 78, 95, 55}, 20, 0, FX(0, 30, 30, 60), PAT(14)},
    {"CHOIR FORM",  {MC_VOWEL, 52, 64, 75, 25, 28, 12, 80}, {70, 95, 115, 95}, 10, 0, FX(0, 70, 20, 85), PAT(5)},
    {"SUPERSWARM",  {MC_SWARM, 82, 90, 64, 50, 24, 30, 92}, {18, 85, 115, 65}, 15, 0, FX(0, 85, 25, 75), PAT(5)},
    {"IRON PLUCK",  {MC_BELL, 80, 100, 45, 20, 10, 28, 68}, {0, 58, 0, 45}, 35, 0, FX(12, 0, 25, 45), PAT(3)},
};

static const engine_t ENG_MACRO = {
    .name = "MACRO", .page_title = {"MACRO", "GATE"},
    .edit = {
        {"MODEL", F_ENUM, 0, 7, 0, N_MACRO_MODEL, 0}, {"HARM",  F_PCT, 0, 127, 48, 0, 0},
        {"TIMBR", F_PCT, 0, 127, 64, 0, 0}, {"MORPH", F_PCT, 0, 127, 48, 0, 0},
        {"SUB",   F_PCT, 0, 127, 30, 0, 0}, {"DRIFT", F_PCT, 0, 127, 15, 0, 0},
        {"DRIVE", F_PCT, 0, 127, 20, 0, 0}, {"LPG",   F_PCT, 0, 127, 85, 0, 0},
    },
    .presets = MACRO_PRESETS, .npresets = NELEM(MACRO_PRESETS),
    .note_on = macro_note_on, .render = macro_render, .knob = {P_E2, P_E3, P_E1, P_E7},
};
