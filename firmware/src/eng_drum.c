/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments
 * Copyright (C) 2026 Juan Ignacio Antonucci (Juan Jiant)
 * Copyright (C) 2026 bemily (FIENDBOX) */
/* DRUM: DRUM-X (drumx_voice.c, from JIANT FM): a kit of 8 synthesized lanes, KICK, SNARE, CLAP, HAT CL, HAT OP,
 * TOM, RIM, BELL, each with two patches A and B and a MORPH between them. */
#include "drumx_voice.c"

/* Dungeon kits appended to DX_KITS for FIENDBOX's CRYPT KIT (index 9) and TOMB DRUMS (index 10) */
static const dx_kit_t DX_CRYPT_KIT = {
    {
        {DX_MODE(DXW_SINE, DXF_LP, 1) | DX_DRIVE | (DXM_LONG << 5), {4, 68, 96, 16, 48}, {8, 96, 112, 24, 84}},   /* FRAME */
        {DX_MODE(DXW_BELL, DXF_BP, 0), {34, 42, 62, 96, 98}, {40, 28, 76, 118, 82}},                             /* ROPE */
        {DX_MODE(DXW_METAL, DXF_BP, 0), {54, 18, 56, 120, 96}, {48, 12, 68, 127, 84}},                           /* SLAP */
        {DX_MODE(DXW_METAL, DXF_BP, 0), {92, 0, 28, 108, 106}, {100, 0, 18, 120, 116}},                          /* SHAKR */
        {DX_MODE(DXW_BELL, DXF_HP, 0), {96, 0, 78, 92, 112}, {104, 0, 92, 108, 122}},                            /* JINGL */
        {DX_MODE(DXW_SINE, DXF_LP, 1) | (DXM_LONG << 5), {22, 48, 88, 14, 32}, {28, 72, 102, 22, 54}},           /* TIMP */
        {DX_MODE(DXW_BELL, DXF_HP, 1), {58, 16, 18, 22, 54}, {65, 30, 26, 36, 70}},                              /* STICK */
        {DX_MODE(DXW_BELL, DXF_BP, 1), {50, 0, 84, 38, 66}, {54, 0, 98, 50, 80}},                                /* GONG */
    },
    {0, 10, 4, 9, 12, 0, 4, 14}, {0, 0, 0, 0, 0, 0, 0, 0},
};

#define DX_TOTAL_KITS (DX_NKIT + 2u)

typedef struct {
    dx_voice_t x;                /* the hit */
    uint8_t owner;               /* the voice playing the lane: index + 1, 0 = none */
    int8_t st;                   /* its semitones from the lane's pitch (the GM map) */
    uint8_t pad;
} drum_lane_t;

ENG_MEM_FITS("DRUM", sizeof(drum_lane_t) * DV_NLANE);
static uint8_t drum_mute[NPART];
static uint8_t dx_active_kit = 0xFF;

static void dx_kit_load(uint32_t k)
{
    uint32_t idx = k % DX_TOTAL_KITS;
    const dx_kit_t *K = idx < DX_NKIT ? &DX_KITS[idx] : &DX_CRYPT_KIT;
    memcpy(dx_kit, K->lane, sizeof dx_kit);
    memcpy(dx_lay, K->lay, sizeof dx_lay);
    dx_hands = idx >= DX_NKIT ? 6u : 0u;
    dx_tone = idx >= DX_NKIT ? 0x24u : 0u;
    dx_active_kit = (uint8_t)idx;
}

