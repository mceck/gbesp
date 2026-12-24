// gbe.h - Game Boy emulator, single header library
//
// Define GBE_IMPLEMENTATION in exactly one C file before including it:
//
//     #define GBE_IMPLEMENTATION
//     #include "gbe.h"
//
// Everywhere else include it as a normal header. Usage:
//
//     static GBE_System gb;
//     static gbe_pixel_t screen[GBE_SCREEN_RES];
//     gb.ppu.screen = screen;
//     if (!gbe_cartridge_init(&gb.cartridge, rom, rom_size)) return 1;
//     gbe_init(&gb);
//     while (true) {
//         gbe_set_buttons(&gb, GBE_BTN_A | GBE_BTN_LEFT);
//         if (gbe_run_frame(&gb)) show(screen);        // GBE_SCREEN_W x GBE_SCREEN_H
//         play(gb.apu.samples, gb.apu.sample_count);   // stereo, GBE_SAMPLE_RATE
//     }
//
// Define GBE_GBCOLOR to support Game Boy Color games too. It changes the types
// below, so it must be defined wherever this file is included. The same goes for
// GBE_RGB565, which changes the format of the pixels.

#ifndef GBE_H
#define GBE_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdatomic.h>

// Attributes of the public functions and of the internal ones: define them
// before including the implementation to change linkage, inlining or section
#ifndef GBE_DEF
#define GBE_DEF extern
#endif
#ifndef GBE_INLINE
#define GBE_INLINE static inline
#endif

#define GBE_ALWAYS_INLINE static inline __attribute__((always_inline))
#define GBE_NOINLINE      static __attribute__((noinline))

#define GBE_SCREEN_W 160
#define GBE_SCREEN_H 144
#define GBE_SCREEN_RES (GBE_SCREEN_W*GBE_SCREEN_H)

#define GBE_PPU_LY 0x44 // I/O register with the current line

#define GBE_FRAME_CYCLES 17556 // 154 lines of 114 machine cycles

// One stereo sample every 32 machine cycles
#define GBE_SAMPLE_RATE   32768
#define GBE_SAMPLE_CYCLES 32
#define GBE_MAX_SAMPLES    560 // a frame is 549

// Pixels are drawn directly in the format of the display
#ifdef GBE_RGB565
typedef uint16_t gbe_pixel_t; // big endian, as SPI displays want it
#define GBE_PIXEL(r, g, b) __builtin_bswap16(((r) >> 3) << 11 | ((g) >> 2) << 5 | (b) >> 3)
#else
typedef uint32_t gbe_pixel_t; // bytes in RGBA order
#define GBE_PIXEL(r, g, b) (0xFF000000u | (uint32_t)(b) << 16 | (g) << 8 | (r))
#endif

typedef enum {
    GBE_MBC_NONE,
    GBE_MBC1,
    GBE_MBC3,
    GBE_MBC5
} GBE_MBC;

// GBE_MBC3 real time clock, in the format emulators append to .sav files
typedef struct {
    uint32_t regs[5];    // seconds, minutes, hours, days low, days high + flags
    uint32_t latched[5]; // copy seen by the game
    int64_t updated;     // unix time regs refer to
} GBE_RTC;

typedef struct {
    const uint8_t* rom;
    size_t rom_size;
    uint8_t* ram; // followed by the clock, so that a save is a single block
    size_t ram_size;
    size_t save_size; // 0 without a battery
    GBE_RTC* rtc;     // NULL without a clock

    // Mapper registers
    GBE_MBC mbc;
    bool ram_enabled;
    uint16_t rom_bank;
    uint8_t ram_bank; // on GBE_MBC1 also the high bits of the ROM bank
    bool mode;        // GBE_MBC1: ram_bank applies to 0x0000 and 0xA000 too

    // Banks currently visible to the CPU, derived from the registers
    const uint8_t* rom_lo; // 0x0000-0x3FFF
    const uint8_t* rom_hi; // 0x4000-0x7FFF
    uint8_t* ram_window;   // 0xA000-0xBFFF, NULL when not accessible

    // Save scheduling, in frames
    bool written;
    uint16_t unsaved;
    uint16_t idle;
} GBE_Cartridge;

typedef struct {
    bool on;
    uint32_t timer;  // clocks to the next waveform step
    uint8_t pos;     // waveform step
    uint16_t length; // 256 Hz ticks left
    uint8_t volume;
    uint8_t env_timer;
} GBE_Channel;

typedef struct {
    uint8_t regs[0x30]; // 0xFF10-0xFF3F
    GBE_Channel ch[4];
    uint16_t lfsr;
    bool sweep_on;
    uint16_t sweep_freq;
    uint8_t sweep_timer;
    uint16_t sequencer; // samples since power on: clocks length, sweep and envelope
    uint32_t clock;     // time reached so far
    int32_t dc[2];      // running average removed from the output, 24.8 fixed point
    int16_t samples[GBE_MAX_SAMPLES][2];
    int sample_count;
} GBE_APU;

typedef struct GBE_System GBE_System;

typedef struct {
#ifdef GBE_GBCOLOR
    uint8_t vram[0x4000]; // 2 banks: the second also holds the tile attributes
    uint8_t wram[0x8000]; // 8 banks of 0x1000
#else
    uint8_t vram[0x2000];
    uint8_t wram[0x2000];
#endif
    uint8_t oam[0xA0];
    uint8_t io[0x80];
    uint8_t hram[0x7F];
    uint8_t ie;
} GBE_Mem;

// Pressed buttons: d-pad in the low nibble, the rest in the high one, ordered as in GBE_JOYP
typedef enum {
    GBE_BTN_RIGHT  = 1<<0,
    GBE_BTN_LEFT   = 1<<1,
    GBE_BTN_UP     = 1<<2,
    GBE_BTN_DOWN   = 1<<3,
    GBE_BTN_A      = 1<<4,
    GBE_BTN_B      = 1<<5,
    GBE_BTN_SELECT = 1<<6,
    GBE_BTN_START  = 1<<7
} GBE_Button;

typedef struct {
    union { // little endian only
        uint16_t reg[6]; // GBE_Register
        uint8_t reg8[8]; // GBE_Register8Bit
    };
    uint8_t cycle_clocks; // clocks in a cycle: 2, or 1 at double speed
    bool ime;
    bool ime_pending;
    bool halted;
    bool attention; // something other than the next instruction may have to be run
} GBE_CPU;

typedef struct {
    uint8_t next_mode; // entered at the next GBE_EVENT_PPU
    uint8_t window_line;
    bool frame_ready;
    bool stat_line; // OR of the enabled STAT interrupt sources
    uint8_t bg_color[8 + GBE_SCREEN_W + 8]; // color 0-3, then as in the tile attributes: palette << 2,
                                            // priority 0x80. Tiles may stick out on both sides
    gbe_pixel_t* screen; // GBE_SCREEN_RES pixels, given by the platform. Not needed with start_line

    // A platform with a second core can draw lines there: start_line sets
    // drawing and returns, the other core calls gbe_draw_line and clears it
    void (*start_line)(GBE_System* gb);
    atomic_bool drawing;
} GBE_PPU;

#ifdef GBE_GBCOLOR
typedef struct {
    bool on;                  // false when running a Game Boy game
    uint16_t palettes[2][32]; // background and sprites, 8 palettes of 4 colors, 0bXBBBBBGGGGGRRRRR.
                              // Game Boy games use BGP on the first of the background,
                              // OBP0 and OBP1 on the first two of the sprites
    gbe_pixel_t pixels[2][32]; // the same, as shown
    uint8_t* vram;            // bank visible at 0x8000
    uint8_t* wram;            // bank visible at 0xD000
    uint8_t key_palette;      // see gbe_next_palette: 0 is the one of the title
    uint16_t dma_src;
    uint16_t dma_dst;    // offset in the VRAM bank
    uint8_t dma_blocks;  // of 16 bytes, still to be copied one per HBLANK
    uint16_t dma_stall;  // CPU cycles taken by the copy
} GBE_Color;
#endif

typedef uint16_t gbeptr_t;

// Things that happen at a known time: until the next one only the CPU has to run
typedef enum {
    GBE_EVENT_PPU,   // the PPU changes mode
    GBE_EVENT_TIMER, // TIMA overflows
    GBE_EVENT_FRAME, // a frame has passed, even if the screen is off
    GBE_EVENT_COUNT
} GBE_Event;

struct GBE_System {
    // Time in clocks of half a machine cycle. It wraps around: only differences are meaningful
    uint32_t clock;
    uint32_t next_event; // the first of events
    uint32_t events[GBE_EVENT_COUNT];
    GBE_CPU cpu;
    const uint8_t* pages[16]; // memory seen by the CPU every 0x1000 bytes, NULL if not a plain read
    uint32_t div_start; // when DIV was 0
    uint32_t tima_div;  // gbe_div up to which TIMA has been counted
    uint8_t buttons;    // GBE_Button mask
    GBE_Cartridge cartridge;
    GBE_Mem mem;
    GBE_PPU ppu;
    GBE_APU apu;
#ifdef GBE_GBCOLOR
    GBE_Color color;
#endif
};

// Powers on the system. To be called after gbe_cartridge_init: with GBE_GBCOLOR
// the cartridge tells which model to start
GBE_DEF void gbe_init(GBE_System* gb);

// Borrows rom and allocates the cartridge RAM. False if the cartridge is not supported
GBE_DEF bool gbe_cartridge_init(GBE_Cartridge* cart, const uint8_t* rom, size_t rom_size);

// Frees the cartridge RAM: the ROM still belongs to the caller
GBE_DEF void gbe_cartridge_free(GBE_Cartridge* cart);

// To be called once per frame: true when ram[0..save_size) should be stored.
// Waits for a second without writes, but some games use the RAM all the time:
// those are saved every minute.
GBE_DEF bool gbe_cartridge_save_due(GBE_Cartridge* cart);

GBE_DEF void gbe_print_rom_info(const GBE_Cartridge* cart);

// Sets the pressed buttons, as a GBE_Button mask
GBE_DEF void gbe_set_buttons(GBE_System* gb, uint8_t buttons);

// Changes the colors given to a Game Boy game, going through the 12 palettes that
// the Color offers at power on and back to the one of the title.
// Does nothing on Color games and without GBE_GBCOLOR
GBE_DEF void gbe_next_palette(GBE_System* gb);

// Runs until VBLANK, or for the length of a frame if the screen is off. Returns
// true if there is a new frame in ppu.screen. The audio is in apu.samples
GBE_DEF bool gbe_run_frame(GBE_System* gb);

// Draws the current line, mem.io[GBE_PPU_LY], in the GBE_SCREEN_W pixels of line.
// Only needed by platforms that set ppu.start_line
GBE_DEF void gbe_draw_line(GBE_System* gb, gbe_pixel_t* line);

#endif // GBE_H

#ifdef GBE_IMPLEMENTATION
#undef GBE_IMPLEMENTATION // the header may be included again

#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <time.h>

// --------------------------------------------------------------------------
// Logging
// --------------------------------------------------------------------------

typedef enum {
    GBE_LOG_DEBUG,
    GBE_LOG_INFO,
    GBE_LOG_WARN,
    GBE_LOG_ERROR
} GBE_LogLevel;

#ifndef GBE_LOG_LEVEL
#define GBE_LOG_LEVEL GBE_LOG_INFO
#endif // GBE_LOG_LEVEL

// The level is checked here because a variadic function is never inlined
#define gbe_log(level, ...) do { if (GBE_LOG_LEVEL <= (level)) gbe_log_handler(level, __VA_ARGS__); } while (0)
#define gbe_log_debug(...) gbe_log(GBE_LOG_DEBUG, __VA_ARGS__)
#define gbe_log_info(...)  gbe_log(GBE_LOG_INFO, __VA_ARGS__)
#define gbe_log_warn(...)  gbe_log(GBE_LOG_WARN, __VA_ARGS__)
#define gbe_log_error(...) gbe_log(GBE_LOG_ERROR, __VA_ARGS__)

#define GBE_UNREACHABLE()                                                        \
    do {                                                                     \
        gbe_log_error("UNREACHABLE CODE: %s::%s::%d", __FILE__, __func__, __LINE__); \
        abort();                                                             \
    } while (0)

GBE_INLINE void gbe_log_handler(int level, const char *fmt, ...) {
    FILE *log_file = level >= GBE_LOG_ERROR ? stderr : stdout;
    va_list args;
    va_start(args, fmt);
    switch (level) {
    case GBE_LOG_DEBUG:
        fprintf(log_file, "[DEBUG] ");
        break;
    case GBE_LOG_INFO:
        fprintf(log_file, "[INFO] ");
        break;
    case GBE_LOG_WARN:
        fprintf(log_file, "[WARN] ");
        break;
    case GBE_LOG_ERROR:
        fprintf(log_file, "[ERROR] ");
        break;
    default:
        fprintf(log_file, "[LOG] ");
        break;
    }
    vfprintf(log_file, fmt, args);
    fputc('\n', log_file);
    va_end(args);
}

// --------------------------------------------------------------------------
// Audio
// --------------------------------------------------------------------------

#define GBE_APU_SAMPLE_CLOCKS (GBE_SAMPLE_CYCLES * 4)

// Registers, as offsets from 0xFF10. Each channel has 5: NRx0-NRx4
#define GBE_APU_NR50 0x14
#define GBE_APU_NR51 0x15
#define GBE_APU_NR52 0x16
#define GBE_APU_WAVE 0x20

enum { GBE_CH_SWEEP, GBE_CH_SQUARE, GBE_CH_WAVE, GBE_CH_NOISE, GBE_CH_COUNT };

GBE_INLINE uint8_t* gbe_apu_channel_regs(GBE_APU* apu, int i) {
    return &apu->regs[i * 5];
}

GBE_INLINE uint16_t gbe_apu_freq(const uint8_t* r) {
    return (r[4] & 7) << 8 | r[3];
}

GBE_INLINE bool gbe_apu_dac_on(GBE_APU* apu, int i) {
    const uint8_t* r = gbe_apu_channel_regs(apu, i);
    return i == GBE_CH_WAVE ? r[0] & 0x80 : r[2] & 0xF8;
}

// Clocks between two waveform steps
GBE_INLINE uint32_t gbe_apu_period(GBE_APU* apu, int i) {
    const uint8_t* r = gbe_apu_channel_regs(apu, i);
    if (i == GBE_CH_NOISE) {
        uint32_t divisor = r[3] & 7 ? (r[3] & 7) * 16 : 8;
        return divisor << (r[3] >> 4);
    }
    return (2048 - gbe_apu_freq(r)) * (i == GBE_CH_WAVE ? 2 : 4);
}

