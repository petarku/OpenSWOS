/*
 * title_mod.c -- a ProTracker module player for the Amiga's title music (include/title_mod.h).
 *
 * Small on purpose: what Sensible Soccer's two title modules use (set volume C, pattern break D,
 * set speed F) and the plain effects around them (slides 1/2, tone portamento 3, volume slide A,
 * sample offset 9, position jump B, fine volume slides EA/EB), one tick a VBlank at the game's
 * 50 Hz -- ProTracker's 125 BPM; a module that sets another tempo (F20 and up) plays at 125.
 * Arpeggio, vibrato, tremolo and the other E commands are ignored.
 *
 * Paula plays each sample from where it lies in the module (CHIP RAM). A new note: its channel's
 * DMA off, pointer/length/period/volume written, a few scanlines for Paula to let go of the old
 * sample, DMA on, a few more for it to latch the new one, then the loop (or the sample's first
 * word, length 1: silence) as what it repeats -- the way ProTracker's own replay does it.
 */
#ifndef SWOS_SDL_BUILD

#include "title_mod.h"
#include "audio_irq.h"     /* AudioState, CUSTOM_BASE, AUDX_* */
#include "display.h"
#include "swos_types.h"    /* uintptr_t */
#include "endian_helpers.h"

extern AudioState _audioState;

#define MOD_SAMPLES      31
#define MOD_HEADER_BYTES 1084
#define MOD_PATTERN_BYTES 1024

typedef struct {
    uint8_t  *data;         /* in the module, CHIP RAM */
    uint16_t  lenWords, repStartWords, repLenWords;
    uint8_t   volume;
} ModSample;

typedef struct {
    const ModSample *smp;
    uint16_t period, portaTarget;
    uint8_t  portaSpeed;
    int16_t  volume;        /* 0..64 */
    uint8_t  effect, param;
} ModChannel;

static ModSample  s_smp[MOD_SAMPLES];
static ModChannel s_ch[4];
static const uint8_t *s_order, *s_patterns;
static uint8_t  s_songLen;
static uint8_t  s_speed, s_tick, s_pos, s_row;
static int16_t  s_nextPos, s_nextRow;        /* -1: none */
static volatile int32_t s_playing;

static inline volatile uint16_t *aud_reg(int32_t ch, uint32_t off)
{
    return (volatile uint16_t *)(CUSTOM_BASE + 0xA0u + (uint32_t)ch * 0x10u + off);
}
static inline void aud_ptr(int32_t ch, const void *p)
{
    *(volatile uint32_t *)aud_reg(ch, AUDX_LC) = (uint32_t)(uintptr_t)p;
}

/* `n` scanlines (64 us each): long enough for Paula's DMA to stop or start on a channel. */
static void wait_lines(int32_t n)
{
    uint16_t line = (uint16_t)(_custom->vhposr >> 8);
    while (n > 0) {
        const uint16_t now = (uint16_t)(_custom->vhposr >> 8);
        if (now != line) {
            line = now;
            n--;
        }
    }
}

const char *TitleMod_File(int32_t which)
{
    switch (which) {
    case TITLE_MUSIC_SENSI11: return "sound/SENSI11.MOD";
    case TITLE_MUSIC_SENSI12: return "sound/SENSI12.MOD";
    default:                  return 0;
    }
}

