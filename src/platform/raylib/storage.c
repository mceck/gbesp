#include <stdio.h>
#include <string.h>
#include "../../file.h"
#include "../../platform.h"
#include "menu.h"

#define ROM_DIR "roms"

static char rom_path[FILENAME_MAX];

// Keeps asking until a ROM can be played
bool rom_load(GBE_Cartridge* cart) {
    static String rom;
    while (menu_choose_rom(ROM_DIR, rom_path, sizeof(rom_path))) {
        rom.length = 0;
        if (!read_entire_file(rom_path, &rom)) fprintf(stderr, "cannot read %s\n", rom_path);
        else if (gbe_cartridge_init(cart, (const uint8_t*)rom.data, rom.length)) return true;
    }
    return false;
}

// The save lives next to the ROM: same path, with its extension replaced by ext
static void save_path(char* out, size_t size, const char* ext) {
    const char* dot = strrchr(rom_path, '.');
    snprintf(out, size, "%.*s%s", (int)(dot - rom_path), rom_path, ext);
}

void save_load(GBE_Cartridge* cart) {
    char path[FILENAME_MAX];
    save_path(path, sizeof(path), ".sav");
    FILE* f = fopen(path, "rb");
    if (!f) return;
    fread(cart->ram, 1, cart->save_size, f);
    fclose(f);
}

void save_store(const GBE_Cartridge* cart) {
    if (cart->save_size == 0) return;
    char path[FILENAME_MAX], tmp[FILENAME_MAX];
    save_path(path, sizeof(path), ".sav");
    save_path(tmp, sizeof(tmp), ".sav.tmp");
    // Write aside and rename: a crash never leaves half a save
    FILE* f = fopen(tmp, "wb");
    bool ok = f && fwrite(cart->ram, 1, cart->save_size, f) == cart->save_size;
    if (f && fclose(f) != 0) ok = false;
    if (!ok || rename(tmp, path) != 0) fprintf(stderr, "cannot write %s\n", path);
}