// Current output, 0-15
GBE_INLINE uint8_t gbe_apu_level(GBE_APU* apu, int i) {
    static const uint8_t duty[] = {0x80, 0x81, 0xE1, 0x7E};
    static const uint8_t wave_shift[] = {4, 0, 1, 2};
    const GBE_Channel* ch = &apu->ch[i];
    const uint8_t* r = gbe_apu_channel_regs(apu, i);
    if (i == GBE_CH_WAVE) {
        uint8_t pair = apu->regs[GBE_APU_WAVE + ch->pos / 2];
        uint8_t level = ch->pos % 2 ? pair & 0x0F : pair >> 4;
        return level >> wave_shift[(r[2] >> 5) & 3];
    }
    bool high = i == GBE_CH_NOISE ? !(apu->lfsr & 1) : (duty[r[1] >> 6] >> (ch->pos % 8)) & 1;
    return high ? ch->volume : 0;
}

GBE_INLINE void gbe_apu_step_wave(GBE_APU* apu, int i) {
    if (i == GBE_CH_NOISE) {
        uint16_t bit = (apu->lfsr ^ (apu->lfsr >> 1)) & 1;
        apu->lfsr = (apu->lfsr >> 1) | (bit << 14);
        if (gbe_apu_channel_regs(apu, i)[3] & (1<<3)) apu->lfsr = (apu->lfsr & ~(1<<6)) | (bit << 6);
    } else {
        apu->ch[i].pos = (apu->ch[i].pos + 1) % 32;
    }
}

// Output summed over one sample, so that steps shorter than a sample are averaged
GBE_INLINE int gbe_apu_channel_sample(GBE_APU* apu, int i) {
    GBE_Channel* ch = &apu->ch[i];
    if (!ch->on) return 0;
    int sum = 0;
    uint32_t left = GBE_APU_SAMPLE_CLOCKS;
    while (ch->timer <= left) {
        sum += gbe_apu_level(apu, i) * ch->timer;
        left -= ch->timer;
        ch->timer = gbe_apu_period(apu, i);
        gbe_apu_step_wave(apu, i);
    }
    ch->timer -= left;
    return sum + gbe_apu_level(apu, i) * left;
}

GBE_INLINE void gbe_apu_clock_length(GBE_APU* apu, int i) {
    GBE_Channel* ch = &apu->ch[i];
    if ((gbe_apu_channel_regs(apu, i)[4] & (1<<6)) && ch->length > 0 && --ch->length == 0) ch->on = false;
}

GBE_INLINE void gbe_apu_clock_envelope(GBE_APU* apu, int i) {
    GBE_Channel* ch = &apu->ch[i];
    uint8_t env = gbe_apu_channel_regs(apu, i)[2];
    if ((env & 7) == 0 || --ch->env_timer > 0) return;
    ch->env_timer = env & 7;
    if (env & (1<<3)) { if (ch->volume < 15) ch->volume++; }
    else              { if (ch->volume > 0)  ch->volume--; }
}

// Next sweep frequency: going past the maximum turns the channel off
GBE_INLINE uint16_t gbe_apu_sweep_next(GBE_APU* apu) {
    uint8_t sweep = apu->regs[0];
    uint16_t delta = apu->sweep_freq >> (sweep & 7);
    uint16_t freq = sweep & (1<<3) ? apu->sweep_freq - delta : apu->sweep_freq + delta;
    if (freq > 2047) apu->ch[GBE_CH_SWEEP].on = false;
    return freq;
}

GBE_INLINE void gbe_apu_reload_sweep(GBE_APU* apu) {
    uint8_t pace = (apu->regs[0] >> 4) & 7;
    apu->sweep_timer = pace ? pace : 8;
}

GBE_INLINE void gbe_apu_clock_sweep(GBE_APU* apu) {
    uint8_t* r = apu->regs;
    if (--apu->sweep_timer > 0) return;
    gbe_apu_reload_sweep(apu);
    if (!apu->sweep_on || !(r[0] & 0x70)) return;
    uint16_t freq = gbe_apu_sweep_next(apu);
    if (freq > 2047 || !(r[0] & 7)) return;
    apu->sweep_freq = freq;
    r[3] = freq & 0xFF;
    r[4] = (r[4] & ~7) | freq >> 8;
    gbe_apu_sweep_next(apu);
}

// 512 Hz: length on even steps, sweep on 2 and 6, envelope on 7
GBE_INLINE void gbe_apu_clock_sequencer(GBE_APU* apu) {
    if (++apu->sequencer % (GBE_SAMPLE_RATE / 512) != 0) return;
    int step = (apu->sequencer / (GBE_SAMPLE_RATE / 512) - 1) % 8;
    if (step % 2 == 0) for (int i = 0; i < GBE_CH_COUNT; i++) gbe_apu_clock_length(apu, i);
    if (step % 4 == 2) gbe_apu_clock_sweep(apu);
    if (step == 7) {
        gbe_apu_clock_envelope(apu, GBE_CH_SWEEP);
        gbe_apu_clock_envelope(apu, GBE_CH_SQUARE);
        gbe_apu_clock_envelope(apu, GBE_CH_NOISE);
    }
}

GBE_INLINE void gbe_apu_sample(GBE_APU* apu) {
    int out[2] = {0};
    uint8_t pan = apu->regs[GBE_APU_NR51], volume = apu->regs[GBE_APU_NR50];
    if (apu->regs[GBE_APU_NR52] & 0x80) {
        gbe_apu_clock_sequencer(apu);
        for (int i = 0; i < GBE_CH_COUNT; i++) {
            int level = gbe_apu_channel_sample(apu, i);
            if (pan & (0x10 << i)) out[0] += level;
            if (pan & (0x01 << i)) out[1] += level;
        }
        out[0] *= ((volume >> 4) & 7) + 1;
        out[1] *= (volume & 7) + 1;
    }
    if (apu->sample_count == GBE_MAX_SAMPLES) return;
    int16_t* sample = apu->samples[apu->sample_count++];
    for (int side = 0; side < 2; side++) {
        int ac = out[side] - (apu->dc[side] >> 8);
        apu->dc[side] += ac;
        sample[side] = ac / 2; // |ac| <= 4 channels * 15 * 128 clocks * volume 8
    }
}

// The APU runs lazily: it catches up with the CPU when a register is
// accessed and at the end of each frame
GBE_INLINE void gbe_apu_run(GBE_APU* apu, uint32_t clock) {
    while (clock - apu->clock >= 2 * GBE_SAMPLE_CYCLES) {
        gbe_apu_sample(apu);
        apu->clock += 2 * GBE_SAMPLE_CYCLES;
    }
}

GBE_INLINE void gbe_apu_trigger(GBE_APU* apu, int i) {
    GBE_Channel* ch = &apu->ch[i];
    const uint8_t* r = gbe_apu_channel_regs(apu, i);
    ch->on = gbe_apu_dac_on(apu, i);
    if (ch->length == 0) ch->length = i == GBE_CH_WAVE ? 256 : 64;
    ch->timer = gbe_apu_period(apu, i);
    ch->volume = r[2] >> 4;
    ch->env_timer = r[2] & 7 ? r[2] & 7 : 8;
    if (i == GBE_CH_WAVE) ch->pos = 0;
    if (i == GBE_CH_NOISE) apu->lfsr = 0x7FFF;
    if (i == GBE_CH_SWEEP) {
        apu->sweep_freq = gbe_apu_freq(r);
        apu->sweep_on = r[0] & 0x77;
        gbe_apu_reload_sweep(apu);
        if (r[0] & 7) gbe_apu_sweep_next(apu);
    }
}

GBE_INLINE uint8_t gbe_apu_read(GBE_APU* apu, uint8_t reg, uint32_t clock) {
    static const uint8_t unreadable[GBE_APU_WAVE] = { // bits that always read as 1
        0x80, 0x3F, 0x00, 0xFF, 0xBF,
        0xFF, 0x3F, 0x00, 0xFF, 0xBF,
        0x7F, 0xFF, 0x9F, 0xFF, 0xBF,
        0xFF, 0xFF, 0x00, 0x00, 0xBF,
        0x00, 0x00, 0x70,
        0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF
    };
    if (reg >= GBE_APU_WAVE) return apu->regs[reg];
    uint8_t value = apu->regs[reg] | unreadable[reg];
    if (reg == GBE_APU_NR52) {
        gbe_apu_run(apu, clock);
        for (int i = 0; i < GBE_CH_COUNT; i++) value |= apu->ch[i].on << i;
    }
    return value;
}

GBE_INLINE void gbe_apu_write(GBE_APU* apu, uint8_t reg, uint8_t value, uint32_t clock) {
    gbe_apu_run(apu, clock);
    if (reg == GBE_APU_NR52) {
        bool was_on = apu->regs[GBE_APU_NR52] & 0x80, on = value & 0x80;
        if (was_on && !on) {
            memset(apu->regs, 0, GBE_APU_NR52);
            memset(apu->ch, 0, sizeof(apu->ch));
        }
        if (!was_on && on) apu->sequencer = 0;
        apu->regs[GBE_APU_NR52] = value & 0x80;
        return;
    }
    bool powered = apu->regs[GBE_APU_NR52] & 0x80;
    if (reg < GBE_APU_WAVE && !powered) return;
    apu->regs[reg] = value;
    if (reg >= GBE_CH_COUNT * 5) return;

    int i = reg / 5;
    GBE_Channel* ch = &apu->ch[i];
    if (reg % 5 == 1) ch->length = i == GBE_CH_WAVE ? 256 - value : 64 - (value & 0x3F);
    if (reg % 5 == 4 && (value & 0x80)) gbe_apu_trigger(apu, i);
    if (!gbe_apu_dac_on(apu, i)) ch->on = false;
}

// State left by the boot ROM
GBE_INLINE void gbe_apu_init(GBE_APU* apu) {
    memset(apu, 0, sizeof(*apu));
    apu->regs[GBE_APU_NR50] = 0x77;
    apu->regs[GBE_APU_NR51] = 0xF3;
    apu->regs[GBE_APU_NR52] = 0x80;
}

// --------------------------------------------------------------------------
// Cartridge
// --------------------------------------------------------------------------

#define GBE_ROM_BANK_SIZE 0x4000
#define GBE_RAM_BANK_SIZE 0x2000

#define GBE_RTC_HALT  0x40
#define GBE_RTC_CARRY 0x80

GBE_INLINE void gbe_rtc_update(GBE_RTC* rtc) {
    int64_t now = time(NULL), elapsed = now - rtc->updated;
    rtc->updated = now;
    // A platform without a battery-backed clock restarts from 0: the time spent off is lost
    if (elapsed <= 0 || (rtc->regs[4] & GBE_RTC_HALT)) return;

    uint32_t* r = rtc->regs;
    int64_t days = r[3] | (r[4] & 1) << 8;
    int64_t t = ((days * 24 + r[2]) * 60 + r[1]) * 60 + r[0] + elapsed;
    r[0] = t % 60; t /= 60;
    r[1] = t % 60; t /= 60;
    r[2] = t % 24; t /= 24;
    r[3] = t & 0xFF;
    r[4] = (r[4] & GBE_RTC_CARRY) | ((t >> 8) & 1) | (t > 511 ? GBE_RTC_CARRY : 0);
}

GBE_INLINE void gbe_cartridge_map(GBE_Cartridge* cart) {
    size_t lo = 0, hi = cart->rom_bank, ram = cart->ram_bank;
    if (cart->mbc == GBE_MBC1) {
        size_t high_bits = (size_t)cart->ram_bank << 5;
        hi |= high_bits;
        if (cart->mode) lo = high_bits;
        else            ram = 0;
    }
    size_t ram_banks = cart->mbc == GBE_MBC5 ? 16 : 8; // MBC3 banks 8-C are the clock

    // Banks past the end wrap around, as the extra address lines are not connected
    cart->rom_lo = cart->rom + lo * GBE_ROM_BANK_SIZE % cart->rom_size;
    cart->rom_hi = cart->rom + hi * GBE_ROM_BANK_SIZE % cart->rom_size;
    bool accessible = cart->ram_size > 0 && cart->ram_enabled && ram < ram_banks;
    cart->ram_window = accessible ? cart->ram + ram * GBE_RAM_BANK_SIZE % cart->ram_size : NULL;
}

// Writes to 0x0000-0x7FFF set the mapper registers
GBE_INLINE void gbe_cartridge_write(GBE_Cartridge* cart, uint16_t addr, uint8_t value) {
    if (cart->mbc == GBE_MBC_NONE) return;
    switch (addr >> 13) {
    case 0: cart->ram_enabled = (value & 0x0F) == 0x0A; break;
    case 1:
        if (cart->mbc == GBE_MBC5) { // 9 bits in two registers, and bank 0 is allowed
            if (addr < 0x3000) cart->rom_bank = (cart->rom_bank & 0x100) | value;
            else               cart->rom_bank = (cart->rom_bank & 0xFF) | (value & 1) << 8;
            break;
        }
        cart->rom_bank = value & (cart->mbc == GBE_MBC1 ? 0x1F : 0x7F);
        if (cart->rom_bank == 0) cart->rom_bank = 1;
        break;
    case 2: cart->ram_bank = value & (cart->mbc == GBE_MBC1 ? 0x03 : 0x0F); break;
    case 3:
        if (cart->rtc && !cart->mode && value == 1) {
            gbe_rtc_update(cart->rtc);
            memcpy(cart->rtc->latched, cart->rtc->regs, sizeof(cart->rtc->regs));
        }
        cart->mode = value & 1;
        break;
    }
    gbe_cartridge_map(cart);
}

// Clock register selected at 0xA000-0xBFFF, or -1
GBE_INLINE int gbe_cartridge_rtc_reg(const GBE_Cartridge* cart) {
    bool selected = cart->rtc && cart->ram_enabled && cart->ram_bank >= 0x08 && cart->ram_bank <= 0x0C;
    return selected ? cart->ram_bank - 0x08 : -1;
}

GBE_INLINE uint8_t gbe_cartridge_ram_read(const GBE_Cartridge* cart, uint16_t offset) {
    if (cart->ram_window) return cart->ram_window[offset];
    int reg = gbe_cartridge_rtc_reg(cart);
    return reg < 0 ? 0xFF : cart->rtc->latched[reg];
}

GBE_INLINE void gbe_cartridge_ram_write(GBE_Cartridge* cart, uint16_t offset, uint8_t value) {
    int reg = gbe_cartridge_rtc_reg(cart);
    if (cart->ram_window) {
        cart->ram_window[offset] = value;
    } else if (reg >= 0) {
        gbe_rtc_update(cart->rtc);
        cart->rtc->regs[reg] = value;
    } else {
        return;
    }
    cart->written = true;
}

GBE_DEF bool gbe_cartridge_save_due(GBE_Cartridge* cart) {
    if (cart->written) cart->idle = 0;
    else               cart->idle++;
    if (cart->written || cart->unsaved > 0) cart->unsaved++;
    cart->written = false;
    if (cart->save_size == 0 || cart->unsaved == 0) return false;
    if (cart->idle < 60 && cart->unsaved < 3600) return false;
    cart->unsaved = 0;
    return true;
}

