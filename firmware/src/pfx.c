/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments
 * Copyright (C) 2026 Juan Ignacio Antonucci (Juan Jiant) */
/* PFX (JIANT, FELUCCA-TONIC-SPEC.md fase 7): live MIDI Punch-In FX of the FX layer. */
static uint8_t pfx_in;                /* a repeat's own note-on (pfx_note lets it through) */
static uint8_t pfx_any;               /* a track has something running (or to put back) */
static uint32_t pfx_blk = 1u;              /* blocks: the notes of one block were struck together */
static uint32_t pfx_seed = 0x9E3779B9u;

static int pfx_holds(const track_t *t) { return !pfx_in && (t->pfx & PFX_REP); }

static int pfx_note(track_t *t, uint32_t note, uint32_t vel)
{
    if (pfx_in)
        return 0;
    if (t->pfx & PFX_REP)
        return 1;
    if (t->pfx_lblk != pfx_blk || t->pfx_lnn > 4u) {
        t->pfx_lblk = pfx_blk;
        t->pfx_lnn = 0;
    }
    if (t->pfx_lnn < 4u) {
        t->pfx_ln[t->pfx_lnn] = (uint8_t)note;
        t->pfx_lv[t->pfx_lnn++] = (uint8_t)vel;
    }
    t->pfx_rpit = 0;
    if (t->pfx & PFX_RND) {
        static const int8_t R[8] = {0, 0, 12, -12, 7, -5, 0, 12};
        pfx_seed = pfx_seed * 1664525u + 1013904223u;
        t->pfx_rpit = (int16_t)(16 * (t->engine == ENGI_DRUM ? (int32_t)(pfx_seed >> 29) - 3 : R[pfx_seed >> 29]));
    }
    return 0;
}

static void pfx_hush(track_t *t)
{
    uint32_t i;
    for (i = 0; i < t->pfx_snn; i++)
        trk_note_off(t, t->pfx_sn[i]);
    t->pfx_snn = 0;
}

static __attribute__((noinline)) void pfx_fire(track_t *t, int arp)
{
    uint32_t i, n = t->pfx_lnn;
    if (!n && !(arp && t->engine == ENGI_DRUM))
        return;
    if (!n) {
        for (i = 0; i < NSTEP && !(t->step[i].time == ST_NOTE && (t->step[i].n || t->step[i].hit)); i++) {}
        if (i == NSTEP) return;
    }
    pfx_hush(t);
    pfx_in = 1;
    t->pfx_rpit = 0;
    if (arp && t->engine == ENGI_DRUM) {
        static const uint8_t FILL[16] = {38, 38, 40, 38, 50, 48, 47, 45, 43, 41, 42, 42, 46, 39, 37, 36};
        uint32_t r, note;
        pfx_seed = pfx_seed * 1664525u + 1013904223u;
        r = pfx_seed >> 24;
        if (r < 40u) {
            pfx_in = 0;
            return;
        }
        note = r < 150u ? FILL[(pfx_seed >> 16) & 3u]
             : r < 215u ? FILL[4u + ((t->pfx_si + ((pfx_seed >> 16) & 1u)) % 6u)]
             : FILL[10u + ((pfx_seed >> 16) % 6u)];
        t->pfx_si++;
        trk_note_on(t, note, 60u + ((pfx_seed >> 8) & 63u) + (r & 1u ? 0u : 4u));
        t->pfx_sn[0] = (uint8_t)note;
        t->pfx_snn = 1;
    } else if (arp) {
        uint32_t k = t->pfx_si++ % (t->engine == ENGI_DRUM ? n : 3u * n);
        uint32_t note = t->pfx_ln[k % n] + 12u * (k / n);
        note = note > 127u ? 127u : note;
        trk_note_on(t, note, t->pfx_lv[k % n]);
        t->pfx_sn[0] = (uint8_t)note;
        t->pfx_snn = 1;
    } else {
        for (i = 0; i < n; i++) {
            trk_note_on(t, t->pfx_ln[i], t->pfx_lv[i]);
            t->pfx_sn[i] = t->pfx_ln[i];
        }
        t->pfx_snn = (uint8_t)n;
    }
    pfx_in = 0;
}

static int16_t pfx_keep[NTRK][4];
static uint32_t pfx_qon;

