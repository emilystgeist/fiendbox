/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 bemily (FIENDBOX) */
/* FIENDBOX: which flash chips the app takes for the FM-1's own (tests/fl_jedec_test.c). The JEDEC id comes from the
 * 0x9F command (hal/fm1_flash.h fl_jedec_ram). Two parts are accepted: the first revision's Puya P25Q80 (0x856014)
 * and the UC25HQ80 (0xB36014) of the units sold since autumn 2026, which other Felucca-based firmware reports as the
 * same 1 MiB size with the same plain SPI NOR commands. THE SECOND IS NOT YET TRIED ON A UNIT THAT HAS IT. Any other id
 * stays RAM-only: nothing is written to a part this firmware does not know. */
#pragma once
#include <stdint.h>
#define FL_JEDEC_P25Q80 0x856014u
#define FL_JEDEC_UC25HQ80 0xB36014u
static inline int fl_jedec_ok(uint32_t id) { return id == FL_JEDEC_P25Q80 || id == FL_JEDEC_UC25HQ80; }