GBE_DEF bool gbe_cartridge_init(GBE_Cartridge* cart, const uint8_t* rom, size_t rom_size) {
    static const uint8_t ram_banks[] = {0, 0, 1, 4, 16, 8};
    if (rom_size < 2 * GBE_ROM_BANK_SIZE || rom_size % GBE_ROM_BANK_SIZE != 0) {
        gbe_log_error("invalid ROM size: %zu", rom_size);
        return false;
    }

    uint8_t type = rom[0x0147], ram_code = rom[0x0149];
    GBE_MBC mbc;
    switch (type) {
    case 0x00: case 0x08: case 0x09: mbc = GBE_MBC_NONE; break;
    case 0x01: case 0x02: case 0x03: mbc = GBE_MBC1; break;
    case 0x0F: case 0x10: case 0x11: case 0x12: case 0x13: mbc = GBE_MBC3; break;
    case 0x19: case 0x1A: case 0x1B: case 0x1C: case 0x1D: case 0x1E: mbc = GBE_MBC5; break;
    default:
        gbe_log_error("unsupported cartridge type: %02X", type);
        return false;
    }
    if (ram_code >= sizeof(ram_banks)) {
        gbe_log_error("unsupported RAM size: %02X", ram_code);
        return false;
    }

    bool clock = type == 0x0F || type == 0x10;
    bool battery = clock || type == 0x03 || type == 0x09 || type == 0x13 || type == 0x1B || type == 0x1E;

    *cart = (GBE_Cartridge) {
        .rom = rom,
        .rom_size = rom_size,
        .ram_size = ram_banks[ram_code] * GBE_RAM_BANK_SIZE,
        .mbc = mbc,
        .ram_enabled = mbc == GBE_MBC_NONE,
        .rom_bank = 1,
    };
    size_t block_size = cart->ram_size + (clock ? sizeof(GBE_RTC) : 0);
    if (block_size > 0) {
        cart->ram = calloc(1, block_size);
        if (!cart->ram) {
            gbe_log_error("out of memory for the cartridge RAM");
            return false;
        }
    }
    if (battery) cart->save_size = block_size;
    if (clock) {
        cart->rtc = (GBE_RTC*)(cart->ram + cart->ram_size);
        cart->rtc->updated = time(NULL);
    }
    gbe_cartridge_map(cart);
    return true;
}

GBE_DEF void gbe_cartridge_free(GBE_Cartridge* cart) {
    free(cart->ram);
    *cart = (GBE_Cartridge) {0};
}

GBE_DEF void gbe_print_rom_info(const GBE_Cartridge* cartridge) {
    const uint8_t* rom = cartridge->rom;

    // Print the title (0x0134 to 0x0143)
    printf("Title: ");
    for (int i = 0x0134; i <= 0x0143; i++) {
        if (rom[i] == 0) break; // Stop at null terminator
        printf("%c", rom[i]);
    }
    printf("\n");

    // Print the cartridge type (0x0147)
    uint8_t cartridge_type = rom[0x0147];
    printf("Cartridge Type: 0x%02X\n", cartridge_type);

    // Print the ROM size (0x0148)
    uint8_t rom_size_code = rom[0x0148];
    size_t rom_size = 32 * 1024 << rom_size_code; // Size in bytes
    printf("ROM Size: %zu bytes\n", rom_size);

    printf("RAM Size: %zu bytes\n", cartridge->ram_size);

    uint8_t header_checksum = rom[0x014D];
    uint8_t calculated_checksum = 0;
    for (int i = 0x0134; i <= 0x014C; i++) {
        calculated_checksum = (calculated_checksum - rom[i] - 1);
    }
    printf("Header Checksum: 0x%02X (Calculated: 0x%02X) %s\n", header_checksum, calculated_checksum,
           (header_checksum == calculated_checksum) ? "OK" : "Mismatch");
}

// --------------------------------------------------------------------------
// Memory
// --------------------------------------------------------------------------

#define GBE_JOYP     0x00
#define GBE_TIMER_DIV  0x04
#define GBE_TIMER_TIMA 0x05
#define GBE_TIMER_TMA  0x06
#define GBE_TIMER_TAC  0x07
#define GBE_PPU_IF   0x0F
#define GBE_PPU_LCDC 0x40
#define GBE_PPU_STAT 0x41
#define GBE_PPU_SCY  0x42
#define GBE_PPU_SCX  0x43
#define GBE_PPU_LYC  0x45
#define GBE_PPU_BGP  0x47
#define GBE_PPU_BP0  0x48
#define GBE_PPU_BP1  0x49
#define GBE_PPU_WY   0x4A
#define GBE_PPU_WX   0x4B

#define GBE_PPU_WXOFF 7

// Clocks spent in each mode of a line
#define GBE_MODE2_CLOCKS (20 * 2)
#define GBE_MODE3_CLOCKS (43 * 2)
#define GBE_MODE0_CLOCKS (51 * 2)

// Game Boy Color only
#define GBE_KEY1  0x4D // double speed
#define GBE_VBK   0x4F // VRAM bank
#define GBE_HDMA1 0x51 // VRAM DMA: source, destination, length
#define GBE_HDMA2 0x52
#define GBE_HDMA3 0x53
#define GBE_HDMA4 0x54
#define GBE_HDMA5 0x55
#define GBE_IR    0x56 // infrared port
#define GBE_BCPS  0x68 // background palettes: index and data
#define GBE_BCPD  0x69
#define GBE_OCPS  0x6A // sprite palettes: index and data
#define GBE_OCPD  0x6B
#define GBE_SVBK  0x70 // WRAM bank

#ifdef GBE_GBCOLOR
#define gbe_is_color(gb) ((gb)->color.on)
#else
#define gbe_is_color(gb) false
#endif

// Bytes visible at 0x8000 + offset and 0xC000 + offset
GBE_INLINE uint8_t* gbe_vram_at(GBE_System* gb, uint16_t offset) {
#ifdef GBE_GBCOLOR
    return &gb->color.vram[offset];
#else
    return &gb->mem.vram[offset];
#endif
}

GBE_INLINE uint8_t* gbe_wram_at(GBE_System* gb, uint16_t offset) {
#ifdef GBE_GBCOLOR
    if (offset >= 0x1000) return &gb->color.wram[offset - 0x1000];
#endif
    return &gb->mem.wram[offset];
}

typedef enum {
    GBE_REG_AF,
    GBE_REG_BC,
    GBE_REG_DE,
    GBE_REG_HL,
    GBE_REG_SP,
    GBE_REG_PC
} GBE_Register;

typedef enum {
    GBE_REG_F,
    GBE_REG_A,
    GBE_REG_C,
    GBE_REG_B,
    GBE_REG_E,
    GBE_REG_D,
    GBE_REG_L,
    GBE_REG_H
} GBE_Register8Bit;

// --------------------------------------------------------------------------
// Events
// --------------------------------------------------------------------------

// Minutes away, and then the event finds nothing to do
#define gbe_never(gb) ((gb)->clock + 0x40000000)

GBE_ALWAYS_INLINE bool gbe_reached(const GBE_System* gb, uint32_t clock) {
    return (int32_t)(gb->clock - clock) >= 0;
}

GBE_INLINE void gbe_schedule(GBE_System* gb, GBE_Event event, uint32_t clock) {
    gb->events[event] = clock;
    gb->next_event = gb->events[0];
    for (int i = 1; i < GBE_EVENT_COUNT; i++) {
        if ((int32_t)(gb->events[i] - gb->next_event) < 0) gb->next_event = gb->events[i];
    }
}

// --------------------------------------------------------------------------
// Timer
// --------------------------------------------------------------------------

// System counter at 4 MHz (8 at double speed): DIV is its second byte
GBE_INLINE uint32_t gbe_div(const GBE_System* gb) {
    return (gb->clock - gb->div_start) * (4 / gb->cpu.cycle_clocks);
}

// TIMA advances every time the low bits of gbe_div chosen by TAC go back to 0.
// Counts the steps since the last call and schedules the overflow
GBE_INLINE void gbe_timer_sync(GBE_System* gb) {
    static const uint16_t periods[] = {1<<10, 1<<4, 1<<6, 1<<8};
    uint8_t* io = gb->mem.io;
    uint32_t period = periods[io[GBE_TIMER_TAC] & 3];
    uint32_t div = gbe_div(gb), last = gb->tima_div;
    gb->tima_div = div;
    if (!(io[GBE_TIMER_TAC] & (1<<2))) {
        gbe_schedule(gb, GBE_EVENT_TIMER, gbe_never(gb));
        return;
    }

    uint32_t tima = io[GBE_TIMER_TIMA] + (div - last + last % period) / period;
    while (tima > 0xFF) {
        tima += io[GBE_TIMER_TMA] - 0x100;
        io[GBE_PPU_IF] |= (1<<2);
    }
    io[GBE_TIMER_TIMA] = tima;
    gbe_schedule(gb, GBE_EVENT_TIMER, gb->clock + ((0x100 - tima) * period - div % period) / (4 / gb->cpu.cycle_clocks));
}

GBE_INLINE void gbe_timer_write(GBE_System* gb, uint8_t reg, uint8_t value) {
    gbe_timer_sync(gb);
    if (reg == GBE_TIMER_DIV) { // any write resets the counter
        gb->div_start = gb->clock;
        gb->tima_div = 0;
    } else {
        gb->mem.io[reg] = value;
    }
    gbe_timer_sync(gb);
}

// --------------------------------------------------------------------------
// Bus
// --------------------------------------------------------------------------

// To be called when a bank changes
GBE_INLINE void gbe_map_pages(GBE_System* gb) {
    const GBE_Cartridge* cart = &gb->cartridge;
    for (int i = 0; i < 4; i++) {
        gb->pages[0x0 + i] = cart->rom_lo + i * 0x1000;
        gb->pages[0x4 + i] = cart->rom_hi + i * 0x1000;
    }
    for (int i = 0; i < 2; i++) {
        gb->pages[0x8 + i] = gbe_vram_at(gb, i * 0x1000);
        gb->pages[0xA + i] = cart->ram_window ? cart->ram_window + i * 0x1000 : NULL;
        gb->pages[0xC + i] = gbe_wram_at(gb, i * 0x1000);
    }
    gb->pages[0xE] = gb->pages[0xC]; // Echo RAM
    gb->pages[0xF] = NULL;
}

// GBE_JOYP is active low: a 0 selects a button group, a 0 means pressed
GBE_INLINE uint8_t gbe_joyp_read(const GBE_System* gb) {
    uint8_t select = gb->mem.io[GBE_JOYP];
    uint8_t pressed = 0;
    if (!(select & (1<<4))) pressed |= gb->buttons & 0x0F;
    if (!(select & (1<<5))) pressed |= gb->buttons >> 4;
    return 0xC0 | select | (~pressed & 0x0F);
}

GBE_DEF void gbe_set_buttons(GBE_System* gb, uint8_t buttons) {
    uint8_t before = gbe_joyp_read(gb);
    gb->buttons = buttons;
    if (before & ~gbe_joyp_read(gb)) gb->mem.io[GBE_PPU_IF] |= (1<<4); // a line fell: joypad interrupt
}

// To be called before changing anything gbe_draw_line reads
GBE_INLINE void gbe_ppu_sync(GBE_System* gb) {
    while (atomic_load_explicit(&gb->ppu.drawing, memory_order_acquire)) {}
}

#ifdef GBE_GBCOLOR
GBE_INLINE uint8_t gbe_color_read_palette(GBE_System* gb, uint8_t reg) {
    uint8_t index = gb->mem.io[reg - 1] & 0x3F;
    return gb->color.palettes[reg == GBE_OCPD][index / 2] >> (index % 2 * 8);
}
#endif

// 0xFE00-0xFFFF: OAM, I/O registers, HRAM and IE
GBE_INLINE uint8_t gbe_high_read_byte(GBE_System* gb, gbeptr_t addr) {
    if (addr == 0xFFFF) return gb->mem.ie;
    if (addr >= 0xFF80) return gb->mem.hram[addr - 0xFF80];
    if (addr < 0xFEA0)  return gb->mem.oam[addr - 0xFE00];
    if (addr < 0xFF00)  return 0x00; // Unusable memory area

    uint8_t reg = addr - 0xFF00;
    if (reg == GBE_JOYP)      return gbe_joyp_read(gb);
    if (reg == GBE_TIMER_DIV) return gbe_div(gb) >> 8;
    if (reg == GBE_TIMER_TIMA) gbe_timer_sync(gb);
    if (reg >= 0x10 && reg < 0x40) return gbe_apu_read(&gb->apu, reg - 0x10, gb->clock);
#ifdef GBE_GBCOLOR
    if (gb->color.on && (reg == GBE_BCPD || reg == GBE_OCPD)) return gbe_color_read_palette(gb, reg);
#endif
    return gb->mem.io[reg];
}

GBE_NOINLINE uint8_t gbe_unmapped_read_byte(GBE_System* gb, gbeptr_t addr) {
    if (addr < 0xC000) return gbe_cartridge_ram_read(&gb->cartridge, addr - 0xA000);
    if (addr < 0xFE00) return *gbe_wram_at(gb, addr - 0xE000); // Echo RAM
    return gbe_high_read_byte(gb, addr);
}

GBE_ALWAYS_INLINE uint8_t gbe_mem_read_byte(GBE_System* gb, gbeptr_t addr) {
    const uint8_t* page = gb->pages[addr >> 12];
    return page ? page[addr & 0xFFF] : gbe_unmapped_read_byte(gb, addr);
}

#ifdef GBE_GBCOLOR
// Copies 16 bytes to VRAM
GBE_INLINE void gbe_color_dma_block(GBE_System* gb) {
    GBE_Color* color = &gb->color;
    gbe_ppu_sync(gb);
    for (int i = 0; i < 16; i++) {
        *gbe_vram_at(gb, color->dma_dst) = gbe_mem_read_byte(gb, color->dma_src++);
        color->dma_dst = (color->dma_dst + 1) & 0x1FFF;
    }
    color->dma_stall += 16 / gb->cpu.cycle_clocks;
    gb->cpu.attention = true;
    gb->mem.io[GBE_HDMA5] = --color->dma_blocks - 1; // 0xFF when done
}

// To be called after changing a color
GBE_INLINE void gbe_color_update_pixel(GBE_System* gb, int layer, int i) {
    // The Color LCD mixes the channels, so its colors are softer than the pure
    // values. Same weights as the higan emulator; each row adds up to 32
    uint16_t color = gb->color.palettes[layer][i];
    int r = color & 31, g = (color >> 5) & 31, b = (color >> 10) & 31;
    gb->color.pixels[layer][i] = GBE_PIXEL(
        (r * 26 + g *  4 + b *  2) * 255 / (31 * 32),
        (         g * 24 + b *  8) * 255 / (31 * 32),
        (r *  6 + g *  4 + b * 22) * 255 / (31 * 32));
}

