#ifndef GBE_PLATFORM_H
#define GBE_PLATFORM_H

#ifdef GBE_GBCOLOR
#error "Define GBE_GBCOLOR only here in platform.h: every file must see it"
#endif
// Game Boy Color support: comment out for the original Game Boy only
#define GBE_GBCOLOR
#ifdef ESP_PLATFORM
#define GBE_RGB565
#endif
#include "gbe.h"
#include "keys.h"

// What main.c needs from a platform. Implemented in platform/<name>/

// storage.c
bool rom_load(GBE_Cartridge* cart); // may ask the user which one. False to quit
void save_load(GBE_Cartridge* cart);
void save_store(const GBE_Cartridge* cart);

// render.c
void render_init(GBE_System* gb); // decides where the PPU draws
bool render_should_close(void);
void render_frame(void);    // a new frame is ready
void render_end_loop(void); // end of an iteration, with or without a new frame

// input.c
// What the pins of a board press: a button to ground, or an analog axis with a
// key at each end. Ignored where there is a keyboard
void input_bind_pin(int pin, GBE_Key key);
void input_bind_axis(int pin, GBE_Key low, GBE_Key high);
bool input_key_down(GBE_Key key);
bool input_key_pressed(GBE_Key key); // true once per press

// audio.c
void audio_init(void);
void audio_write(const int16_t (*samples)[2], int count); // may block while the output queue is full

#endif // GBE_PLATFORM_H