/* General MIDI notes 35..81 -> the lane (DV_*) and semitones from its pitch */
static const int8_t DRUM_GM[47][2] = {
    {DV_KICK, -2}, {DV_KICK, 0}, {DV_RIM, 0}, {DV_SNARE, 0}, {DV_CLAP, 0}, {DV_SNARE, 2},             /* 35 */
    {DV_TOM, -7}, {DV_HATC, 0}, {DV_TOM, -4}, {DV_HATC, -2}, {DV_TOM, 0}, {DV_HATO, 0},               /* 41 */
    {DV_TOM, 3}, {DV_TOM, 5}, {DV_BELL, 0}, {DV_TOM, 8}, {DV_BELL, -3}, {DV_BELL, 2},                 /* 47 */
    {DV_BELL, 5}, {DV_HATC, 5}, {DV_BELL, 4}, {DV_BELL, 0}, {DV_BELL, 1}, {DV_RIM, -12},              /* 53 */
    {DV_BELL, -2}, {DV_TOM, 10}, {DV_TOM, 7}, {DV_TOM, 5}, {DV_TOM, 5}, {DV_TOM, 0},                  /* 59 */
    {DV_TOM, 10}, {DV_TOM, 7}, {DV_BELL, 7}, {DV_BELL, 3}, {DV_HATC, 3}, {DV_HATC, 7},                /* 65 */
    {DV_RIM, 7}, {DV_RIM, 5}, {DV_HATC, -4}, {DV_HATC, -6}, {DV_RIM, 0}, {DV_RIM, -4},                /* 71 */
    {DV_RIM, -7}, {DV_TOM, 12}, {DV_TOM, 8}, {DV_BELL, 12}, {DV_BELL, 12},                            /* 77 */
};

static const uint8_t DRUM_LANE_NOTE[NLANE] = {36, 38, 39, 42, 46, 45, 37, 56};

static uint32_t drum_lane(uint32_t note)
{
    uint32_t n = note >= 35u && note <= 81u ? note : 36u + (note + 120u - 36u) % 12u;
    return (uint32_t)DRUM_GM[n - 35u][0];
}

static const char *drum_lane_name(const track_t *t, uint32_t l)
{
    static const char *const N[NLANE] = {"KICK", "SNARE", "CLAP", "HATCL", "HATOP", "TOM", "RIM", "BELL"};
    static const char *const CR[NLANE] = {"FRAME", "ROPE", "SLAP", "SHAKR", "JINGL", "TIMP", "STICK", "GONG"};
    l &= NLANE - 1u;
    if (t->preset >= DX_NKIT)
        return CR[l];
    return N[l];
}

static const char *drum_lane_abbr(const track_t *t, uint32_t l)
{
    static const char *const N[NLANE] = {"BD", "SD", "CP", "CH", "OH", "TM", "RS", "CB"};
    static const char *const CR[NLANE] = {"FD", "RO", "SL", "SH", "JN", "TI", "ST", "GO"};
    l &= NLANE - 1u;
    if (t->preset >= DX_NKIT)
        return CR[l];
    return N[l];
}

static uint32_t step_lanes(const step_t *s)
{
    uint32_t m = 0, i;
    if (s->time != ST_NOTE)
        return 0;
    for (i = 0; i < s->n && i < 4u; i++)
        m |= 1u << drum_lane(s->note[i]);
    return m | s->hit;
}

static uint32_t step_accents(const step_t *s) { return s->flags & SF_ACCENT ? step_lanes(s) : s->acc & step_lanes(s); }

static void step_to_grid(step_t *s)
{
    uint32_t i, k = 0;
    if (s->time != ST_NOTE)
        return;
    for (i = 0; i < s->n && i < 4u; i++) {
        uint32_t l = drum_lane(s->note[i]);
        if (s->note[i] == DRUM_LANE_NOTE[l])
            s->hit |= (uint8_t)(1u << l);
        else
            s->note[k++] = s->note[i];
    }
    for (i = k; i < 4u; i++)
        s->note[i] = 0;
    s->n = (uint8_t)k;
    if (!k && (s->flags & SF_ACCENT)) {
        s->acc |= s->hit;
        s->flags &= (uint8_t)~SF_ACCENT;
    }
}

static drum_lane_t *drum_kit_of(const track_t *t)
{
    return t >= &trk[0] && t < &trk[NPART] ? (drum_lane_t *)ENG_MEM(t - trk) : 0;
}

