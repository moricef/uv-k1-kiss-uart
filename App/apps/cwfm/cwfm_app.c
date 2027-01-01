/* Copyright 2026 Johan Denoyer F4WAT
 * https://github.com/jdenoy
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

/* Modified work: CW FM, derived from CW Mem (Johan Denoyer F4WAT) and from the
 * F2A keying of Beacon (Armel F4HWN), for the F4HWN Fusion firmware v8.0.0.
 *
 * CW FM - stored Morse messages, audible on any FM receiver (F2A): the FM
 * carrier stays up for the whole message and a 700 Hz tone is keyed.
 *
 * Keys: 1-9 send · any key or PTT stops · UP/DOWN WPM · F then UP/DOWN serial
 * number (NR) · * speaker · 0 CW FM Edit (messages 7 to 9 and MyCall) · EXIT quit.
 * Messages 1 to 6 are fixed, with the radio's MyCall and NR. */

#include <stdbool.h>
#include <stdint.h>
#include "../app_api.h"
#include "cwfm_user.h"
#include "cwfm_assets.h"

#define CFG_MAGIC     0xF2u
#define TONE_HZ       700u
#define AF_BEEP       3u       /* local tone output, follows the TX mute */
#define WPM_DEFAULT   18u
#define WPM_MIN       8u
#define WPM_MAX       30u
#define NR_MAX        9999u
#define LEAD_MS       400u     /* silent carrier: squelch and CTCSS open */
#define TAIL_MS       150u
#define TX_MAX_MS     60000u   /* one transmission never lasts longer */
#define CYC_PER_MS    48000u
#define STOP_POLLS    3u       /* same key on 3 polls: RF cannot fake a stop */
#define DEBOUNCE      3u       /* main loop, 10 ms polls */
#define BATTERY_LOOPS 50u
#define COL_X         2u
#define COL_STEP      43u
#define COL_CHARS     10u

typedef struct {
    uint8_t magic, wpm, spk, reserved;
    uint16_t nr;
} config_t;
_Static_assert(sizeof(config_t) <= 16u, "config exceeds the app slot");

static struct {
    const app_api_t *A;
    bool running, redraw, fArm, denied, noEdit, sending;
    uint8_t startKey, stopKey, stopPolls;
    uint32_t deadline, txStart;
    config_t c;
    char call[APP_MY_CALL_MAX + 1u];
} g;

#define A (g.A)

static char *putText(char *out, uint16_t offset)
{
    A->asset_read(offset, out, TEXT_MAX);
    while (*out)
        out++;
    return out;
}

static char *putu(char *out, uint32_t v)
{
    char d[10];
    uint8_t n = 0u;
    do {
        const uint32_t q = (uint32_t)A->uidivmod(v, 10u);
        d[n++] = (char)('0' + (v - q * 10u));
        v = q;
    } while (v);
    while (n)
        *out++ = d[--n];
    *out = '\0';
    return out;
}

/* NR with three digits at least: 7 -> "007". */
static char *putNr(char *out)
{
    const uint16_t nr = g.c.nr;
    if (nr < 100u)
        *out++ = '0';
    if (nr < 10u)
        *out++ = '0';
    return putu(out, nr);
}

static void readMessage(uint8_t i, char *tpl)
{
    A->asset_read(i < 6u ? (uint16_t)(MSG + i * MSG_STRIDE)
                         : (uint16_t)(MEMU_MSG + (i - 6u) * MEMU_MSG_STRIDE),
                  tpl, MSG_STRIDE);
    tpl[MSG_STRIDE - 1u] = '\0';
}

