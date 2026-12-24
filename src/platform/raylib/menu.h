#ifndef GBE_MENU_H
#define GBE_MENU_H

#include <stdbool.h>
#include <stddef.h>

// Lets the user choose a ROM among those in dir. False if the window is closed
bool menu_choose_rom(const char* dir, char* path, size_t size);

#endif // GBE_MENU_H
