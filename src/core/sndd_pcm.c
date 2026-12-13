#include "sndd_pcm.h"
#include <stdlib.h>
#include <string.h>

static uint16_t rd_be16(const uint8_t *p) {
    return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}

static uint32_t rd_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8)  | (uint32_t)p[3];
}

static int is_valid_ton_header(const uint8_t *ton, size_t ton_size) {
    if (!ton || ton_size < 0x20u) return 0;
    uint16_t mixer_off = rd_be16(ton + 0u);
    uint16_t vl_off    = rd_be16(ton + 2u);
    uint16_t peg_off   = rd_be16(ton + 4u);
    uint16_t plfo_off  = rd_be16(ton + 6u);
    if (mixer_off < 0x10u || (mixer_off & 1u) != 0u) return 0;
    return mixer_off < vl_off && vl_off < peg_off && peg_off < plfo_off &&
           (size_t)plfo_off < ton_size;
}

/*
 * SCSP .TON 32-byte layer descriptor: lay[24]/lay[25] carry pitch metadata.
 * When lay[24]==0xE0, lay[25] is the MIDI base note (typical 0x3C..0x54 / 60..84).
 * Neutral notes 0x50/0x54 and unmapped/out-of-range values → 11025 Hz.
 * Notes in [0x24..0x6C] scale from 0x50 by 2^(semitones/12), then clamp to
 * [8000, 44100]. Integer approx 2^(1/12) ≈ 105946/100000 (no libm).
 */
static unsigned ton_sample_rate_from_layer(const uint8_t *lay) {
    const unsigned k_neutral = 11025u;
    if (!lay) return k_neutral;

    unsigned rate = k_neutral;
    if (lay[24] == 0xE0u) {
        unsigned note = (unsigned)lay[25];
        /* Standard SCSP .TON neutral base notes (0x3C=C4, 0x50, 0x54=C6) stay at 11025 Hz */
        if (note >= 0x24u && note <= 0x6Cu && note != 0x3Cu && note != 0x50u && note != 0x54u) {
            int semis = (int)note - (int)0x50;
            unsigned long long r = (unsigned long long)k_neutral;
            if (semis > 0) {
                int n = semis;
                while (n-- > 0) r = (r * 105946ull) / 100000ull;
            } else {
                int n = semis;
                while (n++ < 0) r = (r * 100000ull) / 105946ull;
            }
            if (r < 8000ull) rate = 8000u;
            else if (r > 44100ull) rate = 44100u;
            else rate = (unsigned)r;
        }
    }
    if (rate < 8000u) rate = 8000u;
    if (rate > 44100u) rate = 44100u;
    return rate;
}