int32_t TitleMod_Start(uint8_t *mod, uint32_t size)
{
    uint32_t tag, at;
    uint8_t npat = 0;
    TitleMod_Stop();
    if (size < MOD_HEADER_BYTES)
        return 0;
    tag = BE_READ_U32(mod + 1080);
    if (tag != 0x4D2E4B2Eu /* M.K. */ && tag != 0x4D214B21u /* M!K! */ &&
        tag != 0x464C5434u /* FLT4 */ && tag != 0x3443484Eu /* 4CHN */)
        return 0;
    s_songLen = mod[950];
    if (s_songLen == 0 || s_songLen > 128)
        return 0;
    s_order = mod + 952;
    for (int32_t i = 0; i < 128; i++)
        if (s_order[i] >= npat)
            npat = (uint8_t)(s_order[i] + 1);
    s_patterns = mod + MOD_HEADER_BYTES;
    at = MOD_HEADER_BYTES + (uint32_t)npat * MOD_PATTERN_BYTES;
    for (int32_t i = 0; i < MOD_SAMPLES; i++) {
        const uint8_t *h = mod + 20 + i * 30;
        ModSample *s = &s_smp[i];
        s->lenWords = BE_READ_U16(h + 22);
        s->volume = h[25] > 64 ? 64 : h[25];
        s->repStartWords = BE_READ_U16(h + 26);
        s->repLenWords = BE_READ_U16(h + 28);
        s->data = mod + at;
        at += (uint32_t)s->lenWords * 2u;
        if (s->repLenWords > 1 && (uint32_t)s->repStartWords + s->repLenWords > s->lenWords)
            s->repLenWords = 1;             /* (a loop past the end: played once) */
    }
    if (at > size)                          /* (the samples cut short: not the whole module) */
        return 0;
    for (int32_t c = 0; c < 4; c++) {
        s_ch[c] = (ModChannel){ 0 };
        s_ch[c].smp = &s_smp[0];
    }
    s_speed = 6;
    s_tick = 0;
    s_pos = 0;
    s_row = 0;
    s_nextPos = s_nextRow = -1;
    _custom->dmacon = 0x000F;
    s_playing = 1;
    return 1;
}

void TitleMod_Stop(void)
{
    s_playing = 0;
    _custom->dmacon = 0x000F;
    for (int32_t c = 0; c < 4; c++)
        *aud_reg(c, AUDX_VOL) = 0;
}

int32_t TitleMod_Playing(void)
{
    return s_playing;
}

static void clamp_period(ModChannel *ch)
{
    if (ch->period < 113) ch->period = 113;
    if (ch->period > 856) ch->period = 856;
}

static void volume_slide(ModChannel *ch)
{
    ch->volume += (ch->param >> 4) ? (int16_t)(ch->param >> 4) : -(int16_t)(ch->param & 15);
    if (ch->volume < 0) ch->volume = 0;
    if (ch->volume > 64) ch->volume = 64;
}

/* A row: notes, samples and the effects that act on its first tick. */
static void play_row(void)
{
    const uint8_t *row = s_patterns + (uint32_t)s_order[s_pos] * MOD_PATTERN_BYTES + (uint32_t)s_row * 16u;
    uint16_t trigger = 0;
    uint32_t offset[4] = { 0, 0, 0, 0 };

    for (int32_t c = 0; c < 4; c++) {
        ModChannel *ch = &s_ch[c];
        const uint8_t *n = row + c * 4;
        const uint8_t smp = (uint8_t)((n[0] & 0xF0) | (n[2] >> 4));
        const uint16_t period = (uint16_t)(((n[0] & 0x0F) << 8) | n[1]);
        ch->effect = n[2] & 0x0F;
        ch->param = n[3];
        if (smp >= 1 && smp <= MOD_SAMPLES) {
            ch->smp = &s_smp[smp - 1];
            ch->volume = ch->smp->volume;
        }
        if (period) {
            if (ch->effect == 0x3) {        /* tone portamento: slide there, no new note */
                ch->portaTarget = period;
                if (ch->param)
                    ch->portaSpeed = ch->param;
            } else if (ch->smp->lenWords > 1) {
                ch->period = period;
                trigger |= (uint16_t)(1u << c);
                if (ch->effect == 0x9)
                    offset[c] = (uint32_t)ch->param * 256u;
            }
        }
        switch (ch->effect) {
        case 0xB:
            s_nextPos = ch->param;
            if (s_nextRow < 0)
                s_nextRow = 0;
            break;
        case 0xC:
            ch->volume = ch->param > 64 ? 64 : ch->param;
            break;
        case 0xD:
            if (s_nextPos < 0)
                s_nextPos = (int16_t)(s_pos + 1);
            s_nextRow = (int16_t)((ch->param >> 4) * 10 + (ch->param & 15));
            if (s_nextRow > 63)
                s_nextRow = 0;
            break;
        case 0xE:
            if ((ch->param >> 4) == 0xA) { ch->volume += ch->param & 15; if (ch->volume > 64) ch->volume = 64; }
            if ((ch->param >> 4) == 0xB) { ch->volume -= ch->param & 15; if (ch->volume < 0) ch->volume = 0; }
            break;
        case 0xF:
            if (ch->param && ch->param < 32)
                s_speed = ch->param;
            break;
        default:
            break;
        }
    }

    if (trigger) {
        _custom->dmacon = trigger;                          /* their DMA off */
        for (int32_t c = 0; c < 4; c++) {
            if (!(trigger & (1u << c)))
                continue;
            const ModSample *s = s_ch[c].smp;
            uint32_t off = offset[c] < (uint32_t)s->lenWords * 2u ? offset[c] : 0;
            aud_ptr(c, s->data + off);
            *aud_reg(c, AUDX_LEN) = (uint16_t)(s->lenWords - off / 2u);
            *aud_reg(c, AUDX_PER) = s_ch[c].period;
        }
        wait_lines(5);
        _custom->dmacon = (uint16_t)(0x8000u | trigger);    /* on: Paula latches the new samples */
        wait_lines(5);
        for (int32_t c = 0; c < 4; c++) {                   /* ... and what each repeats */
            if (!(trigger & (1u << c)))
                continue;
            const ModSample *s = s_ch[c].smp;
            if (s->repLenWords > 1) {
                aud_ptr(c, s->data + (uint32_t)s->repStartWords * 2u);
                *aud_reg(c, AUDX_LEN) = s->repLenWords;
            } else {
                aud_ptr(c, s->data);                        /* (its first word: silence, as PT) */
                *aud_reg(c, AUDX_LEN) = 1;
            }
        }
    }
}

