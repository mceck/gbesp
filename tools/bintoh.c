#define DS_NO_PREFIX
#define DS_IMPLEMENTATION
#include "ds.h"

int main(int argc, char** argv)
{
    if (argc < 2) {
        printf("Usage: %s <input_file>\n", argv[0]);
        return 1;
    }
    char* input_file = argv[1];
    char* output_file = "dmg-acid2.h";
    if (argc >= 3) {
        output_file = argv[2];
    }
    String in = {0};
    String out = {0};
    read_entire_file(input_file, &in);

    str_appendf(&out, "#include <stdint.h>\n\n");
    str_appendf(&out, "const uint8_t rom[] = {\n");
    for (size_t i = 0; i < in.length; i++) {
        str_appendf(&out, "0x%02X", (unsigned char)in.data[i]);
        if (i < in.length - 1) {
            str_appendf(&out, ", ");
        }
        if ((i + 1) % 16 == 0) {
            str_appendf(&out, "\n");
        }
    }
    str_appendf(&out, "};\n");
    write_entire_file(output_file, &out);
    da_free(&in);
    da_free(&out);
    return 0;
}