static void add_ton_bank(const uint8_t *ton, size_t ton_size, bt_sndd_bank *out) {
    if (!is_valid_ton_header(ton, ton_size) || out->clip_count >= BT_SNDD_MAX_CLIPS) return;
    uint16_t mixer_off = rd_be16(ton + 0u);
    size_t nvoices = (size_t)(mixer_off - 8u) / 2u;
    if (nvoices > 256u) nvoices = 256u;

    uint32_t seen_sa[BT_SNDD_MAX_CLIPS];
    size_t   seen_len[BT_SNDD_MAX_CLIPS];
    int      seen_count = 0;

    for (size_t vi = 0; vi < nvoices && out->clip_count < BT_SNDD_MAX_CLIPS; ++vi) {
        uint16_t voff = rd_be16(ton + 8u + vi * 2u);
        if ((size_t)voff + 4u > ton_size) continue;
        /* Saturn .TON voice header: +2 is signed (n_layers - 1); 0xFF means empty/unused voice */
        int8_t nl_m1 = (int8_t)ton[voff + 2u];
        if (nl_m1 < 0) continue;
        int n_layers = (int)nl_m1 + 1;
        if (n_layers > 16) n_layers = 16;

        for (int li = 0; li < n_layers && out->clip_count < BT_SNDD_MAX_CLIPS; ++li) {
            size_t lo = (size_t)voff + 4u + (size_t)li * 32u;
            if (lo + 32u > ton_size) break;
            const uint8_t *lay = ton + lo;
            /* Note: lay[2] bit 7 is SCSP PEON (valid voice flag), not a sentinel;
             * bogus/sentinel addresses (e.g. 0xF0200) are rejected by bounds check below. */

            uint32_t sa = (((uint32_t)lay[3] & 0x0Fu) << 16) |
                          ((uint32_t)lay[4] << 8) | (uint32_t)lay[5];
            uint16_t lea = rd_be16(lay + 8u);
            int is_8bit = (lay[3] & 0x10u) != 0u;
            size_t byte_len = is_8bit ? (size_t)lea : (size_t)lea * 2u;
            if (sa < 0x20u || byte_len < 128u || byte_len > 131072u ||
                (size_t)sa + byte_len > ton_size) {
                continue;
            }

            int dup = 0;
            for (int si = 0; si < seen_count; ++si) {
                if (seen_sa[si] == sa && seen_len[si] == byte_len) {
                    dup = 1;
                    break;
                }
            }
            if (dup) continue;
            if (seen_count < BT_SNDD_MAX_CLIPS) {
                seen_sa[seen_count] = sa;
                seen_len[seen_count] = byte_len;
                seen_count++;
            }

            size_t samples = is_8bit ? byte_len : (byte_len / 2u);
            int8_t *buf = (int8_t *)malloc(samples);
            if (!buf) continue;
            if (is_8bit) {
                memcpy(buf, ton + sa, samples);
            } else {
                for (size_t s = 0; s < samples; ++s) {
                    buf[s] = (int8_t)ton[sa + s * 2u];
                }
            }
            out->clips[out->clip_count].pcm8 = buf;
            out->clips[out->clip_count].length = samples;
            out->clips[out->clip_count].sample_rate = ton_sample_rate_from_layer(lay);
            out->clip_count++;
        }
    }
}

static void add_tone_bank_clips(const uint8_t *ton, size_t ton_size, bt_sndd_bank *out) {
    if (!ton || ton_size < 0x20u || out->clip_count >= BT_SNDD_MAX_CLIPS) return;
    if (is_valid_ton_header(ton, ton_size)) {
        add_ton_bank(ton, ton_size, out);
        return;
    }
    /* Stage sound packs (e.g. des_m1.snd, title.snd) wrap multiple SCSP driver/SEQ/TON
     * sub-files inside a 20-byte directory starting at +0x0C: (u32 off, u32 sz, char name[12]). */
    if (ton_size >= 0x40u && ton[0] == 'D' && ton[1] == 0u && ton[2] == 0u && ton[3] == 0u) {
        uint32_t first_dir_end = rd_be32(ton + 0x0Cu);
        if (first_dir_end >= 0x20u && first_dir_end <= 0x400u && first_dir_end < ton_size) {
            for (size_t base = 0x0Cu; base + 20u <= first_dir_end; base += 20u) {
                uint32_t off = rd_be32(ton + base);
                uint32_t sub_sz = rd_be32(ton + base + 4u);
                if (off >= first_dir_end && sub_sz >= 0x20u &&
                    (size_t)off + (size_t)sub_sz <= ton_size &&
                    is_valid_ton_header(ton + off, sub_sz)) {
                    add_ton_bank(ton + off, sub_sz, out);
                }
            }
        }
    }
}

int bt_sndd_load(const bt_bff_chunk *sndd_chunk, bt_sndd_bank *out) {
    if (!sndd_chunk || !out) return -1;
    memset(out, 0, sizeof(*out));
    for (uint32_t i = 0; i < sndd_chunk->count; ++i) {
        const uint8_t *it = sndd_chunk->items[i];
        size_t sz = sndd_chunk->sizes[i];
        if (!it || sz <= 0x20u) continue;
        /* Sub-items 1..N are voice tone banks (e.g. all\bugvox01) starting right after 0x18 header */
        add_tone_bank_clips(it + 0x18u, sz - 0x18u, out);
    }
    return (out->clip_count > 0) ? 0 : -1;
}

void bt_sndd_free(bt_sndd_bank *bank) {
    if (!bank) return;
    for (int i = 0; i < bank->clip_count; ++i) {
        free(bank->clips[i].pcm8);
        bank->clips[i].pcm8 = NULL;
    }
    bank->clip_count = 0;
}
