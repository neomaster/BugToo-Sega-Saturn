#include "sndd_pcm.h"
#include <stdlib.h>
#include <string.h>

static uint16_t rd_be16(const uint8_t *p) {
    return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}

static void add_tone_bank_clips(const uint8_t *ton, size_t ton_size, bt_sndd_bank *out) {
    if (!ton || ton_size < 0x40u || out->clip_count >= BT_SNDD_MAX_CLIPS) return;
    /* Standard Sega Saturn SCSP .TON header:
     *   0x00: mixer_off (u16)
     *   0x02: vl_off (u16)
     *   0x04: peg_off (u16)
     *   0x06: plfo_off (u16)
     *   0x08..: voice offsets (u16[]) up to mixer_off
     * Each voice has layer entries containing PCM start offset (20-bit) and length.
     * For robust extraction without SCSP DSP emulation, scan valid voice layer headers
     * and fall back to PCM wave payload spans past the voice table.
     */
    uint16_t mixer_off = rd_be16(ton + 0);
    uint16_t voice0 = rd_be16(ton + 8);
    if (mixer_off < 0x10u || mixer_off >= ton_size || voice0 < mixer_off || voice0 >= ton_size) {
        /* Raw PCM8 payload fallback */
        size_t start = ton_size > 0x200u ? 0x200u : 0u;
        size_t len = ton_size - start;
        if (len > 16384u) len = 16384u;
        if (len >= 512u && out->clip_count < BT_SNDD_MAX_CLIPS) {
            int8_t *buf = (int8_t *)malloc(len);
            if (buf) {
                memcpy(buf, ton + start, len);
                out->clips[out->clip_count].pcm8 = buf;
                out->clips[out->clip_count].length = len;
                out->clips[out->clip_count].sample_rate = 11025u;
                out->clip_count++;
            }
        }
        return;
    }

    size_t nvoices = (size_t)(mixer_off - 8u) / 2u;
    if (nvoices > 24u) nvoices = 24u;
    for (size_t vi = 0; vi < nvoices && out->clip_count < BT_SNDD_MAX_CLIPS; ++vi) {
        uint16_t voff = rd_be16(ton + 8u + vi * 2u);
        if ((size_t)voff + 36u > ton_size) continue;
        /* Saturn SCSP voice layer 0 starts at voff + 4; +0x04..+0x07 holds start addr (low 19 bits),
         * +0x0A..+0x0B holds loop_end (sample count). */
        const uint8_t *lay = ton + voff + 4u;
        uint32_t sa = (((uint32_t)lay[3] & 0x0Fu) << 16) | ((uint32_t)lay[4] << 8) | (uint32_t)lay[5];
        uint16_t lea = rd_be16(lay + 8u);
        int is_8bit = (lay[3] & 0x10u) != 0;
        size_t byte_len = is_8bit ? (size_t)lea : (size_t)lea * 2u;
        if (sa >= 0x40u && byte_len >= 256u && byte_len <= 65536u && (size_t)sa + byte_len <= ton_size) {
            if (is_8bit) {
                int8_t *buf = (int8_t *)malloc(byte_len);
                if (buf) {
                    memcpy(buf, ton + sa, byte_len);
                    out->clips[out->clip_count].pcm8 = buf;
                    out->clips[out->clip_count].length = byte_len;
                    out->clips[out->clip_count].sample_rate = 11025u;
                    out->clip_count++;
                }
            } else {
                size_t samples = byte_len / 2u;
                int8_t *buf = (int8_t *)malloc(samples);
                if (buf) {
                    for (size_t s = 0; s < samples; ++s) {
                        buf[s] = (int8_t)ton[sa + s * 2u]; /* MSB of BE16 PCM -> signed PCM8 */
                    }
                    out->clips[out->clip_count].pcm8 = buf;
                    out->clips[out->clip_count].length = samples;
                    out->clips[out->clip_count].sample_rate = 11025u;
                    out->clip_count++;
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
