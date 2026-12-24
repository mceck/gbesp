#ifndef GBE_FILE_H
#define GBE_FILE_H

#include <stdbool.h>
#include "da.h"

bool read_entire_file(const char *path, String *str);

#endif // GBE_FILE_H