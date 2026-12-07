/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* FM-1 dual-core (CPU0 + CPU1) SMP HAL for JieLi AC79 (WL82, pi32v2). */
#pragma once
#include <stdint.h>
#include "fm1_cc.h"

#if defined(FM1_IRQ_TARGET) && defined(FELUCCA_SMP) && defined(FM1_SMP_TARGET)

#define FM1_CPU1_USTACK_BYTES 2816u
static uint32_t fm1_cpu1_ustack[FM1_CPU1_USTACK_BYTES / 4u] __attribute__((aligned(8)));
static uint32_t fm1_cpu1_sstack[64u] __attribute__((aligned(8)));
#define FM1_CPU1_USTACK_TOP ((uint32_t)(uintptr_t)&fm1_cpu1_ustack[FM1_CPU1_USTACK_BYTES / 4u])
#define FM1_CPU1_SSTACK_TOP ((uint32_t)(uintptr_t)&fm1_cpu1_sstack[64u])

static volatile uint8_t fm1_smp_cmd;
static volatile uint8_t fm1_smp_park_req;
static volatile uint8_t fm1_smp_parked;
static volatile uint32_t fm1_smp_n;
static volatile uint32_t fm1_smp_jobs;
static volatile uint32_t fm1_smp_last_us;
static volatile uint32_t fm1_smp_dbg_c1con;

static void fm1_smp_cpu1_work(uint32_t n);

static void __attribute__((section(".ram_text"), noinline, used)) fm1_cpu1_ram_loop(void)
{
    uint32_t lo = (uint32_t)(uintptr_t)fm1_cpu1_ustack + 256u;
    uint32_t hi = FM1_CPU1_SSTACK_TOP - 1u;
    /* Configure CPU1's own EMU stack limits and disable div0/FPU traps */
    *(volatile uint32_t *)0x1EEF2D8u = hi;
    *(volatile uint32_t *)0x1EEF2DCu = lo;
    *(volatile uint32_t *)0x1EEF2E0u = hi;
    *(volatile uint32_t *)0x1EEF2E4u = lo;
    *(volatile uint32_t *)0x1EEF2D0u = (*(volatile uint32_t *)0x1EEF2D0u & ~((1u << 2) | (0x1Fu << 16))) | (1u << 3);
    /* Enable CPU1 L1 ICache/DCache matching CPU0 before touching XIP */
    *(volatile uint32_t *)0x01EEE40Cu = *(volatile uint32_t *)0x01EEE00Cu;
    *(volatile uint32_t *)0x01EEE410u = *(volatile uint32_t *)0x01EEE010u;
    *(volatile uint32_t *)0x01EEE408u = *(volatile uint32_t *)0x01EEE008u;
    __asm__ volatile("csync" ::: "memory");
    fm1_cpu1_ready = 1;
    __asm__ volatile("csync" ::: "memory");
    for (;;) {
        if (fm1_smp_park_req) {
            fm1_smp_parked = 1;
            __asm__ volatile("csync" ::: "memory");
            while (fm1_smp_park_req)
                ;
            fm1_smp_parked = 0;
            __asm__ volatile("csync" ::: "memory");
        }
        if (fm1_smp_cmd == 1u)
            return;
    }
}

static void __attribute__((noinline, used)) fm1_cpu1_main(void)
{
    void (*volatile park_fn)(void) = fm1_cpu1_ram_loop;
    for (;;) {
        park_fn();
        fm1_smp_cpu1_work(fm1_smp_n);
        __asm__ volatile("csync" ::: "memory");
        fm1_smp_cmd = 0;
    }
}

static void __attribute__((section(".ram_text"), naked, used)) fm1_cpu1_entry(void)
{
    __asm__ volatile(
        "cli\n\t"
        "icfg = 0\n\t"
        "usp = %0\n\t"
        "sp = %1\n\t"
        "ssp = %1\n\t"
        "reti = %2\n\t"
        "rti\n\t"
        :
        : "i"(FM1_CPU1_USTACK_TOP), "i"(FM1_CPU1_SSTACK_TOP), "i"(fm1_cpu1_main)
        : "memory"
    );
}

FM1_INLINE uint32_t fm1_cpu_id(void)
{
    uint32_t id;
    __asm__ volatile("%0 = cnum" : "=r"(id));
    return id & 1u;
}