static void draw(void)
{
    const app_api_t *const a = A;
    char s[TEXT_MAX + MSG_STRIDE];
    a->display_clear();
    a->status_clear();
    putText(s, g.sending ? T_TX : g.denied ? T_DENIED
               : g.noEdit ? T_NOEDIT : T_TITLE);
    a->print_inverse(s, 2u, 0u, true, true, 30u);
    putText(putu(s, g.c.wpm), T_WPM);
    a->print_tiny(s, 34u, 1u, true, true);
    if (g.fArm || g.c.spk) {
        putText(s, g.fArm ? T_F : T_SPK);
        a->print_tiny(s, 68u, 1u, true, true);
    }
    a->draw_battery();

    const uint32_t f = a->tx_freq();
    const uint32_t digits = (uint32_t)(putu(s, f) - s);
    a->draw_frequency(f, (uint8_t)((137u - digits * 13u) >> 1), 0u);

    uint8_t i = 0u;
    for (uint8_t line = 3u; line < 6u; line++) {
        for (uint8_t x = COL_X; x < COL_X + 3u * COL_STEP; x += COL_STEP, i++) {
            char *out = putText(s, (uint16_t)(T_LABEL + i * T_LABEL_STRIDE));
            if (i == 1u) {
                if (!g.call[0])
                    out = putText(s, T_NOCALL);
                for (const char *q = g.call; *q; q++)
                    *out++ = *q;
                *out = '\0';
            } else if (i == 2u) {
                putNr(out);
            } else if (i >= 6u) {
                readMessage(i, out);
            }
            s[COL_CHARS] = '\0';
            a->print_inverse(s, x, line, false, true,
                             (uint8_t)(x + COL_CHARS * 4u - 1u));
        }
    }
    putText(s, g.sending ? T_HINT_TX : T_HINT);
    a->print_tiny(s, 2u, 49u, false, true);
    a->blit_status();
    a->blit_full();
    g.redraw = false;
}

/* Back to FM reception as the radio sets it up. */
static void listen(void)
{
    A->set_af(APP_AF_FM);
}

/* Waits ms from the previous deadline, so polling adds no drift. false: stop
 * the message, for a key other than the one still held from the start, or at
 * the time limit. */
static bool waitMs(uint16_t ms)
{
    const app_api_t *const a = A;
    g.deadline += ms * CYC_PER_MS;
    for (;;) {
        const uint8_t key = a->get_key();
        if (key != g.startKey)
            g.startKey = APP_KEY_INVALID;   /* released: it stops too now */
        if (key >= APP_KEY_INVALID || key == g.startKey) {
            g.stopPolls = 0u;
        } else {
            g.stopPolls = key == g.stopKey ? (uint8_t)(g.stopPolls + 1u) : 1u;
            g.stopKey = key;
            if (g.stopPolls >= STOP_POLLS)
                return false;
        }
        if (a->ticks_ms() - g.txStart >= TX_MAX_MS)
            return false;
        if (app_cycles_reached(a->cycles_48mhz(), g.deadline))
            return true;
        a->delay_ms(1u);
    }
}

static bool keyText(const char *s, uint16_t dot)
{
    for (; *s; s++) {
        if (*s == ' ') {
            if (!waitMs((uint16_t)(4u * dot)))    /* 3 + 4 = 7 dots */
                return false;
            continue;
        }
        uint8_t code = 0u;
        if (*s >= ',' && *s <= 'Z')
            A->asset_read((uint16_t)(MORSE + (*s - ',')), &code, 1u);
        if (!code)
            continue;
        uint8_t bit = 0x80u;
        while (!(code & bit))
            bit >>= 1;
        for (bit >>= 1; bit; bit >>= 1) {
            A->tx_mute(false);
            const bool ok = waitMs((uint16_t)(code & bit ? 3u * dot : dot));
            A->tx_mute(true);
            if (!ok || !waitMs(dot))
                return false;
        }
        if (!waitMs((uint16_t)(2u * dot)))
            return false;
    }
    return true;
}