// Writes a palette byte at the index in the register before reg, which can auto-increment
GBE_INLINE void gbe_color_write_palette(GBE_System* gb, uint8_t reg, uint8_t value) {
    uint8_t* index = &gb->mem.io[reg - 1];
    int layer = reg == GBE_OCPD, i = (*index & 0x3F) / 2;
    uint16_t* entry = &gb->color.palettes[layer][i];
    gbe_ppu_sync(gb);
    if (*index & 1) *entry = (*entry & 0x00FF) | value << 8;
    else            *entry = (*entry & 0xFF00) | value;
    gbe_color_update_pixel(gb, layer, i);
    if (*index & 0x80) *index = 0xC0 | ((*index + 1) & 0x3F);
}

// Returns the value to store in the register
GBE_INLINE uint8_t gbe_color_write_byte(GBE_System* gb, uint8_t reg, uint8_t value) {
    GBE_Color* color = &gb->color;
    switch (reg) {
    case GBE_KEY1: return (gb->mem.io[GBE_KEY1] & 0xFE) | (value & 1);
    case GBE_VBK:
        color->vram = &gb->mem.vram[(value & 1) * 0x2000];
        gbe_map_pages(gb);
        return 0xFE | value;
    case GBE_SVBK:
        color->wram = &gb->mem.wram[(value & 7 ? value & 7 : 1) * 0x1000];
        gbe_map_pages(gb);
        return 0xF8 | value;
    case GBE_HDMA1: color->dma_src = (color->dma_src & 0x00FF) | value << 8; return 0xFF;
    case GBE_HDMA2: color->dma_src = (color->dma_src & 0xFF00) | (value & 0xF0); return 0xFF;
    case GBE_HDMA3: color->dma_dst = (color->dma_dst & 0x00FF) | (value & 0x1F) << 8; return 0xFF;
    case GBE_HDMA4: color->dma_dst = (color->dma_dst & 0xFF00) | (value & 0xF0); return 0xFF;
    case GBE_HDMA5:
        if (color->dma_blocks > 0 && !(value & 0x80)) { // stop the HBLANK copy
            color->dma_blocks = 0;
            return gb->mem.io[GBE_HDMA5] | 0x80;
        }
        color->dma_blocks = (value & 0x7F) + 1;
        if (value & 0x80) return value & 0x7F; // one block per HBLANK
        while (color->dma_blocks > 0) gbe_color_dma_block(gb);
        return 0xFF;
    case GBE_BCPS: case GBE_OCPS: return value | 0x40;
    case GBE_BCPD: case GBE_OCPD: gbe_color_write_palette(gb, reg, value); return value;
    default: return value;
    }
}

// Combination of palettes the Color boot ROM gives to a Game Boy game: those published
// by Nintendo are recognized from the title, all the others get 0.
// Tables from the boot ROM, as documented by the SameBoy project
GBE_INLINE uint8_t gbe_color_title_combination(const uint8_t* rom) {
    // Sum of the title bytes, fourth letter if the sum is ambiguous, combination
    static const struct { uint8_t sum; char letter; uint8_t combination; } titles[] = {
        {0x88,  0 ,  4}, {0x16,  0 ,  5}, {0x36,  0 , 35}, {0xD1,  0 , 34}, {0xDB,  0 ,  3}, {0xF2,  0 , 31},
        {0x3C,  0 , 15}, {0x8C,  0 , 10}, {0x92,  0 ,  5}, {0x3D,  0 , 19}, {0x5C,  0 , 36}, {0x58,  0 ,  7},
        {0xC9,  0 , 37}, {0x3E,  0 , 30}, {0x70,  0 , 44}, {0x1D,  0 , 21}, {0x59,  0 , 32}, {0x69,  0 , 31},
        {0x19,  0 , 20}, {0x35,  0 ,  5}, {0xA8,  0 , 33}, {0x14,  0 , 13}, {0xAA,  0 , 14}, {0x75,  0 ,  5},
        {0x95,  0 , 29}, {0x99,  0 ,  5}, {0x34,  0 , 18}, {0x6F,  0 ,  9}, {0x15,  0 ,  3}, {0xFF,  0 ,  2},
        {0x97,  0 , 26}, {0x4B,  0 , 25}, {0x90,  0 , 25}, {0x17,  0 , 41}, {0x10,  0 , 42}, {0x39,  0 , 26},
        {0xF7,  0 , 45}, {0xF6,  0 , 42}, {0xA2,  0 , 45}, {0x49,  0 , 36}, {0x4E,  0 , 38}, {0x43,  0 , 26},
        {0x68,  0 , 42}, {0xE0,  0 , 30}, {0x8B,  0 , 41}, {0xF0,  0 , 34}, {0xCE,  0 , 34}, {0x0C,  0 ,  5},
        {0x29,  0 , 42}, {0xE8,  0 ,  6}, {0xB7,  0 ,  5}, {0x86,  0 , 33}, {0x9A,  0 , 25}, {0x52,  0 , 42},
        {0x01,  0 , 42}, {0x9D,  0 , 40}, {0x71,  0 ,  2}, {0x9C,  0 , 16}, {0xBD,  0 , 25}, {0x5D,  0 , 42},
        {0x6D,  0 , 42}, {0x67,  0 ,  5}, {0x3F,  0 ,  0}, {0x6B,  0 , 39}, {0xB3, 'B', 36}, {0x46, 'E', 22},
        {0x28, 'F', 25}, {0xA5, 'A',  6}, {0xC6, 'A', 32}, {0xD3, 'R', 12}, {0x27, 'B', 36}, {0x61, 'E', 11},
        {0x18, 'K', 39}, {0x66, 'E', 18}, {0x6A, 'K', 39}, {0xBF, ' ', 24}, {0x0D, 'R', 31}, {0xF4, '-', 50},
        {0xB3, 'U', 17}, {0x46, 'R', 46}, {0x28, 'A',  6}, {0xA5, 'R', 27}, {0xC6, ' ',  0}, {0xD3, 'I', 47},
        {0x27, 'N', 41}, {0x61, 'A', 41}, {0x18, 'I',  0}, {0x66, 'L',  0}, {0x6A, 'I', 19}, {0xBF, 'C', 34},
        {0x0D, 'E', 23}, {0xF4, ' ', 18}, {0xB3, 'R', 29},
    };

    bool nintendo = rom[0x014B] == 0x33 ? rom[0x0144] == '0' && rom[0x0145] == '1' : rom[0x014B] == 0x01;
    if (!nintendo) return 0;
    uint8_t sum = 0;
    for (int i = 0x0134; i <= 0x0143; i++) sum += rom[i];
    for (size_t i = 0; i < sizeof(titles) / sizeof(titles[0]); i++) {
        if (titles[i].sum == sum && (!titles[i].letter || titles[i].letter == rom[0x0137])) return titles[i].combination;
    }
    return 0;
}

GBE_INLINE void gbe_color_set_combination(GBE_System* gb, uint8_t index) {
    static const uint16_t colors[] = {
        0x7FFF, 0x32BF, 0x00D0, 0x0000, 0x639F, 0x4279, 0x15B0, 0x04CB, 0x7FFF, 0x6E31, 0x454A, 0x0000,
        0x7FFF, 0x1BEF, 0x0200, 0x0000, 0x7FFF, 0x421F, 0x1CF2, 0x0000, 0x7FFF, 0x5294, 0x294A, 0x0000,
        0x7FFF, 0x03FF, 0x012F, 0x0000, 0x7FFF, 0x03EF, 0x01D6, 0x0000, 0x7FFF, 0x42B5, 0x3DC8, 0x0000,
        0x7E74, 0x03FF, 0x0180, 0x0000, 0x67FF, 0x77AC, 0x1A13, 0x2D6B, 0x7ED6, 0x4BFF, 0x2175, 0x0000,
        0x53FF, 0x4A5F, 0x7E52, 0x0000, 0x4FFF, 0x7ED2, 0x3A4C, 0x1CE0, 0x03ED, 0x7FFF, 0x255F, 0x0000,
        0x036A, 0x021F, 0x03FF, 0x7FFF, 0x7FFF, 0x01DF, 0x0112, 0x0000, 0x231F, 0x035F, 0x00F2, 0x0009,
        0x7FFF, 0x03EA, 0x011F, 0x0000, 0x299F, 0x001A, 0x000C, 0x0000, 0x7FFF, 0x027F, 0x001F, 0x0000,
        0x7FFF, 0x03E0, 0x0206, 0x0120, 0x7FFF, 0x7EEB, 0x001F, 0x7C00, 0x7FFF, 0x3FFF, 0x7E00, 0x001F,
        0x7FFF, 0x03FF, 0x001F, 0x0000, 0x03FF, 0x001F, 0x000C, 0x0000, 0x7FFF, 0x033F, 0x0193, 0x0000,
        0x0000, 0x4200, 0x037F, 0x7FFF, 0x7FFF, 0x7E8C, 0x7C00, 0x0000, 0x7FFF, 0x1BEF, 0x6180, 0x0000,
    };
    // Offsets in colors of the palettes for OBP0, OBP1 and BGP
    static const uint8_t combinations[][3] = {
        { 16,  16, 116}, { 72,  72,  72}, { 80,  80,  80}, { 96,  96,  96}, { 36,  36,  36}, {  0,   0,   0},
        {108, 108, 108}, { 20,  20,  20}, { 48,  48,  48}, {104, 104, 104}, { 64,  32,  32}, { 16, 112, 112},
        { 16,   8,   8}, { 12,  16,  16}, { 16, 116, 116}, {112,  16, 112}, {  8,  68,   8}, { 64,  64,  32},
        { 16,  16,  28}, { 16,  16,  72}, { 16,  16,  80}, { 76,  76,  36}, { 15,  15,  44}, { 68,  68,   8},
        { 16,  16,   8}, { 16,  16,  12}, {112, 112,   0}, { 12,  12,   0}, {  0,   0,   4}, { 72,  88,  72},
        { 80,  88,  80}, { 96,  88,  96}, { 64,  88,  32}, { 68,  16,  52}, {111,   0,  56}, {111,  16,  60},
        { 76,  91,  36}, { 64, 112,  40}, { 16,  92, 112}, { 68,  88,   8}, { 16,   0,   8}, { 16, 112,  12},
        {112,  12,   0}, { 12, 112,  16}, { 84, 112,  16}, { 12, 112,   0}, {100,  12, 112}, {  0, 112,  32},
        { 16,  12, 112}, {112,  12,  24}, { 16, 112, 116},
    };

    const uint8_t* combination = combinations[index];
    memcpy(&gb->color.palettes[1][0], &colors[combination[0]], 4 * sizeof(colors[0]));
    memcpy(&gb->color.palettes[1][4], &colors[combination[1]], 4 * sizeof(colors[0]));
    memcpy(&gb->color.palettes[0][0], &colors[combination[2]], 4 * sizeof(colors[0]));
    for (int i = 0; i < 8; i++) gbe_color_update_pixel(gb, 1, i);
    for (int i = 0; i < 4; i++) gbe_color_update_pixel(gb, 0, i);
}

GBE_INLINE void gbe_color_init(GBE_System* gb) {
    memset(&gb->color, 0, sizeof(gb->color));
    gb->color.on = gb->cartridge.rom[0x0143] & 0x80;
    gb->color.vram = gb->mem.vram;
    gb->color.wram = &gb->mem.wram[0x1000];
    if (!gb->color.on) {
        gbe_color_set_combination(gb, gbe_color_title_combination(gb->cartridge.rom));
        return;
    }

    // State left by the boot ROM: games recognize the model from A
    gb->cpu.reg[GBE_REG_AF] = 0x1180;
    gb->cpu.reg[GBE_REG_BC] = 0x0000;
    gb->cpu.reg[GBE_REG_DE] = 0xFF56;
    gb->cpu.reg[GBE_REG_HL] = 0x000D;
    for (int i = 0; i < 32; i++) {
        gb->color.palettes[0][i] = 0x7FFF;
        gbe_color_update_pixel(gb, 0, i);
        gbe_color_update_pixel(gb, 1, i);
    }
    gb->mem.io[GBE_KEY1] = 0x7E;
    gb->mem.io[GBE_VBK] = 0xFE;
    gb->mem.io[GBE_SVBK] = 0xF8;
    gb->mem.io[GBE_HDMA5] = 0xFF;
    gb->mem.io[GBE_IR] = 0x3E; // no light
}
#endif

// Turns the screen on or off. To be called before writing LCDC
GBE_INLINE void gbe_ppu_switch(GBE_System* gb, bool on) {
    uint8_t* io = gb->mem.io;
    if (on == (bool)(io[GBE_PPU_LCDC] & 0x80)) return;
    io[GBE_PPU_LY] = 0;
    io[GBE_PPU_STAT] &= ~3;
    gb->ppu.window_line = 0;
    gb->ppu.stat_line = false;
    gb->ppu.next_mode = 3;
    uint32_t cycle_start = gb->clock & ~1u; // the PPU is not in step with half cycles
    gbe_schedule(gb, GBE_EVENT_PPU, on ? cycle_start + GBE_MODE2_CLOCKS : gbe_never(gb));
}

GBE_INLINE void gbe_io_write_byte(GBE_System* gb, uint8_t reg, uint8_t value) {
    if (reg >= 0x10 && reg < 0x40) {
        gbe_apu_write(&gb->apu, reg - 0x10, value, gb->clock);
        return;
    }
    if (reg >= GBE_PPU_LCDC && reg <= GBE_PPU_WX) gbe_ppu_sync(gb);
#ifdef GBE_GBCOLOR
    if (gb->color.on) value = gbe_color_write_byte(gb, reg, value);
#endif
    switch (reg) {
    case GBE_JOYP: value &= 0x30; break; // only the select bits are writable
    case 0x02: // serial: print what is sent
        if (value == 0x81) {
            putchar(gb->mem.io[0x01]);
            fflush(stdout);
            value = 0x01;
        }
        break;
    case GBE_TIMER_DIV: case GBE_TIMER_TIMA: case GBE_TIMER_TMA: case GBE_TIMER_TAC:
        gbe_timer_write(gb, reg, value);
        return;
    case GBE_PPU_IF: gb->cpu.attention = true; break;
    case GBE_PPU_LCDC: gbe_ppu_switch(gb, value & 0x80); break;
    case GBE_PPU_LY: return; // read-only
    case GBE_PPU_STAT: // mode and LYC flag are read-only
        value = (value & 0x78) | (gb->mem.io[GBE_PPU_STAT] & 0x87);
        break;
    case 0x46: // OAM DMA
        for (int i = 0; i < 0xA0; i++) gb->mem.oam[i] = gbe_mem_read_byte(gb, (value << 8) + i);
        break;
    }
    gb->mem.io[reg] = value;
}