static void __attribute__((noinline)) fm1_smp_start(void)
{
    uint32_t i, div, t0, pc[4], top, locked;
    if (fm1_cpu1_ready)
        return;
    fm1_smp_stop();
    fm1_smp_cmd = 0;
    fm1_smp_park_req = 0;
    fm1_smp_parked = 0;
    __asm__ volatile("csync" ::: "memory");
    /* Turn off CPU1's interrupt bank (CPU1 runs polled) */
    for (i = 0; i < 32u; i++)
        *(volatile uint32_t *)(0x1EEF300u + 4u * i) = 0;
    /* Open PC_LIMIT0..1 and top-of-RAM write protection while CPU1 boots through the mask ROM */
    locked = !(*(volatile uint32_t *)0x1EEE240u & 1u);
    if (locked)
        *(volatile uint32_t *)0x1EEE240u = 0xE7u;
    pc[0] = *(volatile uint32_t *)0x1EEE384u;
    pc[1] = *(volatile uint32_t *)0x1EEE380u;
    pc[2] = *(volatile uint32_t *)0x1EEE38Cu;
    pc[3] = *(volatile uint32_t *)0x1EEE388u;
    *(volatile uint32_t *)0x1EEE384u = 0u;
    *(volatile uint32_t *)0x1EEE380u = 0xFFFFFFFFu;
    *(volatile uint32_t *)0x1EEE38Cu = 0u;
    *(volatile uint32_t *)0x1EEE388u = 0xFFFFFFFFu;
    top = *(volatile uint32_t *)0x1EEE348u & 4u;
    *(volatile uint32_t *)0x1EEE348u &= ~4u;
    if (locked && (*(volatile uint32_t *)0x1EEE240u & 1u))
        *(volatile uint32_t *)0x1EEE240u = 0xE7u;

    *(volatile uint32_t *)0x01C7FFF8u = (uint32_t)(uintptr_t)fm1_cpu1_entry;
    div = *(volatile uint32_t *)0x00010008u;
    *(volatile uint32_t *)0x00010008u = div | 8u;
    __asm__ volatile("csync" ::: "memory");
    *(volatile uint32_t *)0x01EEE004u |= 8u;
    *(volatile uint32_t *)0x01EEE004u &= ~2u;
    __asm__ volatile("csync" ::: "memory");

    t0 = *(volatile uint32_t *)0x10804u;
    while (!fm1_cpu1_ready && (*(volatile uint32_t *)0x10804u - t0) < 480000u) /* 20 ms */
        __asm__ volatile("csync" ::: "memory");

    if (!fm1_cpu1_ready)
        fm1_smp_stop();
    *(volatile uint32_t *)0x00010008u = div;

    /* Restore PC_LIMIT0..1 and top-of-RAM write protection */
    locked = !(*(volatile uint32_t *)0x1EEE240u & 1u);
    if (locked)
        *(volatile uint32_t *)0x1EEE240u = 0xE7u;
    *(volatile uint32_t *)0x1EEE248u = 0xFFFFFFFFu;
    *(volatile uint32_t *)0x1EEE384u = pc[0];
    *(volatile uint32_t *)0x1EEE380u = pc[1];
    *(volatile uint32_t *)0x1EEE38Cu = pc[2];
    *(volatile uint32_t *)0x1EEE388u = pc[3];
    *(volatile uint32_t *)0x1EEE348u |= top;
    if (locked && (*(volatile uint32_t *)0x1EEE240u & 1u))
        *(volatile uint32_t *)0x1EEE240u = 0xE7u;

    fm1_smp_dbg_c1con = *(volatile uint32_t *)0x01EEE004u;
}

static inline void fm1_smp_kick(uint32_t n)
{
    if (!fm1_cpu1_ready) {
        fm1_smp_cpu1_work(n);
        return;
    }
    fm1_smp_n = n;
    __asm__ volatile("csync" ::: "memory");
    fm1_smp_cmd = 1u;
    __asm__ volatile("csync" ::: "memory");
}

static inline void fm1_smp_wait(void)
{
    uint32_t t0;
    if (!fm1_cpu1_ready)
        return;
    t0 = *(volatile uint32_t *)0x10804u;
    while (fm1_smp_cmd) {
        if ((*(volatile uint32_t *)0x10804u - t0) > 192000u) { /* 8 ms safety fallback */
            fm1_smp_stop();
            fm1_smp_cmd = 0;
            fm1_smp_cpu1_work(fm1_smp_n);
            return;
        }
    }
    __asm__ volatile("csync" ::: "memory");
    fm1_smp_last_us = (*(volatile uint32_t *)0x10804u - t0) / 24u;
    fm1_smp_jobs++;
}

static inline void fm1_smp_park(void)
{
    if (!fm1_cpu1_ready)
        return;
    fm1_smp_park_req = 1u;
    __asm__ volatile("csync" ::: "memory");
    while (!fm1_smp_parked)
        ;
    __asm__ volatile("csync" ::: "memory");
}

static inline void fm1_smp_unpark(void)
{
    if (!fm1_cpu1_ready)
        return;
    fm1_smp_park_req = 0u;
    __asm__ volatile("csync" ::: "memory");
    while (fm1_smp_parked)
        ;
    __asm__ volatile("csync" ::: "memory");
}

#else /* Host build / single-core loader */

#ifdef FELUCCA_SMP
static void fm1_smp_cpu1_work(uint32_t n);
static inline void fm1_smp_kick(uint32_t n) { fm1_smp_cpu1_work(n); }
#else
static inline void fm1_smp_kick(uint32_t n) { (void)n; }
#endif
static volatile uint32_t fm1_smp_jobs, fm1_smp_last_us, fm1_smp_dbg_c1con;
static inline uint32_t fm1_cpu_id(void) { return 0u; }
static inline void fm1_smp_start(void) {}
static inline void fm1_smp_park(void) {}
static inline void fm1_smp_unpark(void) {}
static inline void fm1_smp_wait(void) {}

#endif


