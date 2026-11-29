/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 bemily (FIENDBOX) */
/* The flash ids the app accepts (src/fl_jedec.h): the two FM-1 parts, nothing else. */
#include <stdio.h>
#include "../firmware/src/fl_jedec.h"

static int bad;
static void check(const char *what, int ok)
{
    printf("flash ids: %-76s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) bad++;
}

int main(void)
{
    check("the first revision's Puya P25Q80 (0x856014) is accepted", fl_jedec_ok(0x856014u));
    check("the UC25HQ80 of the newer units (0xB36014) is accepted", fl_jedec_ok(0xB36014u));
    check("no answer (0, 0xFFFFFF: a part that did not reply) is refused", !fl_jedec_ok(0u) && !fl_jedec_ok(0xFFFFFFu));
    check("another 1 MiB part's id (0xEF4014) and near misses (0x856015, 0xB36013) are refused",
          !fl_jedec_ok(0xEF4014u) && !fl_jedec_ok(0x856015u) && !fl_jedec_ok(0xB36013u));
    check("the maker byte alone is not enough (0x850000, 0xB30000)", !fl_jedec_ok(0x850000u) && !fl_jedec_ok(0xB30000u));
    printf(bad ? "flash ids: %d FAILED\n" : "flash ids: all ok\n", bad);
    return bad != 0;
}