GBE_NOINLINE void gbe_mem_write_byte(GBE_System* gb, gbeptr_t addr, uint8_t value) {
    switch (addr >> 13) {
    case 0: case 1: case 2: case 3:
        gbe_cartridge_write(&gb->cartridge, addr, value);
        gbe_map_pages(gb);
        break;
    case 4: gbe_ppu_sync(gb); *gbe_vram_at(gb, addr - 0x8000) = value; break;
    case 5: gbe_cartridge_ram_write(&gb->cartridge, addr - 0xA000, value); break;
    case 6: *gbe_wram_at(gb, addr - 0xC000) = value; break;
    default:
        if (addr < 0xFE00)       *gbe_wram_at(gb, addr - 0xE000) = value; // Echo RAM
        else if (addr < 0xFEA0)  { gbe_ppu_sync(gb); gb->mem.oam[addr - 0xFE00] = value; }
        else if (addr < 0xFF00)  break; // Unusable memory area
        else if (addr < 0xFF80)  gbe_io_write_byte(gb, addr - 0xFF00, value);
        else if (addr < 0xFFFF)  gb->mem.hram[addr - 0xFF80] = value;
        else                     { gb->mem.ie = value; gb->cpu.attention = true; }
    }
}

GBE_DEF void gbe_next_palette(GBE_System* gb) {
#ifdef GBE_GBCOLOR
    // Right, left, up, down: alone, with A and with B
    static const uint8_t combinations[] = {1, 48, 5, 8, 0, 40, 43, 3, 6, 7, 28, 49};
    if (gb->color.on) return;
    uint8_t next = (gb->color.key_palette + 1) % (sizeof(combinations) + 1);
    gb->color.key_palette = next;
    gbe_ppu_sync(gb);
    gbe_color_set_combination(gb, next ? combinations[next - 1] : gbe_color_title_combination(gb->cartridge.rom));
#else
    (void)gb;
#endif
}

GBE_DEF void gbe_init(GBE_System* gb) {
    memset(&gb->mem, 0, sizeof(GBE_Mem));
    memset(&gb->cpu, 0, sizeof(GBE_CPU));
    gb->ppu = (GBE_PPU) { // what belongs to the platform is kept
        .next_mode = 3,
        .screen = gb->ppu.screen,
        .start_line = gb->ppu.start_line,
    };
    gbe_apu_init(&gb->apu);
    gb->cpu.reg[GBE_REG_AF] = 0x01B0; // Initial value for AF register
    gb->cpu.reg[GBE_REG_BC] = 0x0013; // Initial value for BC register
    gb->cpu.reg[GBE_REG_DE] = 0x00D8; // Initial value for DE register
    gb->cpu.reg[GBE_REG_HL] = 0x014D; // Initial value for HL register
    gb->cpu.reg[GBE_REG_SP] = 0xFFFE; // Initial value for SP register
    gb->cpu.reg[GBE_REG_PC] = 0x0100; // Initial value for PC register
    // I/O state left by the DMG boot ROM
    gb->clock = 0;
    gb->cpu.cycle_clocks = 2;
    gb->div_start = -(0xABCC / 2);
    gb->tima_div = 0xABCC;
    gb->mem.io[GBE_PPU_IF]   = 0xE1;
    gb->mem.io[GBE_PPU_LCDC] = 0x91;
    gb->mem.io[GBE_PPU_STAT] = 0x85;
    gb->mem.io[GBE_PPU_BGP]  = 0xFC;
#ifdef GBE_GBCOLOR
    gbe_color_init(gb);
#endif
    gbe_map_pages(gb);
    gbe_schedule(gb, GBE_EVENT_PPU, gb->clock + GBE_MODE2_CLOCKS);
    gbe_schedule(gb, GBE_EVENT_TIMER, gbe_never(gb));
}

// --------------------------------------------------------------------------
// CPU and PPU
// --------------------------------------------------------------------------

#define GBE_FLAG_Z 0x80
#define GBE_FLAG_N 0x40
#define GBE_FLAG_H 0x20
#define GBE_FLAG_C 0x10

GBE_ALWAYS_INLINE uint16_t gbe_get_reg16(const GBE_System* gb, GBE_Register reg) {
    return gb->cpu.reg[reg];
}
GBE_ALWAYS_INLINE void gbe_set_reg16(GBE_System* gb, GBE_Register reg, uint16_t value) {
    gb->cpu.reg[reg] = value;
    if (reg == GBE_REG_AF) {
        gb->cpu.reg[GBE_REG_AF] &= 0xFFF0; // Ensure lower nibble of F is always 0
    }
}
GBE_ALWAYS_INLINE uint8_t gbe_get_reg8(const GBE_System* gb, GBE_Register8Bit reg) {
    return gb->cpu.reg8[reg];
}
GBE_ALWAYS_INLINE void gbe_set_reg8(GBE_System* gb, GBE_Register8Bit reg, uint8_t value) {
    gb->cpu.reg8[reg] = value;
}

#define gbe_ppu_get_map(lcdc, b) (((lcdc) & (1<<(b))) ? 0x1c00 : 0x1800 )
// Colore a schermo: layer 0 e' lo sfondo, 1 gli sprite
GBE_INLINE gbe_pixel_t gbe_ppu_pixel(const GBE_System* gb, int layer, int palette, uint8_t shade) {
#ifdef GBE_GBCOLOR
    return gb->color.pixels[layer][palette * 4 + shade];
#else
    static const gbe_pixel_t grays[] = {
        GBE_PIXEL(0xFF, 0xFF, 0xFF), GBE_PIXEL(0xCE, 0xCE, 0xCE), GBE_PIXEL(0x82, 0x82, 0x82), GBE_PIXEL(0, 0, 0)
    };
    (void)gb; (void)layer; (void)palette;
    return grays[shade];
#endif
}

// Un byte per ognuno dei 4 bit, dal piu' alto
static const uint32_t gbe_spread[16] = {
    0x00000000, 0x01000000, 0x00010000, 0x01010000, 0x00000100, 0x01000100, 0x00010100, 0x01010100,
    0x00000001, 0x01000001, 0x00010001, 0x01010001, 0x00000101, 0x01000101, 0x00010101, 0x01010101,
};

// Colori di sfondo o finestra per i pixel [x, end), a partire da (px, py) nella mappa.
// Disegna tile interi: puo' sporcare fino a 7 pixel prima di x e dopo end
GBE_INLINE void gbe_ppu_draw_tiles(GBE_System* gb, int x, int end, gbeptr_t map, uint8_t px, uint8_t py) {
    const uint8_t* vram = gb->mem.vram;
    bool unsigned_index = gb->mem.io[GBE_PPU_LCDC] & (1<<4);
    for (x -= px % 8; x < end; x += 8, px += 8) {
        gbeptr_t cell = map + (py / 8) * 32 + px / 8;
        uint8_t tile = vram[cell];
        uint8_t attr = gbe_is_color(gb) ? vram[0x2000 + cell] : 0;
        uint8_t row = attr & (1<<6) ? 7 - py % 8 : py % 8;
        // LCDC.4: tile data at 0x8000 (unsigned index) or 0x9000 (signed index)
        gbeptr_t addr = (unsigned_index ? tile * 16 : 0x1000 + (int8_t)tile * 16) + row * 2;
        if (attr & (1<<3)) addr += 0x2000;
        uint8_t lo = vram[addr], hi = vram[addr + 1];
        uint32_t high_bits = ((attr & 0x80) | (attr & 7) << 2) * 0x01010101u;
        uint32_t left  = high_bits | gbe_spread[hi >> 4] << 1 | gbe_spread[lo >> 4];
        uint32_t right = high_bits | gbe_spread[hi & 15] << 1 | gbe_spread[lo & 15];
        uint32_t row_colors[2] = {left, right};
        if (attr & (1<<5)) { // specchiato
            row_colors[0] = __builtin_bswap32(right);
            row_colors[1] = __builtin_bswap32(left);
        }
        memcpy(&gb->ppu.bg_color[8 + x], row_colors, 8);
    }
}

GBE_INLINE void gbe_ppu_draw_background(GBE_System* gb, gbe_pixel_t* line) {
    const uint8_t* io = gb->mem.io;
    uint8_t y = io[GBE_PPU_LY], lcdc = io[GBE_PPU_LCDC], bgp = io[GBE_PPU_BGP];
    if (!(lcdc & 1) && !gbe_is_color(gb)) {
        memset(gb->ppu.bg_color, 0, sizeof(gb->ppu.bg_color));
        for (int x = 0; x < GBE_SCREEN_W; x++) line[x] = gbe_ppu_pixel(gb, 0, 0, 0);
        return;
    }

    int wx = io[GBE_PPU_WX] - GBE_PPU_WXOFF;
    bool window = (lcdc & (1<<5)) && y >= io[GBE_PPU_WY] && wx < GBE_SCREEN_W;
    int split = !window ? GBE_SCREEN_W : wx > 0 ? wx : 0;
    gbe_ppu_draw_tiles(gb, 0, split, gbe_ppu_get_map(lcdc, 3), io[GBE_PPU_SCX], y + io[GBE_PPU_SCY]);
    if (window) {
        gbe_ppu_draw_tiles(gb, split, GBE_SCREEN_W, gbe_ppu_get_map(lcdc, 6), split - wx, gb->ppu.window_line++);
    }

    gbe_pixel_t shades[4];
    for (int i = 0; i < 4; i++) shades[i] = gbe_ppu_pixel(gb, 0, 0, (bgp >> (i * 2)) & 3);
    const gbe_pixel_t* colors = shades;
#ifdef GBE_GBCOLOR
    if (gb->color.on) colors = gb->color.pixels[0];
#endif
    for (int x = 0; x < GBE_SCREEN_W; x++) line[x] = colors[gb->ppu.bg_color[8 + x] & 0x1F];
}

GBE_INLINE void gbe_ppu_draw_sprites(GBE_System* gb, gbe_pixel_t* pixels) {
    uint8_t y = gb->mem.io[GBE_PPU_LY];
    uint8_t lcdc = gb->mem.io[GBE_PPU_LCDC];
    if(!((lcdc>>1)&1)) return;
    int height = (lcdc&(1<<2)) ? 16 : 8;
    int count = 0;
    // Rank of the sprite drawn on each pixel, the lowest wins: OAM x, or the index on Color
    uint8_t owner[GBE_SCREEN_W];
    memset(owner, 0xFF, sizeof(owner));
    for(int i=0; i<40; i++) {
        int sy = gb->mem.oam[i * 4] - 16;
        int sx = gb->mem.oam[i * 4 + 1] - 8;
        uint8_t tile = gb->mem.oam[i * 4 + 2];
        uint8_t attr = gb->mem.oam[i * 4 + 3];
        uint8_t pal = (attr & (1<<4)) ? gb->mem.io[GBE_PPU_BP1] : gb->mem.io[GBE_PPU_BP0];
        int line = y - sy;
        if(line < 0 || line >= height) continue;
        if (count >= 10) break;
        else count++;
        if(attr & (1<<6)) line = height - 1 - line;
        if(height==16) tile &= 0xFE;
        gbeptr_t addr = tile * 16 + line * 2;
        if (gbe_is_color(gb) && (attr & (1<<3))) addr += 0x2000;
        uint8_t rank = gbe_is_color(gb) ? i : sx + 8;
        uint8_t lo = gb->mem.vram[addr], hi = gb->mem.vram[addr + 1];
        for(int c=0; c<8; c++) {
            int posx = sx + c;
            if (posx<0 || posx>159) continue;

            uint8_t bit = (attr & (1<<5)) ? c : 7 - c;
            uint8_t bhi = (hi>>bit)&1, blo = (lo>>bit)&1;
            uint8_t color = bhi * 2 + blo;
            if(!color || rank >= owner[posx]) continue;
            owner[posx] = rank;
            uint8_t bg = gb->ppu.bg_color[8 + posx];
            bool behind = attr & (1<<7);
            if (gbe_is_color(gb)) behind = (lcdc & 1) && (behind || (bg & 0x80));
            if ((bg & 3) && behind) continue;
            pixels[posx] = gbe_is_color(gb)
                ? gbe_ppu_pixel(gb, 1, attr & 7, color)
                : gbe_ppu_pixel(gb, 1, (attr >> 4) & 1, (pal >> (color * 2)) & 3);
        }
    }
}

GBE_DEF void gbe_draw_line(GBE_System* gb, gbe_pixel_t* line) {
    gbe_ppu_draw_background(gb, line);
    gbe_ppu_draw_sprites(gb, line);
}

// Aggiorna modalita' e confronto LYC in STAT. L'interrupt scatta solo quando
// la prima delle sorgenti abilitate diventa attiva.
GBE_INLINE void gbe_ppu_set_mode(GBE_System* gb, uint8_t mode) {
    uint8_t* io = gb->mem.io;
    bool lyc = io[GBE_PPU_LY] == io[GBE_PPU_LYC];
    uint8_t stat = (io[GBE_PPU_STAT] & ~7) | (lyc << 2) | mode;
    io[GBE_PPU_STAT] = stat;

    bool line = (lyc && (stat & (1<<6))) || (mode != 3 && (stat & (1<<(3 + mode))));
    if (line && !gb->ppu.stat_line) io[GBE_PPU_IF] |= (1<<1);
    gb->ppu.stat_line = line;
}

// Entra nella modalita' successiva
GBE_INLINE void gbe_ppu_advance(GBE_System* gb) {
    uint8_t* io = gb->mem.io;
    uint8_t mode = gb->ppu.next_mode;
    uint32_t now = gb->events[GBE_EVENT_PPU]; // the CPU may be half a cycle late
    switch (mode) {
    case 3:
        gb->ppu.next_mode = 0;
        gbe_schedule(gb, GBE_EVENT_PPU, now + GBE_MODE3_CLOCKS);
        break;
    case 0: // HBLANK
        gb->ppu.next_mode = 2;
        gbe_schedule(gb, GBE_EVENT_PPU, now + GBE_MODE0_CLOCKS);
        if (io[GBE_PPU_LY] < GBE_SCREEN_H) {
            if (gb->ppu.start_line) gb->ppu.start_line(gb);
            else                    gbe_draw_line(gb, &gb->ppu.screen[io[GBE_PPU_LY] * GBE_SCREEN_W]);
#ifdef GBE_GBCOLOR
            if (gb->color.dma_blocks > 0 && !gb->cpu.halted) gbe_color_dma_block(gb);
#endif
        }
        break;
    case 2: // nuova riga
        gb->ppu.next_mode = 3;
        gbe_schedule(gb, GBE_EVENT_PPU, now + GBE_MODE2_CLOCKS);
        gbe_ppu_sync(gb);
        if (++io[GBE_PPU_LY] == 154) {
            io[GBE_PPU_LY] = 0;
            gb->ppu.window_line = 0;
        }
        if (io[GBE_PPU_LY] == GBE_SCREEN_H) {
            io[GBE_PPU_IF] |= 1;
            gb->ppu.frame_ready = true;
        }
        break;
    }
    gbe_ppu_set_mode(gb, io[GBE_PPU_LY] < GBE_SCREEN_H ? mode : 1);
}