static void sendMessage(uint8_t i, uint8_t key)
{
    const app_api_t *const a = A;
    char tpl[MSG_STRIDE], s[MSG_STRIDE * 2u + 2u * APP_MY_CALL_MAX];
    readMessage(i, tpl);
    char *out = s;
    for (const char *p = tpl; *p; p++) {
        if (*p == '\x01') {
            for (const char *q = g.call; *q; q++)
                *out++ = *q;
        } else if (*p == '\x02') {
            out = putNr(out);
        } else {
            *out++ = *p;
        }
    }
    *out = '\0';
    if (!s[0])
        return;                        /* an empty message sends no carrier */
    if (a->tx_state() != 0u) {
        g.denied = true;
        return;
    }

    g.sending = true;
    draw();
    a->audio_path(false);
    a->tx_prepare();                   /* PA still off */
    a->tx_tone(TONE_HZ);
    a->tx_mute(true);
    a->set_af(AF_BEEP);                /* sidetone */
    a->audio_path(g.c.spk);
    a->tx_carrier(true);

    g.startKey = key;
    g.stopKey = APP_KEY_INVALID;
    g.stopPolls = 0u;
    g.txStart = a->ticks_ms();
    g.deadline = a->cycles_48mhz();
    const uint16_t dot = (uint16_t)(uint32_t)a->uidivmod(1200u, g.c.wpm);
    const bool ok = waitMs(LEAD_MS) && keyText(s, dot) && waitMs(TAIL_MS);

    a->tx_mute(true);
    a->audio_path(false);
    a->tx_end();
    listen();
    g.sending = false;
    if (ok && i == 3u && g.c.nr < NR_MAX)
        g.c.nr++;                      /* TU ends the contact */
}

static void handleKey(uint8_t key)
{
    const int8_t d = A->nav_dir(key);
    const bool f = g.fArm;
    g.fArm = g.denied = g.noEdit = false;
    g.redraw = true;
    if (d && f) {
        const uint16_t nr = (uint16_t)(g.c.nr + d);
        if (nr >= 1u && nr <= NR_MAX)
            g.c.nr = nr;
    } else if (d) {
        const uint8_t wpm = (uint8_t)(g.c.wpm + d);
        if (wpm >= WPM_MIN && wpm <= WPM_MAX)
            g.c.wpm = wpm;
    } else if (key >= APP_KEY_1 && key <= APP_KEY_9) {
        sendMessage((uint8_t)(key - APP_KEY_1), key);
    } else if (key == APP_KEY_0) {
        if (A->handoff(CW_FM_EDIT_APP_NAME, &g.c.magic, 1u))
            g.running = false;
        else
            g.noEdit = true;
    } else if (key == APP_KEY_F) {
        g.fArm = !f;
    } else if (key == APP_KEY_STAR) {
        g.c.spk ^= 1u;
    } else if (key == APP_KEY_EXIT) {
        g.running = false;
    }
    A->cfg_save((const uint8_t *)&g.c, sizeof(g.c));
}

__attribute__((section(".text.entry"), used))
void app_main(const app_api_t *api)
{
    uint8_t candidate = APP_KEY_INVALID, polls = 0u, battery = 0u;
    A = api;
    api->cfg_load((uint8_t *)&g.c, sizeof(g.c));
    if (g.c.magic != CFG_MAGIC || g.c.wpm < WPM_MIN || g.c.wpm > WPM_MAX ||
        g.c.spk > 1u || g.c.nr == 0u || g.c.nr > NR_MAX) {
        g.c.magic = CFG_MAGIC;
        g.c.wpm = WPM_DEFAULT;
        g.c.spk = 1u;
        g.c.nr = 1u;
    }
    api->my_call(g.call, sizeof(g.call));
    api->backlight_on();
    listen();
    g.running = true;
    g.redraw = true;

    while (g.running) {
        if (g.redraw)
            draw();
        const uint8_t key = api->get_key();
        if (key == APP_KEY_WAKE)
            g.redraw = true;
        if (key != candidate) {
            candidate = key;
            polls = 0u;
        } else if (key < APP_KEY_PTT && polls < DEBOUNCE && ++polls == DEBOUNCE) {
            handleKey(key);
            /* A key still down after a message (the one that stopped it) must
             * be released before it acts. */
            candidate = api->get_key();
            polls = DEBOUNCE;
        }
        /* The speaker follows the radio's squelch (REG_0C bit 1). */
        api->audio_path(g.running && g.c.spk && (api->bk_read(0x0Cu) & 2u));
        if (++battery >= BATTERY_LOOPS) {
            battery = 0u;
            api->battery_sample();
        }
        api->delay_ms(10u);
        api->backlight_update();
    }
    api->set_af(APP_AF_MUTE);
    api->audio_path(false);
}
