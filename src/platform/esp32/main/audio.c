#include "freertos/FreeRTOS.h"
#include "driver/i2s_std.h"
#include "platform.h"

// Amplificatore I2S, per esempio MAX98357A
#define PIN_BCLK GPIO_NUM_21
#define PIN_LRC  GPIO_NUM_22
#define PIN_DIN  GPIO_NUM_17

static i2s_chan_handle_t output;

void audio_init(void) {
    i2s_chan_config_t channel = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    channel.auto_clear = true; // silenzio se l'emulatore resta indietro
    ESP_ERROR_CHECK(i2s_new_channel(&channel, &output, NULL));

    i2s_std_config_t config = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(GBE_SAMPLE_RATE),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,
            .bclk = PIN_BCLK,
            .ws = PIN_LRC,
            .dout = PIN_DIN,
            .din = I2S_GPIO_UNUSED,
        },
    };
    ESP_ERROR_CHECK(i2s_channel_init_std_mode(output, &config));
    ESP_ERROR_CHECK(i2s_channel_enable(output));
}

void audio_write(const int16_t (*samples)[2], int count) {
    size_t written;
    ESP_ERROR_CHECK(i2s_channel_write(output, samples, count * sizeof(samples[0]), &written, portMAX_DELAY));
}