GBE_NOINLINE void gbe_run_events(GBE_System* gb) {
    if (gbe_reached(gb, gb->events[GBE_EVENT_TIMER])) gbe_timer_sync(gb);
    if (gbe_reached(gb, gb->events[GBE_EVENT_PPU])) {
        if (gb->mem.io[GBE_PPU_LCDC] & 0x80) gbe_ppu_advance(gb);
        else                                 gbe_schedule(gb, GBE_EVENT_PPU, gbe_never(gb));
    }
    if (gbe_reached(gb, gb->events[GBE_EVENT_FRAME])) gbe_schedule(gb, GBE_EVENT_FRAME, gbe_never(gb));
    gb->cpu.attention = true;
}

GBE_ALWAYS_INLINE void gbe_tick(GBE_System* gb) {
    gb->clock += gb->cpu.cycle_clocks;
    if (gbe_reached(gb, gb->next_event)) gbe_run_events(gb);
}

GBE_ALWAYS_INLINE uint8_t gbe_read_byte(GBE_System* gb, gbeptr_t addr) {
    gbe_tick(gb);
    return gbe_mem_read_byte(gb, addr);
}

GBE_INLINE void gbe_write_byte(GBE_System* gb, gbeptr_t addr, uint8_t value) {
    gbe_tick(gb);
    gbe_mem_write_byte(gb, addr, value);
}

GBE_INLINE uint16_t gbe_read_word(GBE_System* gb, gbeptr_t addr) {
    uint8_t low = gbe_read_byte(gb, addr);
    uint8_t high = gbe_read_byte(gb, addr + 1);
    return (high << 8) | low;
}

GBE_INLINE void gbe_write_word(GBE_System* gb, gbeptr_t addr, uint16_t value) {
    gbe_write_byte(gb, addr, value & 0xFF);
    gbe_write_byte(gb, addr + 1, (value >> 8) & 0xFF);
}

GBE_ALWAYS_INLINE uint8_t gbe_fetch_byte(GBE_System* gb) {
    uint8_t value = gbe_read_byte(gb, gb->cpu.reg[GBE_REG_PC]);
    gb->cpu.reg[GBE_REG_PC]++;
    return value;
}

GBE_INLINE uint16_t gbe_fetch_word(GBE_System* gb) {
    uint16_t value = gbe_read_word(gb, gb->cpu.reg[GBE_REG_PC]);
    gb->cpu.reg[GBE_REG_PC] += 2;
    return value;
}

static const GBE_Register8Bit gbe_reg8bit_map[] = {
    GBE_REG_B, GBE_REG_C, GBE_REG_D, GBE_REG_E, GBE_REG_H, GBE_REG_L, GBE_REG_F, GBE_REG_A
};
static const GBE_Register gbe_reg16stk_map[] = {
    GBE_REG_BC, GBE_REG_DE, GBE_REG_HL, GBE_REG_AF
};

GBE_ALWAYS_INLINE uint8_t gbe_read_operand(GBE_System* gb, uint8_t operand) {
    if (operand == 6) {
        return gbe_read_byte(gb, gbe_get_reg16(gb, GBE_REG_HL));
    }
    return gbe_get_reg8(gb, gbe_reg8bit_map[operand]);
}

GBE_ALWAYS_INLINE void gbe_write_operand(GBE_System* gb, uint8_t operand, uint8_t value) {
    if (operand == 6) {
        gbe_write_byte(gb, gbe_get_reg16(gb, GBE_REG_HL), value);
        return;
    }
    gbe_set_reg8(gb, gbe_reg8bit_map[operand], value);
}

GBE_INLINE void gbe_push_stack(GBE_System* gb, GBE_Register reg) {
    gbeptr_t addr = gbe_get_reg16(gb, GBE_REG_SP)-2;
    gbe_set_reg16(gb, GBE_REG_SP, addr);
    uint16_t value = gbe_get_reg16(gb, reg);
    gbe_write_byte(gb, addr + 1, (value >> 8) & 0xFF);
    gbe_write_byte(gb, addr, value & 0xFF);
}

GBE_INLINE void gbe_pop_stack(GBE_System* gb, GBE_Register reg) {
    gbeptr_t addr = gbe_get_reg16(gb, GBE_REG_SP);
    uint16_t value = gbe_read_word(gb, addr);
    gbe_set_reg16(gb, reg, value);
    gbe_set_reg16(gb, GBE_REG_SP, addr+2);
}

GBE_INLINE void gbe_service_interrupted(GBE_System* gb, uint8_t pending, uint8_t if_) {
    gbe_log_debug("service interrupted");
    gb->cpu.ime = false;
    gb->cpu.ime_pending = false;
    uint16_t n = 0;
    while (!((pending >> n) & 1)) n++;
    if_ &= ~(1<<n);
    gb->mem.io[GBE_PPU_IF] = if_;
    gbe_tick(gb); gbe_tick(gb);
    gbe_push_stack(gb, GBE_REG_PC);
    gbe_tick(gb);
    gbe_set_reg16(gb, GBE_REG_PC, 0x40 + n * 8);
}

// Instructions
GBE_INLINE void gbe_op_jp_imm16(GBE_System *gb) {
    gbe_log_debug("op_jp_imm16");
    gbeptr_t addr = gbe_fetch_word(gb);
    gbe_tick(gb);
    gbe_set_reg16(gb, GBE_REG_PC, addr);
}

GBE_INLINE void gbe_op_ld_r8_imm8(GBE_System *gb, uint8_t operand) {
    gbe_log_debug("op_ld_r8_imm8");
    gbe_write_operand(gb, operand, gbe_fetch_byte(gb));
}

GBE_INLINE void gbe_op_ld_r8_r8(GBE_System *gb, uint8_t op_dest, uint8_t op_src) {
    gbe_log_debug("op_ld_r8_r8");
    gbe_write_operand(gb, op_dest, gbe_read_operand(gb, op_src));
}

GBE_INLINE void gbe_op_ld_r16_imm16(GBE_System *gb, uint8_t p) {
    gbe_log_debug("op_ld_r16_imm16");
    uint16_t val = gbe_fetch_word(gb);
    gbe_set_reg16(gb, p+GBE_REG_BC, val);
}

GBE_INLINE void gbe_op_add_hl_r16(GBE_System *gb, uint8_t p) {
    gbe_log_debug("op_add_hl_r16");
    gbe_tick(gb);
    uint16_t hl = gbe_get_reg16(gb, GBE_REG_HL);
    GBE_Register reg = p+GBE_REG_BC;
    uint16_t val = gbe_get_reg16(gb, reg);
    uint32_t sum = hl+val;
    gbe_set_reg16(gb, GBE_REG_HL, sum);
    uint8_t f = gbe_get_reg8(gb, GBE_REG_F) & GBE_FLAG_Z; 
    if ((hl & 0x0FFF) + (val & 0x0FFF) > 0x0FFF) f |= GBE_FLAG_H;
    if (sum > 0xFFFF) f |= GBE_FLAG_C;
    gbe_set_reg8(gb, GBE_REG_F, f);
}

GBE_INLINE void gbe_op_call_imm16(GBE_System *gb) {
    gbe_log_debug("op_call_imm16");
    gbeptr_t addr = gbe_fetch_word(gb);
    gbe_tick(gb);
    gbe_push_stack(gb, GBE_REG_PC);
    gbe_set_reg16(gb, GBE_REG_PC, addr);
}

GBE_INLINE void gbe_op_rst_tgt3(GBE_System *gb, uint16_t addr) {
    gbe_log_debug("rst tgt3");
    gbe_tick(gb);
    gbe_push_stack(gb, GBE_REG_PC);
    gbe_set_reg16(gb, GBE_REG_PC, addr);
}

GBE_INLINE void gbe_op_bit_b3_r8(GBE_System *gb, uint8_t b3, uint8_t r8) {
    gbe_log_debug("op_bit_b3_r8");
    uint8_t val = gbe_read_operand(gb, r8);
    uint8_t bit = (val >> b3) & 1;
    uint8_t f = gbe_get_reg8(gb, GBE_REG_F);
    if(bit) f = f & ~(1 << 7);
    else    f = f |  (1 << 7);
    f = f & ~(1 << 6);
    f = f |  (1 << 5);
    gbe_set_reg8(gb, GBE_REG_F, f);
}

GBE_INLINE void gbe_op_ret(GBE_System *gb) {
    gbe_log_debug("op_ret");
    gbe_pop_stack(gb, GBE_REG_PC);
    gbe_tick(gb);
}

GBE_INLINE void gbe_op_reti(GBE_System *gb) {
    gbe_log_debug("op_reti");
    gbe_op_ret(gb);
    gb->cpu.ime = true;
    gb->cpu.attention = true;
}

GBE_INLINE void gbe_op_jp_hl(GBE_System *gb) {
    gbe_log_debug("op_jp_hl");
    gbe_set_reg16(gb, GBE_REG_PC, gbe_get_reg16(gb, GBE_REG_HL));
}

GBE_INLINE void gbe_op_ld_sp_hl(GBE_System *gb) {
    gbe_log_debug("op_ld_sp_hl");
    gbe_set_reg16(gb, GBE_REG_SP, gbe_get_reg16(gb, GBE_REG_HL));
    gbe_tick(gb);
}

GBE_ALWAYS_INLINE bool gbe_check_cond(GBE_System *gb, uint8_t idx) {
    uint8_t f = gbe_get_reg8(gb, GBE_REG_F);
    switch (idx) {
    case 0: return !(f & GBE_FLAG_Z);
    case 1: return f & GBE_FLAG_Z;
    case 2: return !(f & GBE_FLAG_C);
    case 3: return f & GBE_FLAG_C;
    default: GBE_UNREACHABLE();
    }
    return false;
}

GBE_INLINE void gbe_op_ret_cond(GBE_System *gb, uint8_t idx) {
    gbe_log_debug("op_ret_cond");
    gbe_tick(gb);
    bool val = gbe_check_cond(gb, idx);
    
    if (val) gbe_op_ret(gb);
}

GBE_INLINE void gbe_op_push_r16(GBE_System *gb, uint8_t p) {
    gbe_log_debug("op_push_r16");
    gbe_tick(gb);
    gbe_push_stack(gb, gbe_reg16stk_map[p]);
}

GBE_INLINE void gbe_op_pop_r16(GBE_System *gb, uint8_t p) {
    gbe_log_debug("op_pop_r16");
    gbe_pop_stack(gb, gbe_reg16stk_map[p]);
}

GBE_INLINE void gbe_op_add_a_value(GBE_System *gb, uint8_t value) {
    gbe_log_debug("add A, value");
    uint8_t a = gbe_get_reg8(gb, GBE_REG_A);
    uint16_t sum = a + value;
    uint8_t f = 0;
    if ((sum & 0xFF) == 0)                     f |= GBE_FLAG_Z;
    if ((a & 0x0F) + (value & 0x0F) > 0x0F)    f |= GBE_FLAG_H;
    if (sum > 0xFF)                            f |= GBE_FLAG_C;
    gbe_set_reg8(gb, GBE_REG_A, sum & 0xFF);
    gbe_set_reg8(gb, GBE_REG_F, f);
}

GBE_INLINE void gbe_op_adc_a_value(GBE_System *gb, uint8_t value) {
    gbe_log_debug("adc A, value");
    uint8_t a = gbe_get_reg8(gb, GBE_REG_A);
    uint8_t carry = (gbe_get_reg8(gb, GBE_REG_F) & GBE_FLAG_C) ? 1 : 0;
    uint16_t sum = a + value + carry;
    uint8_t f = 0;
    if ((sum & 0xFF) == 0)                             f |= GBE_FLAG_Z;
    if ((a & 0x0F) + (value & 0x0F) + carry > 0x0F)    f |= GBE_FLAG_H;
    if (sum > 0xFF)                                    f |= GBE_FLAG_C;
    gbe_set_reg8(gb, GBE_REG_A, sum & 0xFF);
    gbe_set_reg8(gb, GBE_REG_F, f);
}

GBE_INLINE void gbe_op_sub_a_value(GBE_System *gb, uint8_t value) {
    gbe_log_debug("sub A, value");
    uint8_t a = gbe_get_reg8(gb, GBE_REG_A);
    uint8_t f = GBE_FLAG_N;
    if (a == value)                      f |= GBE_FLAG_Z;
    if ((a & 0x0F) < (value & 0x0F))     f |= GBE_FLAG_H;
    if (a < value)                       f |= GBE_FLAG_C;
    gbe_set_reg8(gb, GBE_REG_A, a - value);
    gbe_set_reg8(gb, GBE_REG_F, f);
}

GBE_INLINE void gbe_op_sbc_a_value(GBE_System *gb, uint8_t value) {
    gbe_log_debug("sbc A, value");
    uint8_t a = gbe_get_reg8(gb, GBE_REG_A);
    uint8_t carry = (gbe_get_reg8(gb, GBE_REG_F) & GBE_FLAG_C) ? 1 : 0;
    int diff = a - value - carry;        // int: può essere negativo
    uint8_t f = GBE_FLAG_N;
    if ((diff & 0xFF) == 0)                      f |= GBE_FLAG_Z;
    if ((a & 0x0F) < (value & 0x0F) + carry)     f |= GBE_FLAG_H;
    if (diff < 0)                                f |= GBE_FLAG_C;
    gbe_set_reg8(gb, GBE_REG_A, diff & 0xFF);
    gbe_set_reg8(gb, GBE_REG_F, f);
}

GBE_INLINE void gbe_op_xor_a_val(GBE_System *gb, uint8_t value) {
    gbe_log_debug("xor A, value");
    uint8_t a = gbe_get_reg8(gb, GBE_REG_A);
    a ^= value;
    gbe_set_reg8(gb, GBE_REG_A, a);
    if (a == 0) gbe_set_reg8(gb, GBE_REG_F, GBE_FLAG_Z);
    else        gbe_set_reg8(gb, GBE_REG_F, 0);
}

GBE_INLINE void gbe_op_or_a_val(GBE_System *gb, uint8_t value) {
    gbe_log_debug("or A, value");
    uint8_t a = gbe_get_reg8(gb, GBE_REG_A);
    a |= value;
    gbe_set_reg8(gb, GBE_REG_A, a);
    if (a == 0) gbe_set_reg8(gb, GBE_REG_F, GBE_FLAG_Z);
    else        gbe_set_reg8(gb, GBE_REG_F, 0);
}

