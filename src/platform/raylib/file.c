#include "../../file.h"
#include <stdio.h>


bool read_entire_file(const char *path, String *str) {
    bool result = false;

    FILE *f = fopen(path, "rb");
    if (f == NULL) goto cleanup;
    if (fseek(f, 0, SEEK_END) < 0) goto cleanup;
    long s = ftell(f);
    if (s < 0) goto cleanup;
    if (fseek(f, 0, SEEK_SET) < 0) goto cleanup;

    size_t size = str->length + s;
    da_reserve(str, size);
    fread(str->data + str->length, s, 1, f);
    if (ferror(f)) goto cleanup;
    str->length = size;
    result = true;
cleanup:
    if (f) fclose(f);
    return result;
}
