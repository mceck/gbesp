#include <raylib.h>
#include <stdlib.h>
#include "../../platform.h"

#ifndef SCALE
#define SCALE 4
#endif
#define FRAME_TIME (GBE_FRAME_CYCLES / 1048576.0) // 59.73 Hz

static Texture texture;
static double next_frame;
static gbe_pixel_t screen[GBE_SCREEN_RES];

void render_init(GBE_System* gb) {
    gb->ppu.screen = screen;
    InitWindow(GBE_SCREEN_W*SCALE, GBE_SCREEN_H*SCALE, "GBEsp32");
    atexit(CloseWindow);
    Image img = GenImageColor(GBE_SCREEN_W, GBE_SCREEN_H, BLACK);
    texture = LoadTextureFromImage(img);
    UnloadImage(img);
    next_frame = GetTime();
}

#ifdef __EMSCRIPTEN__
#include <emscripten.h>

// WindowShouldClose would sleep 12 ms, whatever the time left in the frame
bool render_should_close(void) {
    return false;
}

// The browser only runs while we sleep: do it even when late
static void sleep_for(double seconds) {
    emscripten_sleep(seconds > 0 ? seconds * 1000 : 0);
}
#else
bool render_should_close(void) {
    return WindowShouldClose();
}

static void sleep_for(double seconds) {
    if (seconds > 0) WaitTime(seconds);
}
#endif

void render_frame(void) {
    UpdateTexture(texture, screen);
}

void render_end_loop(void) {
    BeginDrawing();
    DrawTextureEx(texture, (Vector2){0, 0}, 0.0f, SCALE, WHITE);
#ifdef SHOW_FPS
    DrawFPS(8, 8);
#endif
    EndDrawing();

    next_frame += FRAME_TIME;
    double left = next_frame - GetTime();
    if (left < 0) next_frame = GetTime(); // late: do not rush to catch up
    sleep_for(left);
}