/* The effects that act on the ticks after a row's first. */
static void play_effects(void)
{
    for (int32_t c = 0; c < 4; c++) {
        ModChannel *ch = &s_ch[c];
        switch (ch->effect) {
        case 0x1: ch->period = (uint16_t)(ch->period - ch->param); clamp_period(ch); break;
        case 0x2: ch->period = (uint16_t)(ch->period + ch->param); clamp_period(ch); break;
        case 0x3:
            if (ch->portaTarget) {
                if (ch->period < ch->portaTarget) {
                    ch->period = (uint16_t)(ch->period + ch->portaSpeed);
                    if (ch->period > ch->portaTarget) ch->period = ch->portaTarget;
                } else if (ch->period > ch->portaTarget) {
                    ch->period = (uint16_t)(ch->period - ch->portaSpeed);
                    if (ch->period < ch->portaTarget) ch->period = ch->portaTarget;
                }
            }
            break;
        case 0xA: volume_slide(ch); break;
        default: break;
        }
        if (ch->period)
            *aud_reg(c, AUDX_PER) = ch->period;
    }
}

void TitleMod_Tick(void)
{
    if (!s_playing)
        return;
    if (s_tick == 0)
        play_row();
    else
        play_effects();
    for (int32_t c = 0; c < 4; c++)
        *aud_reg(c, AUDX_VOL) = (uint16_t)((uint32_t)s_ch[c].volume * _audioState.channelVolume[c] / 64u);
    if (++s_tick < s_speed)
        return;
    s_tick = 0;
    if (s_nextPos >= 0 || s_nextRow >= 0) {     /* B / D: on from where they said */
        s_pos = (uint8_t)(s_nextPos >= 0 ? s_nextPos : s_pos);
        s_row = (uint8_t)(s_nextRow >= 0 ? s_nextRow : 0);
        s_nextPos = s_nextRow = -1;
    } else if (++s_row < 64) {
        return;
    } else {
        s_row = 0;
        s_pos++;
    }
    if (s_pos >= s_songLen)                     /* the end: from the top again */
        s_pos = 0;
}

#else
typedef int title_mod_sdl_has_none;            /* (ISO C: a translation unit is not empty) */
#endif /* !SWOS_SDL_BUILD */