static drum_lane_t *drum_lane_of(track_t *t, const voice_t *v)
{
    drum_lane_t *K = drum_kit_of(t), *L;
    uint32_t i = (uint32_t)(v - t->v);
    if (!K || i >= NVOICE)
        return 0;
    L = &K[(uint32_t)v->s[0] & (DV_NLANE - 1u)];
    return L->owner == i + 1u ? L : 0;
}

static voice_t *drum_reuse(track_t *t, uint32_t note)
{
    drum_lane_t *K = drum_kit_of(t);
    uint32_t lane = drum_lane(note), owner = K ? K[lane].owner : 0;
    voice_t *v;
    if (!owner || owner > NVOICE)
        return 0;
    v = &t->v[owner - 1u];
    return v->active && (uint32_t)v->s[0] == lane ? v : 0;
}

static void drum_note_on(track_t *t, voice_t *v)
{
    drum_lane_t *K = drum_kit_of(t), *L;
    uint32_t i = (uint32_t)(v - t->v), n, lane;
    if (!K || i >= NVOICE)
        return;
    if (dx_active_kit != (t->preset % DX_TOTAL_KITS))
        dx_kit_load(t->preset);
    n = v->note >= 35u && v->note <= 81u ? v->note : 36u + (v->note + 120u - 36u) % 12u;
    lane = (uint32_t)DRUM_GM[n - 35u][0];
    L = &K[(uint32_t)v->s[0] & (DV_NLANE - 1u)];
    if (L->owner == i + 1u)
        L->owner = 0;
    L = &K[lane];
    L->st = DRUM_GM[n - 35u][1];
    L->owner = (uint8_t)(i + 1u);
    v->s[0] = (int32_t)lane;
    v->env_out = v->vel * 258;
    v->env = 1 << 24;
    dx_trigger(&L->x);
    if (lane == DV_HATC && K[DV_HATO].x.live)
        dx_choke(&K[DV_HATO].x);
}

static int32_t drum_amp(track_t *t, voice_t *v, int32_t adsr)
{
    const drum_lane_t *L = drum_lane_of(t, v);
    (void)adsr;
    if (!v->active)
        return 0;
    if (!L || (!L->x.live && !L->x.trig)) {
        v->active = v->gate = 0;
        v->stage = 0;
        v->env = 0;
        return 0;
    }
    v->env = 1 << 24;
    return 32767;
}

static void drum_render(track_t *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    const int16_t *p = t->p;
    drum_lane_t *L = drum_lane_of(t, v);
    int32_t y[CTL], drv = p[P_E7], g = 0, mk = 0;
    uint32_t lane = (uint32_t)v->s[0] & (DV_NLANE - 1u);
    int32_t lv = clamp(p[P_LN0 + lane], 0, 127);
    uint32_t i;
    vmod_t ml;
    if (!L)
        return;
    if (lane == DV_BELL)
        lv = lv * 100 / 127;
    if (lv < 127) {
        int32_t gl = lv * lv * 2 + (lv * lv >> 6);
        ml.amp0 = (m->amp0 >> 4) * gl >> 11;
        ml.amp1 = (m->amp1 >> 4) * gl >> 11;
        m = &ml;
    }
    if (n > CTL)
        n = CTL;
    dx_run(&dx_kit[lane], &L->x, p[P_E0], L->st * 16 + (p[P_E1] - 64) * 3,
           p[P_E3] - 64, p[P_E2] - 64, p[P_E4] - 64, p[P_E6], p[P_E5], y, n);
    if ((drum_mute[(uint32_t)(t - trk) % NPART] >> lane) & 1u)
        return;
    if (drv > 0) {
        g = 4096 + drv * 3 * 4096 / 127;
        mk = (int32_t)((19661u << 15) / (uint32_t)softclip((19661 * g) >> 12));
    }
    for (i = 0; i < n; i++) {
        int32_t s = y[i], o;
        if (g)
            s = (softclip((clamp(s, -131071, 131071) * g) >> 12) * mk) >> 15;
        s = soft_knee(s, 24000);
        o = voice_amp(s + (s >> 2), m, i) << 1;
        out[i] += o;
    }
}

