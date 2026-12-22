/* Host wire-protocol unit test for firmware/src/fm1_live.h
 * Verifies Screen Reader (7D 53 52), Big Screen + Key Lights + Remote Panel (7D 46 53),
 * and PANEL OUT (7D 50 4F) framing, timeouts, and silence-until-HELLO rules. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static volatile uint32_t fm1_ms = 1000u;
static void fm1_wdt_feed(void) {}

#define MAX_FRAMES 32
static uint8_t tx_frames[MAX_FRAMES][260];
static uint32_t tx_lens[MAX_FRAMES];
static uint32_t tx_cnt = 0u;

static int usb_sysex_try_send(const uint8_t *p, uint32_t n)
{
    assert(n >= 2u && p[0] == 0xF0u && p[n - 1u] == 0xF7u);
    for (uint32_t i = 1u; i + 1u < n; i++)
        assert((p[i] & 0x80u) == 0u); /* strict 7-bit SysEx payload */
    assert(tx_cnt < MAX_FRAMES);
    memcpy(tx_frames[tx_cnt], p, n);
    tx_lens[tx_cnt] = n;
    tx_cnt++;
    return 1;
}

#define APP_NAME "ALL SYNTH"
#define APP_VER "0.1"
#include "../firmware/src/fm1_live.h"

static void reset_tx(void) { tx_cnt = 0u; }

int main(void)
{
    uint8_t want_full = 0u, want_where = 0u;

    /* 0) Silent until HELLO */
    fm1_live_tick(fm1_ms, 0x0001u, 0x00000001u, 0, 100u, 1u, 0u, 1u, 0u, &want_full, &want_where);
    assert(tx_cnt == 0u && want_full == 0u && want_where == 0u);

    /* 1) Screen Reader HELLO -> reply with ALL SYNTH 0.1 + words URL + want_where */
    {
        const uint8_t sr_hello[] = {0x7Du, 'S', 'R', 1u, 1u};
        fm1_live_rx(sr_hello, sizeof sr_hello);
        fm1_live_tick(fm1_ms, 0u, 0u, 0, 100u, 0u, 0u, 0u, 0u, &want_full, &want_where);
        assert(tx_cnt == 1u);
        assert(tx_frames[0][1] == 0x7Du && tx_frames[0][2] == 'S' && tx_frames[0][3] == 'R' && tx_frames[0][4] == 1u && tx_frames[0][5] == 1u);
        assert(strstr((const char *)(tx_frames[0] + 6), "ALL SYNTH 0.1") != NULL);
        assert(want_where == 1u);
        /* Debounced knob SAY */
        reset_tx();
        fm1_live_sr_knob("FUZZ", "78", fm1_ms);
        fm1_live_tick(fm1_ms + 50u, 0u, 0u, 0, 100u, 0u, 0u, 0u, 0u, &want_full, &want_where);
        assert(tx_cnt == 0u);
        fm1_ms += 130u;
        fm1_live_tick(fm1_ms, 0u, 0u, 0, 100u, 0u, 0u, 0u, 0u, &want_full, &want_where);
        assert(tx_cnt == 1u && tx_frames[0][4] == 16u && tx_frames[0][5] == 1u);
        assert(memcmp(tx_frames[0] + 6, "FUZZ 78", 7) == 0);
    }

    /* 2) Big Screen HELLO (01) + Key Lights (05) + RLE row (01) + Remote Panel (04, 07) */
    {
        reset_tx();
        want_full = 0u;
        const uint8_t bs_hello[] = {0x7Du, 'F', 'S', 1u};
        fm1_live_rx(bs_hello, sizeof bs_hello);
        fm1_live_tick(fm1_ms, 0u, 0u, 0, 100u, 0x05u, 0x02u, 0x0100u, 0x1000u, &want_full, &want_where);
        assert(want_full == 1u);
        assert(tx_cnt == 1u && tx_lens[0] == 18u && tx_frames[0][4] == 0x05u);
        assert(tx_frames[0][5] == 0x05u && tx_frames[0][11] == 0x02u);

        reset_tx();
        fm1_live_mirror_fill(0u, 10u, 8u, 1u, 0xF800u);
        assert(tx_cnt == 1u && tx_frames[0][4] == 0x01u && tx_frames[0][5] == 10u && tx_frames[0][9] == 8u);
        {
            uint16_t row_be[4] = {0x00F8u, 0x00F8u, 0xE007u, 0xE007u}; /* big-endian 0xF800, 0x07E0 */
            reset_tx();
            fm1_live_mirror_blit(0u, 12u, 4u, 1u, row_be);
            assert(tx_cnt == 1u && tx_frames[0][4] == 0x01u && tx_frames[0][9] == 2u && tx_frames[0][13] == 2u);
        }

        const uint8_t rem_enc[] = {0x7Du, 'F', 'S', 0x04u, 2u, 125u}; /* -3 clicks on KNOB 1 */
        fm1_live_rx(rem_enc, sizeof rem_enc);
        assert(fm1_live_take_enc(2u) == -3);
        const uint8_t rem_btn[] = {0x7Du, 'F', 'S', 0x07u, 8u, 1u}; /* HOME down */
        fm1_live_rx(rem_btn, sizeof rem_btn);
        uint16_t rel = 0u;
        assert(fm1_live_take_btn_edges(&rel) == (1u << 8));
    }

    /* 3) PANEL OUT HELLO -> HELLO + STATE + MASTER KNOB + relative KNOB */
    {
        reset_tx();
        const uint8_t po_hello[] = {0x7Du, 'P', 'O', 1u, 1u};
        fm1_live_rx(po_hello, sizeof po_hello);
        fm1_ms += 25u;
        fm1_live_po_knob(0u, 4);
        fm1_live_tick(fm1_ms, 0x0040u, 0x00000003u, 1, 99u, 0u, 0u, 0u, 0u, &want_full, &want_where);
        /* Expect HELLO (1), STATE (16), KNOB 0 (+4), KNOB 7 (MASTER 99) */
        int got_hello = 0, got_state = 0, got_k0 = 0, got_m = 0;
        for (uint32_t i = 0u; i < tx_cnt; i++) {
            if (tx_frames[i][2] == 'P' && tx_frames[i][3] == 'O') {
                if (tx_frames[i][4] == 1u && tx_frames[i][6] == 65u && tx_frames[i][7] == 65u) got_hello = 1;
                if (tx_frames[i][4] == 16u && tx_frames[i][5] == 0x40u && tx_frames[i][7] == 0x03u) got_state = 1;
                if (tx_frames[i][4] == 17u && tx_frames[i][5] == 0u && tx_frames[i][6] == 0u && tx_frames[i][7] == 68u) got_k0 = 1;
                if (tx_frames[i][4] == 17u && tx_frames[i][5] == 7u && tx_frames[i][6] == 1u && tx_frames[i][7] == 99u) got_m = 1;
            }
        }
        assert(got_hello && got_state && got_k0 && got_m);
    }

    printf("FM1_LIVE_PROTOCOL_TESTS_OK\n");
    return 0;
}
