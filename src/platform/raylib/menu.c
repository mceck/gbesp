#include <raylib.h>
#include <stdio.h>
#include <stdlib.h>
#include <strings.h>
#include "menu.h"

#define MARGIN 24
#define TOP    88 // of the list
#define ROW    36
#define FONT   20

static int compare_paths(const void* a, const void* b) {
    return strcasecmp(*(char* const*)a, *(char* const*)b);
}

static bool pressed(int key, int alternative) {
    return IsKeyPressed(key) || IsKeyPressedRepeat(key) || IsKeyPressed(alternative) || IsKeyPressedRepeat(alternative);
}

static void draw(const char* dir, FilePathList roms, int selected) {
    int visible = (GetScreenHeight() - TOP) / ROW;
    int first = selected < visible ? 0 : selected - visible + 1;

    BeginDrawing();
    ClearBackground(RAYWHITE);
    DrawText("Choose a game", MARGIN, MARGIN, 3 * FONT / 2, DARKGRAY);
    if (roms.count == 0) DrawText(TextFormat("No .gb or .gbc file in %s/", dir), MARGIN, TOP, FONT, GRAY);
    for (int i = first; i < (int)roms.count && i < first + visible; i++) {
        int y = TOP + (i - first) * ROW;
        if (i == selected) DrawRectangle(0, y, GetScreenWidth(), ROW, DARKGRAY);
        DrawText(GetFileNameWithoutExt(roms.paths[i]), MARGIN, y + (ROW - FONT) / 2, FONT, i == selected ? RAYWHITE : DARKGRAY);
    }
    EndDrawing();
}

bool menu_choose_rom(const char* dir, char* path, size_t size) {
    int selected = 0;
    bool chosen = false, closed = false;
    EnableEventWaiting(); // redraw only when something happens
    while (!chosen && !closed) {
        // Read every time: ROMs can be added while the menu is open
        FilePathList roms = LoadDirectoryFilesEx(dir, ".gb;.gbc", false);
        int count = roms.count;
        if (count) qsort(roms.paths, count, sizeof(roms.paths[0]), compare_paths);
        if (selected >= count) selected = 0;

        draw(dir, roms, selected);
        closed = WindowShouldClose(); // on the web it sleeps, and keys arrive: read them after it
        if (count) {
            chosen = IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_SPACE);
            if (chosen) snprintf(path, size, "%s", roms.paths[selected]);
            if (pressed(KEY_S, KEY_DOWN)) selected = (selected + 1) % count;
            if (pressed(KEY_W, KEY_UP))   selected = (selected + count - 1) % count;
        }
        UnloadDirectoryFiles(roms);
    }
    DisableEventWaiting();
    return chosen;
}
