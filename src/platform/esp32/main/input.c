#include "driver/gpio.h"
#include "esp_adc/adc_oneshot.h"
#include "platform.h"

#define AXIS_LOW  1024
#define AXIS_HIGH 3072

// Cosa preme ogni tasto. Zero, cioe' GBE_KEY_NULL, se non collegato
static GBE_Key pins[GPIO_NUM_MAX];
static struct { GBE_Key low, high; } axes[SOC_ADC_MAX_CHANNEL_NUM];
static adc_oneshot_unit_handle_t adc;

void input_bind_pin(int pin, GBE_Key key) {
    ESP_ERROR_CHECK(gpio_set_direction(pin, GPIO_MODE_INPUT));
    ESP_ERROR_CHECK(gpio_set_pull_mode(pin, GPIO_PULLUP_ONLY));
    pins[pin] = key;
}

void input_bind_axis(int pin, GBE_Key low, GBE_Key high) {
    adc_unit_t unit;
    adc_channel_t channel;
    ESP_ERROR_CHECK(adc_oneshot_io_to_channel(pin, &unit, &channel));
    assert(unit == ADC_UNIT_1);

    adc_oneshot_unit_init_cfg_t unit_config = { .unit_id = ADC_UNIT_1 };
    adc_oneshot_chan_cfg_t channel_config = { .atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_12 };
    if (!adc) ESP_ERROR_CHECK(adc_oneshot_new_unit(&unit_config, &adc));
    ESP_ERROR_CHECK(adc_oneshot_config_channel(adc, channel, &channel_config));
    axes[channel].low = low;
    axes[channel].high = high;
}

static int read_axis(adc_channel_t channel) {
    int value;
    ESP_ERROR_CHECK(adc_oneshot_read(adc, channel, &value));
    return value;
}

bool input_key_down(GBE_Key key) {
    for (int pin = 0; pin < GPIO_NUM_MAX; pin++) {
        if (pins[pin] == key && !gpio_get_level(pin)) return true;
    }
    for (int channel = 0; channel < SOC_ADC_MAX_CHANNEL_NUM; channel++) {
        if (axes[channel].low == key && read_axis(channel) < AXIS_LOW) return true;
        if (axes[channel].high == key && read_axis(channel) > AXIS_HIGH) return true;
    }
    return false;
}

bool input_key_pressed(GBE_Key key) {
    static bool was_down[GBE_KEY_COUNT];
    bool down = input_key_down(key);
    bool pressed = down && !was_down[key];
    was_down[key] = down;
    return pressed;
}
