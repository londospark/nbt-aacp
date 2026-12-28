/* Host test of nbt_screen_nav.h's sn_gap_ms(): how often the speed sign reader takes a picture.
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu
 *
 *   gcc -std=gnu99 -Wall -Wextra -Wno-unused-function -Isrc/android_auto/decoder \
 *       src/android_auto/decoder/test_sn_gap_host.c -lm -o test_gap && ./test_gap
 */
#include <stdio.h>
#include "nbt_screen_nav.h"
#define SN_SIGN_KEY_MS_TEST 2000   /* nbt_sn_readback.h's SN_SIGN_KEY_MS */

static int g_bad, g_n;
static void check(const char* what, int ok) { ++g_n; if (!ok) { ++g_bad; printf("FAIL %s\n", what); } }

int main(void)
{
    /* key frames (one each 2 s while Waze guides, for the speed sign alone) */
    check("to confirm a sign, a key frame asked for", sn_gap_ms(1, 1, 0) == 0);
    check("to confirm, not asked for", sn_gap_ms(1, 0, 0) == 1500);
    check("each key frame (one each 2 s)", sn_gap_ms(0, 0, 0) == 1500 && sn_gap_ms(0, 1, 0) == 1500 &&
                                                sn_gap_ms(0, 0, 0) < SN_SIGN_KEY_MS_TEST);
    /* readback */
    check("readback: to confirm (no key frame to ask for)", sn_gap_ms(1, 0, 1) == 150);
    check("readback: else every 500 ms", sn_gap_ms(0, 0, 1) == 500 && sn_gap_ms(0, 1, 1) == 500);
    /* Android Auto: seldomer, as each read takes the whole 1280 x 720 */
    check("android: every second without a sign, with one six times a look's time, 250 to 700", sn_gap_aa_ms(0, 0, 0, 0, 0, 0) == 1000 && sn_gap_aa_ms(0, 0, 1, 0, 0, 0) == 250 &&
          sn_gap_aa_ms(0, 0, 60, 0, 0, 0) == 360 && sn_gap_aa_ms(0, 0, 2000, 0, 0, 0) == 700);
    check("android: at once when it changed, soon to confirm", sn_gap_aa_ms(0, 1, 1, 0, 0, 0) == 50 && sn_gap_aa_ms(1, 0, 0, 1, 0, 0) == 100);
    check("android: seldom without a route and a sign, as ever with one", sn_gap_aa_ms(0, 0, 0, 0, 0, 1) == 2000 && sn_gap_aa_ms(0, 0, 60, 0, 0, 1) == 360);
    check("android: sooner while it is lost, or from the CPU", sn_gap_aa_ms(0, 0, 0, 1, 0, 0) == 500 && sn_gap_aa_ms(0, 0, 0, 0, 1, 0) == 500);
    printf("%d checks, %d failed\n", g_n, g_bad);
    return g_bad != 0;
}
