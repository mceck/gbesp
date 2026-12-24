#include <raylib.h>
#include "../../platform.h"

void input_bind_pin(int pin, GBE_Key key) {
    (void)pin; (void)key;
}

void input_bind_axis(int pin, GBE_Key low, GBE_Key high) {
    (void)pin; (void)low; (void)high;
}

bool input_key_down(GBE_Key key) {
    return IsKeyDown(key);
}

bool input_key_pressed(GBE_Key key) {
    return IsKeyPressed(key);
}