GBE_INLINE void gbe_op_and_a_val(GBE_System *gb, uint8_t value) {
    gbe_log_debug("and A, value");
    uint8_t a = gbe_get_reg8(gb, GBE_REG_A);
    a &= value;
    gbe_set_reg8(gb, GBE_REG_A, a);
    if (a == 0) gbe_set_reg8(gb, GBE_REG_F, GBE_FLAG_Z | GBE_FLAG_H);
    else        gbe_set_reg8(gb, GBE_REG_F, GBE_FLAG_H);
}

GBE_INLINE void gbe_op_cp_a_val(GBE_System *gb, uint8_t value) {
    gbe_log_debug("cp A, value");
    uint8_t a = gbe_get_reg8(gb, GBE_REG_A);
    uint8_t f = GBE_FLAG_N;
    if (a == value) f |= GBE_FLAG_Z;
    else if(a < value) f |= GBE_FLAG_C;
    if((a & 0x0F) < (value & 0x0F)) f |= GBE_FLAG_H;
    gbe_set_reg8(gb, GBE_REG_F, f);
}

GBE_INLINE void gbe_op_ldh_imm8_a(GBE_System *gb) {
    gbe_log_debug("ldh [imm8], A");
    uint8_t n = gbe_fetch_byte(gb);
    uint8_t a = gbe_get_reg8(gb, GBE_REG_A);
    gbe_write_byte(gb, 0xFF00+n, a);
}

GBE_INLINE void gbe_op_ldh_a_imm8(GBE_System *gb) {
    gbe_log_debug("ldh A, [imm8]");
    uint8_t n = gbe_fetch_byte(gb);
    uint8_t value = gbe_read_byte(gb, 0xFF00+n);
    gbe_set_reg8(gb, GBE_REG_A, value);
}

GBE_INLINE void gbe_op_ldh_c_a(GBE_System *gb) {
    gbe_log_debug("ldh [C], A");
    gbe_write_byte(gb, 0xFF00+gbe_get_reg8(gb, GBE_REG_C), gbe_get_reg8(gb, GBE_REG_A));
}

GBE_INLINE void gbe_op_ldh_a_c(GBE_System *gb) {
    gbe_log_debug("ldh A, [C]");
    gbe_set_reg8(gb, GBE_REG_A, gbe_read_byte(gb, 0xFF00+gbe_get_reg8(gb, GBE_REG_C)));
}

GBE_INLINE gbeptr_t gbe_r16mem_addr(GBE_System *gb, uint8_t p) {
    gbeptr_t addr;
    if (p == 3) addr = gbe_get_reg16(gb, GBE_REG_HL);
    else        addr = gbe_get_reg16(gb, gbe_reg16stk_map[p]);
    if(p == 2) {
        gbe_set_reg16(gb, GBE_REG_HL, addr+1);
    } else if (p == 3) {
        gbe_set_reg16(gb, GBE_REG_HL, addr-1);
    }
    return addr;
}

GBE_INLINE void gbe_op_ld_r16mem_a(GBE_System *gb, uint8_t p) {
    gbe_log_debug("ld [r16mem], A"); 
    gbeptr_t addr = gbe_r16mem_addr(gb, p);
    uint8_t a = gbe_get_reg8(gb, GBE_REG_A);
    gbe_write_byte(gb, addr, a);
}

GBE_INLINE void gbe_op_ld_a_r16mem(GBE_System *gb, uint8_t p) {
    gbe_log_debug("ld A, [r16mem]"); 
    gbeptr_t addr = gbe_r16mem_addr(gb, p);
    uint8_t val = gbe_read_byte(gb, addr);
    gbe_set_reg8(gb, GBE_REG_A, val);
}

GBE_INLINE void gbe_op_inc_r16(GBE_System *gb, uint8_t p) {
    gbe_log_debug("inc r16");
    gbe_tick(gb);
    GBE_Register reg = p+GBE_REG_BC;
    uint16_t val = gbe_get_reg16(gb, reg);
    gbe_set_reg16(gb, reg, val+1);
}

GBE_INLINE void gbe_op_dec_r16(GBE_System *gb, uint8_t p) {
    gbe_log_debug("dec r16"); 
    gbe_tick(gb);
    GBE_Register reg = p+GBE_REG_BC;
    uint16_t val = gbe_get_reg16(gb, reg);
    gbe_set_reg16(gb, reg, val-1);
}

GBE_INLINE void gbe_op_ld_imm16_sp(GBE_System *gb) {
    gbe_log_debug("ld [imm16], SP");
    uint16_t addr = gbe_fetch_word(gb);
    gbe_write_word(gb, addr, gbe_get_reg16(gb, GBE_REG_SP));
}

GBE_INLINE void gbe_op_ld_imm16_a(GBE_System *gb) {
    gbe_log_debug("ld [imm16], A");
    uint16_t addr = gbe_fetch_word(gb);
    gbe_write_byte(gb, addr, gbe_get_reg8(gb, GBE_REG_A));
}

GBE_INLINE void gbe_op_ld_a_imm16(GBE_System *gb) {
    gbe_log_debug("ld A, [imm16]");
    uint16_t addr = gbe_fetch_word(gb);
    uint8_t val = gbe_read_byte(gb, addr);
    gbe_set_reg8(gb, GBE_REG_A, val);
}

// SP + imm8 con segno: H e C vengono dalla somma senza segno sul byte basso
GBE_INLINE uint16_t gbe_add_sp_imm8(GBE_System *gb) {
    uint16_t sp = gbe_get_reg16(gb, GBE_REG_SP);
    uint8_t n = gbe_fetch_byte(gb);
    uint8_t f = 0;
    if ((sp & 0x0F) + (n & 0x0F) > 0x0F) f |= GBE_FLAG_H;
    if ((sp & 0xFF) + n > 0xFF)          f |= GBE_FLAG_C;
    gbe_set_reg8(gb, GBE_REG_F, f);
    gbe_tick(gb);
    return sp + (int8_t)n;
}

GBE_INLINE void gbe_op_add_sp_imm8(GBE_System *gb) {
    gbe_log_debug("add SP, imm8");
    gbe_set_reg16(gb, GBE_REG_SP, gbe_add_sp_imm8(gb));
    gbe_tick(gb);
}

GBE_INLINE void gbe_op_ld_hl_sp_imm8(GBE_System *gb) {
    gbe_log_debug("ld HL, SP + imm8");
    gbe_set_reg16(gb, GBE_REG_HL, gbe_add_sp_imm8(gb));
}

GBE_INLINE void gbe_op_jr_imm8(GBE_System *gb) {
    gbe_log_debug("jr imm8"); 
    int8_t n = (int8_t)gbe_fetch_byte(gb);
    gbe_tick(gb);
    uint16_t pc = gbe_get_reg16(gb, GBE_REG_PC);
    gbe_set_reg16(gb, GBE_REG_PC, pc+n);
}

GBE_INLINE void gbe_op_jr_cond_imm8(GBE_System *gb, uint8_t cond) {
    gbe_log_debug("jr cond, imm8"); 
    bool val = gbe_check_cond(gb, cond);
    if(val) gbe_op_jr_imm8(gb);
    else gbe_fetch_byte(gb);
}

GBE_INLINE void gbe_op_inc_r8(GBE_System *gb, uint8_t y) {
    gbe_log_debug("inc r8");
    uint8_t val = gbe_read_operand(gb, y) + 1;
    gbe_write_operand(gb, y, val);
    uint8_t f = gbe_get_reg8(gb, GBE_REG_F) & GBE_FLAG_C;
    if (val == 0) {
        f |=GBE_FLAG_Z;
    }
    if ((val & 0x0F) == 0) {
        f |= GBE_FLAG_H;
    }
    gbe_set_reg8(gb, GBE_REG_F, f);
}

GBE_INLINE void gbe_op_dec_r8(GBE_System *gb, uint8_t y) {
    gbe_log_debug("dec r8"); 
    uint8_t val = gbe_read_operand(gb, y) - 1;
    gbe_write_operand(gb, y, val);
    uint8_t f = gbe_get_reg8(gb, GBE_REG_F) & GBE_FLAG_C;
    f |= GBE_FLAG_N;
    if (val == 0) {
        f |=GBE_FLAG_Z;
    }
    if ((val & 0x0F) == 0x0f) {
        f |= GBE_FLAG_H;
    }
    gbe_set_reg8(gb, GBE_REG_F, f);
}

GBE_INLINE void gbe_op_res_b3_r8(GBE_System *gb, uint8_t b3, uint8_t r8) {
    gbe_log_debug("res b3, r8");
    uint8_t val = gbe_read_operand(gb, r8);
    val &= ~(1<<b3);
    gbe_write_operand(gb, r8, val);
}

GBE_INLINE void gbe_op_set_b3_r8(GBE_System *gb, uint8_t b3, uint8_t r8) {
    gbe_log_debug("set b3, r8");
    uint8_t val = gbe_read_operand(gb, r8);
    val |= (1<<b3);
    gbe_write_operand(gb, r8, val);
}

GBE_INLINE void gbe_op_di(GBE_System *gb) {
    gbe_log_debug("di");
    gb->cpu.ime = false;
    gb->cpu.ime_pending = false;
}

GBE_INLINE void gbe_op_ei(GBE_System *gb) {
    gbe_log_debug("ei");
    gb->cpu.ime_pending = true;
    gb->cpu.attention = true;
}

GBE_INLINE void gbe_op_halt(GBE_System *gb) {
    gbe_log_debug("halt");
    gb->cpu.halted = true;
    gb->cpu.attention = true;
}

// Approssimato come halt: lo sveglia un interrupt abilitato, non un tasto qualsiasi
GBE_INLINE void gbe_op_stop(GBE_System *gb) {
    gbe_log_debug("stop");
    gbe_fetch_byte(gb); // stop occupa 2 byte
#ifdef GBE_GBCOLOR
    if (gb->color.on && (gb->mem.io[GBE_KEY1] & 1)) { // cambio di velocita' richiesto
        bool faster = gb->cpu.cycle_clocks == 2;
        gb->mem.io[GBE_KEY1] = faster ? 0xFE : 0x7E;
        gbe_timer_write(gb, GBE_TIMER_DIV, 0);
        gb->cpu.cycle_clocks = faster ? 1 : 2;
        gbe_timer_sync(gb); // l'overflow arriva prima o dopo
        return;
    }
#endif
    gb->cpu.halted = true;
    gb->cpu.attention = true;
}

// Gli opcode illegali bloccano la CPU: halt senza interrupt che possano svegliarla
GBE_INLINE void gbe_op_illegal(GBE_System *gb, uint8_t opcode) {
    gbe_log_error("illegal opcode %02X at PC=%04X", opcode, gbe_get_reg16(gb, GBE_REG_PC) - 1);
    gb->mem.ie = 0;
    gb->cpu.halted = true;
    gb->cpu.attention = true;
}

GBE_INLINE void gbe_op_jp_cond_imm16(GBE_System *gb, uint8_t cond) {
    gbe_log_debug("jp cond, imm16");
    if(gbe_check_cond(gb, cond)) gbe_op_jp_imm16(gb);
    else gbe_fetch_word(gb);
}

GBE_INLINE void gbe_op_call_cond_imm16(GBE_System *gb, uint8_t cond){
    gbe_log_debug("call cond, imm16");
    if(gbe_check_cond(gb, cond)) gbe_op_call_imm16(gb);
    else gbe_fetch_word(gb);
}

GBE_INLINE void gbe_op_cpl(GBE_System *gb) {
    gbe_log_debug("cpl");
    uint8_t a = gbe_get_reg8(gb, GBE_REG_A);
    uint8_t f = gbe_get_reg8(gb, GBE_REG_F);
    gbe_set_reg8(gb, GBE_REG_A, ~a);
    gbe_set_reg8(gb, GBE_REG_F, f | GBE_FLAG_N | GBE_FLAG_H);
}

GBE_INLINE void gbe_op_scf(GBE_System *gb) {
    gbe_log_debug("scf");
    uint8_t f = gbe_get_reg8(gb, GBE_REG_F) & GBE_FLAG_Z;
    gbe_set_reg8(gb, GBE_REG_F, f | GBE_FLAG_C);
}

GBE_INLINE void gbe_op_ccf(GBE_System *gb) {
    gbe_log_debug("ccf");
    uint8_t f = gbe_get_reg8(gb, GBE_REG_F) & (GBE_FLAG_Z | GBE_FLAG_C);
    gbe_set_reg8(gb, GBE_REG_F, f ^ GBE_FLAG_C);
}

GBE_INLINE void gbe_cb_store(GBE_System *gb, uint8_t reg, uint8_t res, uint8_t carry) {
    uint8_t f = 0;
    if (res == 0) f |= GBE_FLAG_Z;
    if (carry)    f |= GBE_FLAG_C;
    gbe_write_operand(gb, reg, res);
    gbe_set_reg8(gb, GBE_REG_F, f);
}

GBE_INLINE void gbe_op_rlc_r8(GBE_System *gb, uint8_t reg) {
    gbe_log_debug("rlc r8");
    uint8_t val = gbe_read_operand(gb, reg);
    uint8_t out = val >> 7;
    gbe_cb_store(gb, reg, (val << 1) | out, out);
}

GBE_INLINE void gbe_op_rrc_r8(GBE_System *gb, uint8_t reg) {
    gbe_log_debug("rrc r8");
    uint8_t val = gbe_read_operand(gb, reg);
    uint8_t out = val & 1;
    gbe_cb_store(gb, reg, (val >> 1) | (out << 7), out);
}

GBE_INLINE void gbe_op_rl_r8(GBE_System *gb, uint8_t reg) {
    gbe_log_debug("rl r8");
    uint8_t val = gbe_read_operand(gb, reg);
    uint8_t in = (gbe_get_reg8(gb, GBE_REG_F) & GBE_FLAG_C) ? 1 : 0;
    gbe_cb_store(gb, reg, (val << 1) | in, val >> 7);
}

GBE_INLINE void gbe_op_rr_r8(GBE_System *gb, uint8_t reg) {
    gbe_log_debug("rr r8");
    uint8_t val = gbe_read_operand(gb, reg);
    uint8_t in = (gbe_get_reg8(gb, GBE_REG_F) & GBE_FLAG_C) ? 1 : 0;
    gbe_cb_store(gb, reg, (val >> 1) | (in << 7), val & 1);
}

GBE_INLINE void gbe_op_sla_r8(GBE_System *gb, uint8_t reg) {
    gbe_log_debug("sla r8");
    uint8_t val = gbe_read_operand(gb, reg);
    gbe_cb_store(gb, reg, val << 1, val >> 7);
}

