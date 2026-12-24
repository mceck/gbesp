#define GBE_IMPLEMENTATION
#include "platform.h"

// Frames emulated for each one shown while fast forwarding
#ifndef FAST_FORWARD_SPEED
#define FAST_FORWARD_SPEED 6
#endif

// The buttons drawn in platform/raylib/shell.html press these same keys
static const struct { GBE_Key key; GBE_Button button; } keybinds[] = {
    {GBE_KEY_D,          GBE_BTN_RIGHT},
    {GBE_KEY_A,          GBE_BTN_LEFT},
    {GBE_KEY_W,          GBE_BTN_UP},
    {GBE_KEY_S,          GBE_BTN_DOWN},
    {GBE_KEY_SPACE,      GBE_BTN_A},
    {GBE_KEY_LEFT_SHIFT, GBE_BTN_B},
    {GBE_KEY_BACKSPACE,  GBE_BTN_SELECT},
    {GBE_KEY_ENTER,      GBE_BTN_START},
};
#define KEY_PALETTE   GBE_KEY_P
#define KEY_POWER_OFF GBE_KEY_F10 // out of the way: not to be hit by mistake
#ifdef __EMSCRIPTEN__
#define KEY_FAST_FORWARD GBE_KEY_TAB // Ctrl+W would close the page
#else
#define KEY_FAST_FORWARD GBE_KEY_LEFT_CONTROL
#endif

static GBE_System gb;

// ESP32 only. Fast forward is left out: the board has no margin for it. So is
// power off: there is a single ROM, and the reset button restarts it
static void bind_pins(void) {
    input_bind_axis(32, GBE_KEY_D, GBE_KEY_A);
    input_bind_axis(36, GBE_KEY_W, GBE_KEY_S);
    input_bind_pin(26, GBE_KEY_SPACE);
    input_bind_pin(15, GBE_KEY_LEFT_SHIFT);
    input_bind_pin(25, GBE_KEY_BACKSPACE);
    input_bind_pin(2, GBE_KEY_ENTER);
    input_bind_pin(0, KEY_PALETTE); // BOOT button of the board
}

static uint8_t pressed_buttons(void) {
    uint8_t buttons = 0;
    for (size_t i = 0; i < sizeof(keybinds) / sizeof(keybinds[0]); i++) {
        if (input_key_down(keybinds[i].key)) buttons |= keybinds[i].button;
    }
    return buttons;
}

#ifdef ESP_PLATFORM
int app_main(void)
#else
int main(void)
#endif
{
    render_init(&gb);
    bind_pins();
    audio_init();

    while (!render_should_close() && rom_load(&gb.cartridge)) {
        gbe_init(&gb);
        save_load(&gb.cartridge);
        gbe_print_rom_info(&gb.cartridge);

        while (!render_should_close() && !input_key_pressed(KEY_POWER_OFF)) {
            gbe_set_buttons(&gb, pressed_buttons());
            if (input_key_pressed(KEY_PALETTE)) gbe_next_palette(&gb);
            bool new_frame = false;
            for (int i = input_key_down(KEY_FAST_FORWARD) ? FAST_FORWARD_SPEED : 1; i > 0; i--) new_frame |= gbe_run_frame(&gb);
            if (new_frame) render_frame();
            audio_write(gb.apu.samples, gb.apu.sample_count); // of the last frame: the output keeps its pace
            if (gbe_cartridge_save_due(&gb.cartridge)) save_store(&gb.cartridge);
            render_end_loop();
        }
        save_store(&gb.cartridge);
        gbe_cartridge_free(&gb.cartridge);
    }
    return 0;
}