static __attribute__((noinline)) void pfx_block(uint32_t n, uint32_t held)
{
    uint32_t k, b = beat_samples(), nw;
    pfx_blk++;
    pfx_qon &= held;
    nw = held & ~pfx_qon;
    if (nw) {
         if (!song.playing || pf.sync || pf.ph < n)
             pfx_qon |= nw;
    }
    held = pfx_qon;
    if (!held && !pfx_any && !nw)
        return;
    pfx_any = 0;
    for (k = 0; k < NTRK; k++) {
        track_t *t = &trk[k];
        int drum = t->engine == ENGI_DRUM;
        uint32_t on = !pfx_tgt || (pfx_tgt == 1u) == !drum ? held : 0u;
        uint32_t old = t->pfx, f, rep, per = 0;
        rep = on & (PF_BIT(PF_S16) | PF_BIT(PF_S8) | PF_BIT(PF_ARP));
        per = (rep & (PF_BIT(PF_S16) | PF_BIT(PF_ARP))) ? b / 4u : b / 2u;
        t->pfx_pit = (int16_t)(((on >> PF_OCTU) & 1u) * 192 - ((on >> PF_OCTD) & 1u) * 192);
        f = ((on >> PF_RND) & 1u ? PFX_RND : 0u) | ((on >> PF_HALF) & 1u ? PFX_HALF : 0u) | (rep ? PFX_REP : 0u) |
            (on & (PF_BIT(PF_DSHT) | PF_BIT(PF_DLNG)) ? PFX_DEC : 0u) | ((on >> PF_ATK) & 1u ? PFX_ATK : 0u);
        if (rep && !(old & PFX_REP)) {
            t->pfx_si = 0;
            t->pfx_sc = per;
        } else if (!rep && (old & PFX_REP)) {
            pfx_hush(t);
        }
        t->pfx = (uint8_t)f;
        if (rep) {
            t->pfx_sc += n;
            if (t->pfx_sc >= per) {
                t->pfx_sc = t->pfx_sc - per < per ? t->pfx_sc - per : 0u;
                pfx_fire(t, rep == PF_BIT(PF_ARP));
            } else if (t->pfx_snn && t->pfx_sc >= per / 2u) {
                pfx_hush(t);
            }
        }
        if (f & PFX_DEC) {
            int sh = (on >> PF_DSHT) & 1u;
            uint32_t a = drum ? P_E3 : P_DEC, c = drum ? P_E3 : P_REL;
            pfx_keep[k][0] = t->p[a];
            pfx_keep[k][1] = t->p[c];
            pfx_keep[k][3] = t->p[P_SUS];
            if (drum) {
                t->p[a] = (int16_t)clamp(t->p[a] + (sh ? -40 : 40), 0, 127);
            } else {
                t->p[a] = (int16_t)(sh ? t->p[a] / 3 : t->p[a] + (127 - t->p[a]) * 2 / 3);
                t->p[c] = (int16_t)(sh ? t->p[c] / 3 : t->p[c] + (127 - t->p[c]) * 2 / 3);
                if (sh)
                    t->p[P_SUS] = 0;
            }
        }
        if ((f & PFX_ATK) && !drum) {
            pfx_keep[k][2] = t->p[P_ATK];
            t->p[P_ATK] = (int16_t)(t->p[P_ATK] + (127 - t->p[P_ATK]) * 2 / 3);
        }
        if (f || t->pfx_pit)
            pfx_any = 1;
    }
}

static __attribute__((noinline)) void pfx_end(void)
{
    uint32_t k;
    for (k = 0; k < NTRK; k++)
        if (trk[k].pfx & PFX_DEC) {
            int drum = trk[k].engine == ENGI_DRUM;
            trk[k].p[drum ? P_E3 : P_DEC] = pfx_keep[k][0];
            trk[k].p[drum ? P_E3 : P_REL] = pfx_keep[k][1];
            if (!drum)
                trk[k].p[P_SUS] = pfx_keep[k][3];
        }
    for (k = 0; k < NTRK; k++)
        if ((trk[k].pfx & PFX_ATK) && trk[k].engine != ENGI_DRUM)
            trk[k].p[P_ATK] = pfx_keep[k][2];
}