static int32_t drum_keys(const track_t *t, uint32_t k)
{
    (void)t;
    return clamp(29 + (int32_t)k, 0, 127);
}


/* {MORPH, TUNE, TONE, DECAY, NOISE, FM ENV, FOLD, DRIVE} */
static const preset_t DRUM_PRESETS[] = {
    {"DRUM KIT", DRUM_KIT_E, {0, 100, 127, 100}, 0, 0, FX(0, 0, 0, 20), PAT(12)},
    {"909 CLUB", {60, 64, 76, 64, 64, 0, 0, 10}, {0, 100, 127, 100}, 0, 0, FX(0, 0, 0, 16), PAT(12)},
    {"808 BOOM", {58, 60, 56, 76, 60, 0, 0, 0}, {0, 100, 127, 100}, 0, 0, FX(0, 0, 0, 24), PAT(12)},
    {"LOFI DUST", {70, 64, 50, 54, 76, 0, 0, 20}, {0, 100, 127, 100}, 0, 0, FX(8, 0, 0, 18), PAT(12)},
    {"INDUSTRIAL", {72, 66, 88, 70, 74, 20, 0, 40}, {0, 100, 127, 100}, 0, 0, FX(16, 0, 10, 30), PAT(12)},
    {"ACOUSTIC", {56, 64, 58, 62, 64, 0, 0, 0}, {0, 100, 127, 100}, 0, 0, FX(0, 0, 0, 34), PAT(12)},
    {"DUB ROOTS", {60, 60, 52, 70, 60, 0, 0, 0}, {0, 100, 127, 100}, 0, 0, FX(0, 0, 18, 36), PAT(12)},
    {"TECHNO RAW", {66, 64, 80, 62, 66, 10, 0, 30}, {0, 100, 127, 100}, 0, 0, FX(10, 0, 0, 14), PAT(12)},
    {"BREAKS", {62, 66, 72, 62, 70, 0, 0, 10}, {0, 100, 127, 100}, 0, 0, FX(4, 0, 0, 22), PAT(12)},
    {"CRYPT KIT", {64, 64, 64, 64, 64, 24, 16, 20}, {0, 100, 127, 100}, 0, 0, FX(0, 0, 0, 70), PAT(22)},
    {"TOMB DRUMS", {84, 48, 50, 72, 64, 30, 24, 32}, {0, 100, 127, 100}, 0, 0, FX(0, 0, 0, 90), PAT(22)},
};

static const engine_t ENG_DRUM = {
    .name = "DRUM",
    .page_title = {"KIT", "KIT 2"},
    .edit = {
{"MORPH", F_PCT, 0, 127, 64, 0, 0},
{"TUNE", F_PCT, 0, 127, 64, 0, 0},
{"TONE", F_PCT, 0, 127, 64, 0, 0},
{"DECAY", F_PCT, 0, 127, 64, 0, 0},
{"NOISE", F_PCT, 0, 127, 64, 0, 0},
{"FM ENV", F_PCT, 0, 127, 0, 0, 0},
{"FOLD", F_PCT, 0, 127, 0, 0, 0},
{"DRIVE", F_PCT, 0, 127, 0, 0, 0},
},
.presets = DRUM_PRESETS,
.npresets = NELEM(DRUM_PRESETS),
.note_on = drum_note_on,
.render = drum_render,
.amp = drum_amp,
.knob = {P_E1, P_E2, P_E3, P_E4},
.poly = DV_NLANE,
.oneshot = 1,
.keys = drum_keys,
.mem = sizeof(drum_lane_t) * DV_NLANE,
};