GBE_INLINE void gbe_op_sra_r8(GBE_System *gb, uint8_t reg) {
    gbe_log_debug("sra r8");
    uint8_t val = gbe_read_operand(gb, reg);
    gbe_cb_store(gb, reg, (val >> 1) | (val & 0x80), val & 1);
}

GBE_INLINE void gbe_op_swap_r8(GBE_System *gb, uint8_t reg) {
    gbe_log_debug("swap r8");
    uint8_t val = gbe_read_operand(gb, reg);
    gbe_cb_store(gb, reg, (val << 4) | (val >> 4), 0);
}

GBE_INLINE void gbe_op_srl_r8(GBE_System *gb, uint8_t reg) {
    gbe_log_debug("srl r8");
    uint8_t val = gbe_read_operand(gb, reg);
    gbe_cb_store(gb, reg, val >> 1, val & 1);
}

GBE_INLINE void gbe_op_rlca(GBE_System *gb) {
    gbe_log_debug("rlca");
    gbe_op_rlc_r8(gb, 7);
    gbe_set_reg8(gb, GBE_REG_F, gbe_get_reg8(gb, GBE_REG_F) & GBE_FLAG_C);
}

GBE_INLINE void gbe_op_rrca(GBE_System *gb) {
    gbe_log_debug("rrca");
    gbe_op_rrc_r8(gb, 7);
    gbe_set_reg8(gb, GBE_REG_F, gbe_get_reg8(gb, GBE_REG_F) & GBE_FLAG_C);
}

GBE_INLINE void gbe_op_rla(GBE_System *gb) {
    gbe_log_debug("rla");
    gbe_op_rl_r8(gb, 7);
    gbe_set_reg8(gb, GBE_REG_F, gbe_get_reg8(gb, GBE_REG_F) & GBE_FLAG_C);
}

GBE_INLINE void gbe_op_rra(GBE_System *gb) {
    gbe_log_debug("rra");
    gbe_op_rr_r8(gb, 7);
    gbe_set_reg8(gb, GBE_REG_F, gbe_get_reg8(gb, GBE_REG_F) & GBE_FLAG_C);
}

GBE_INLINE void gbe_op_daa(GBE_System *gb) {
    gbe_log_debug("daa");
    uint8_t a = gbe_get_reg8(gb, GBE_REG_A);
    uint8_t f = gbe_get_reg8(gb, GBE_REG_F);
    uint8_t adj = 0;
    bool carry = f & GBE_FLAG_C;

    if (f & GBE_FLAG_N) {
        if (f & GBE_FLAG_H) adj |= 0x06;
        if (carry)      adj |= 0x60;
        a -= adj;
    } else {
        if ((f & GBE_FLAG_H) || (a & 0x0F) > 0x09) adj |= 0x06;
        if (carry || a > 0x99) {
            adj |= 0x60;
            carry = true;
        }
        a += adj;
    }

    f &= GBE_FLAG_N;
    if (a == 0) f |= GBE_FLAG_Z;
    if (carry)  f |= GBE_FLAG_C;
    gbe_set_reg8(gb, GBE_REG_A, a);
    gbe_set_reg8(gb, GBE_REG_F, f);
}

// Execute

// ALU a 8 bit: usata sia dal blocco 2 (r8) sia dal blocco 3 (imm8)
GBE_ALWAYS_INLINE void gbe_exec_alu(GBE_System* gb, uint8_t op, uint8_t value) {
    switch (op) {
    case 0: gbe_op_add_a_value(gb, value); break;
    case 1: gbe_op_adc_a_value(gb, value); break;
    case 2: gbe_op_sub_a_value(gb, value); break;
    case 3: gbe_op_sbc_a_value(gb, value); break;
    case 4: gbe_op_and_a_val(gb, value); break;
    case 5: gbe_op_xor_a_val(gb, value); break;
    case 6: gbe_op_or_a_val(gb, value); break;
    case 7: gbe_op_cp_a_val(gb, value); break;
    default: GBE_UNREACHABLE();
    }
}

// Blocco 0, z = 7: operazioni su A e sui flag
GBE_ALWAYS_INLINE void gbe_exec_accumulator(GBE_System* gb, uint8_t op) {
    switch (op) {
    case 0: gbe_op_rlca(gb); break;
    case 1: gbe_op_rrca(gb); break;
    case 2: gbe_op_rla(gb); break;
    case 3: gbe_op_rra(gb); break;
    case 4: gbe_op_daa(gb); break;
    case 5: gbe_op_cpl(gb); break;
    case 6: gbe_op_scf(gb); break;
    case 7: gbe_op_ccf(gb); break;
    default: GBE_UNREACHABLE();
    }
}

// Prefisso CB, x = 0: rotazioni e shift. L'operando r8 ha indice reg
GBE_INLINE void gbe_exec_cb_shift(GBE_System* gb, uint8_t op, uint8_t reg) {
    switch (op) {
    case 0: gbe_op_rlc_r8(gb, reg); break;
    case 1: gbe_op_rrc_r8(gb, reg); break;
    case 2: gbe_op_rl_r8(gb, reg); break;
    case 3: gbe_op_rr_r8(gb, reg); break;
    case 4: gbe_op_sla_r8(gb, reg); break;
    case 5: gbe_op_sra_r8(gb, reg); break;
    case 6: gbe_op_swap_r8(gb, reg); break;
    case 7: gbe_op_srl_r8(gb, reg); break;
    default: GBE_UNREACHABLE();
    }
}

// Prefisso CB: il secondo byte e' un altro opcode
GBE_NOINLINE void gbe_exec_cb(GBE_System* gb) {
    uint8_t opcode = gbe_fetch_byte(gb);
    uint8_t x = opcode >> 6;
    uint8_t y = (opcode >> 3) & 7; // operazione (x = 0) oppure numero del bit
    uint8_t z = opcode & 7;        // operando r8
    switch (x) {
    case 0: gbe_exec_cb_shift(gb, y, z); break;
    case 1: gbe_op_bit_b3_r8(gb, y, z); break;
    case 2: gbe_op_res_b3_r8(gb, y, z); break;
    case 3: gbe_op_set_b3_r8(gb, y, z); break;
    default: GBE_UNREACHABLE();
    }
}

// Blocco 0: caricamenti, inc/dec, salti relativi, operazioni su A
GBE_ALWAYS_INLINE void gbe_exec_block0(GBE_System* gb, uint8_t opcode) {
    uint8_t y = (opcode >> 3) & 7;
    uint8_t z = opcode & 7;
    uint8_t q = y & 1;
    uint8_t p = y >> 1;
    switch (z) {
    case 0:
        switch (y) {
        case 0: gbe_log_debug("nop"); break; // nop
        case 1: gbe_op_ld_imm16_sp(gb); break;
        case 2: gbe_op_stop(gb); break;
        case 3: gbe_op_jr_imm8(gb); break;
        default: gbe_op_jr_cond_imm8(gb, y&3); break; // cond = y & 3
        }
        break;
    case 1:
        if (q == 0) {
            gbe_op_ld_r16_imm16(gb, p); // r16 = p
        } else {
            gbe_op_add_hl_r16(gb, p); // r16 = p
        }
        break;
    case 2:
        if (q == 0) {
            gbe_op_ld_r16mem_a(gb, p); // r16mem = p
        } else {
            gbe_op_ld_a_r16mem(gb, p); // r16mem = p
        }
        break;
    case 3:
        if (q == 0) {
            gbe_op_inc_r16(gb, p); // r16 = p
        } else {
            gbe_op_dec_r16(gb, p); // r16 = p
        }
        break;
    case 4: gbe_op_inc_r8(gb, y); break; // r8 = y
    case 5: gbe_op_dec_r8(gb, y); break; // r8 = y
    case 6: gbe_op_ld_r8_imm8(gb, y); break; // ld r8, imm8
    case 7: gbe_exec_accumulator(gb, y); break;
    default: GBE_UNREACHABLE();
    }
}

// Blocco 1: ld r8, r8 (con halt al posto di ld [HL], [HL])
GBE_ALWAYS_INLINE void gbe_exec_block1(GBE_System* gb, uint8_t opcode) {
    uint8_t y = (opcode >> 3) & 7;
    uint8_t z = opcode & 7;
    if (y == 6 && z == 6) {
        gbe_op_halt(gb);
    } else {
        gbe_op_ld_r8_r8(gb, y, z);
    }
}

// Blocco 2: ALU tra A e r8
GBE_ALWAYS_INLINE void gbe_exec_block2(GBE_System* gb, uint8_t opcode) {
    uint8_t y = (opcode >> 3) & 7;
    uint8_t z = opcode & 7;
    gbe_exec_alu(gb, y, gbe_read_operand(gb, z));
}

// Blocco 3: salti, chiamate, stack, I/O, ALU con imm8
GBE_ALWAYS_INLINE void gbe_exec_block3(GBE_System* gb, uint8_t opcode) {
    uint8_t y = (opcode >> 3) & 7;
    uint8_t z = opcode & 7;
    uint8_t q = y & 1;
    uint8_t p = y >> 1;
    switch (z) {
    case 0:
        switch (y) {
        case 4: gbe_op_ldh_imm8_a(gb); break;
        case 5: gbe_op_add_sp_imm8(gb); break;
        case 6: gbe_op_ldh_a_imm8(gb); break;
        case 7: gbe_op_ld_hl_sp_imm8(gb); break;
        default: gbe_op_ret_cond(gb, y); break; // cond = y
        }
        break;
    case 1:
        if (q == 0) {
            gbe_op_pop_r16(gb, p); // r16stk = p
        } else {
            switch (y) {
            case 1: gbe_op_ret(gb); break;
            case 3: gbe_op_reti(gb); break;
            case 5: gbe_op_jp_hl(gb); break;
            case 7: gbe_op_ld_sp_hl(gb); break;
            default: GBE_UNREACHABLE();
            }
        }
        break;
    case 2:
        switch (y) {
        case 4: gbe_op_ldh_c_a(gb); break;
        case 5: gbe_op_ld_imm16_a(gb); break;
        case 6: gbe_op_ldh_a_c(gb); break;
        case 7: gbe_op_ld_a_imm16(gb); break;
        default: gbe_op_jp_cond_imm16(gb, y); break; // cond = y
        }
        break;
    case 3:
        switch (y) {
        case 0: gbe_op_jp_imm16(gb); break;
        case 1: gbe_exec_cb(gb); break;
        case 6: gbe_op_di(gb); break;
        case 7: gbe_op_ei(gb); break;
        default: gbe_op_illegal(gb, opcode); break; // D3, DB, E3, EB
        }
        break;
    case 4:
        if (y < 4) {
            gbe_op_call_cond_imm16(gb, y); // cond = y
        } else {
            gbe_op_illegal(gb, opcode); // E4, EC, F4, FC
        }
        break;
    case 5:
        if (q == 0) {
            gbe_op_push_r16(gb, p); // r16stk = p
        } else if (y == 1) {
            gbe_op_call_imm16(gb);
        } else {
            gbe_op_illegal(gb, opcode); // DD, ED, FD
        }
        break;
    case 6: gbe_exec_alu(gb, y, gbe_fetch_byte(gb)); break; // ALU A, imm8
    case 7: if (opcode == 0xFF) gbe_log_info("RST 38 a PC=%04X SP=%04X", gbe_get_reg16(gb, GBE_REG_PC) - 1, gbe_get_reg16(gb, GBE_REG_SP)); gbe_op_rst_tgt3(gb, (uint16_t)y*8); break; // indirizzo = y * 8
    default: GBE_UNREACHABLE();
    }
}

GBE_ALWAYS_INLINE void gbe_exec_opcode(GBE_System* gb, uint8_t opcode) {
    switch (opcode >> 6) {
    case 0: gbe_exec_block0(gb, opcode); break;
    case 1: gbe_exec_block1(gb, opcode); break;
    case 2: gbe_exec_block2(gb, opcode); break;
    case 3: gbe_exec_block3(gb, opcode); break;
    }
}

// Un caso per opcode: con l'opcode costante il compilatore risolve tutta la decodifica
#define GBE_CASE(op)     case op: gbe_exec_opcode(gb, op); break;
#define GBE_CASES_4(op)  GBE_CASE(op) GBE_CASE((op) + 1) GBE_CASE((op) + 2) GBE_CASE((op) + 3)
#define GBE_CASES_16(op) GBE_CASES_4(op) GBE_CASES_4((op) + 4) GBE_CASES_4((op) + 8) GBE_CASES_4((op) + 12)
#define GBE_CASES_64(op) GBE_CASES_16(op) GBE_CASES_16((op) + 16) GBE_CASES_16((op) + 32) GBE_CASES_16((op) + 48)

GBE_ALWAYS_INLINE void gbe_exec_instr(GBE_System* gb) {
    switch (gbe_fetch_byte(gb)) {
    GBE_CASES_64(0x00)
    GBE_CASES_64(0x40)
    GBE_CASES_64(0x80)
    GBE_CASES_64(0xC0)
    }
}

// Esegue istruzioni finche' qualcosa non richiede attenzione: un evento, un
// interrupt che potrebbe scattare, halt
GBE_INLINE void gbe_step(GBE_System* gb) {
#ifdef GBE_GBCOLOR
    if (gb->color.dma_stall > 0) {
        gb->color.dma_stall--;
        gbe_tick(gb);
        return;
    }
#endif
    uint8_t if_ = gb->mem.io[GBE_PPU_IF];
    uint8_t pending = gb->mem.ie & if_ & 0x1F;
    if (pending) {
        gb->cpu.halted = false;
        if (gb->cpu.ime) {
            gbe_service_interrupted(gb, pending, if_);
            return;
        }
    }

    if (gb->cpu.halted) { // solo un evento puo' svegliare la CPU: ci salta
        uint32_t cycle = gb->cpu.cycle_clocks, left = gb->next_event - gb->clock;
        gb->clock += (left - 1) / cycle * cycle;
        gbe_tick(gb);
        return;
    }

    bool enable_ime = gb->cpu.ime_pending; // ei ha effetto dopo l'istruzione successiva
    gb->cpu.attention = false;
    do gbe_exec_instr(gb); while (!gb->cpu.attention && !enable_ime);
    if (enable_ime && gb->cpu.ime_pending) {
        gb->cpu.ime = true;
        gb->cpu.ime_pending = false;
    }
}

GBE_DEF bool gbe_run_frame(GBE_System* gb) {
    gb->ppu.frame_ready = false;
    gb->apu.sample_count = 0;
    uint32_t end = gb->clock + 2 * GBE_FRAME_CYCLES;
    gbe_schedule(gb, GBE_EVENT_FRAME, end);
    while (!gb->ppu.frame_ready && !gbe_reached(gb, end)) gbe_step(gb);
    gbe_apu_run(&gb->apu, gb->clock);
    return gb->ppu.frame_ready;
}

#endif // GBE_IMPLEMENTATION
