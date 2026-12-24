#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_vendor.h"
#include "platform.h"

// ST7789 del T-Display, in orizzontale
#define PIN_MOSI 19
#define PIN_CLK  18
#define PIN_CS   5
#define PIN_DC   16
#define PIN_RST  23
#define PIN_BL   4
#define LCD_W 240
#define LCD_H 135
#define LCD_X_OFF 40
#define LCD_Y_OFF 53
#define BORDER_W ((LCD_W - GBE_SCREEN_W) / 2)

static gbe_pixel_t framebuffer[LCD_H][GBE_SCREEN_W];
static esp_lcd_panel_handle_t panel;
static SemaphoreHandle_t transfer_done;

static bool on_transfer_done(esp_lcd_panel_io_handle_t io, esp_lcd_panel_io_event_data_t *event, void *ctx) {
    (void)io; (void)event; (void)ctx;
    BaseType_t woken = pdFALSE;
    xSemaphoreGiveFromISR(transfer_done, &woken);
    return woken;
}

// Avvia l'invio del framebuffer e ritorna subito: il DMA lavora durante l'emulazione
static void present(int x, int w) {
    ESP_ERROR_CHECK(esp_lcd_panel_draw_bitmap(panel, x, 0, x + w, LCD_H, framebuffer));
}

// Dove disegnare la riga y. 144 righe in 135: ne scarta una ogni 16
static gbe_pixel_t *line_target(int y) {
    static gbe_pixel_t discarded[GBE_SCREEN_W];
    int row = (y * LCD_H + GBE_SCREEN_H - 1) / GBE_SCREEN_H;
    return row * GBE_SCREEN_H / LCD_H == y ? framebuffer[row] : discarded;
}

// Core 0: CPU, timer e audio. Core 1: disegno delle righe
static void start_line(GBE_System *gb) {
    atomic_store_explicit(&gb->ppu.drawing, true, memory_order_release);
}

static void draw_task(void *arg) {
    GBE_System *gb = arg;
    while (true) {
        // Attesa attiva: una riga dura al massimo ~109 us, troppo poco per bloccare e svegliare un task
        while (!atomic_load_explicit(&gb->ppu.drawing, memory_order_acquire)) {}
        gbe_draw_line(gb, line_target(gb->mem.io[GBE_PPU_LY]));
        atomic_store_explicit(&gb->ppu.drawing, false, memory_order_release);
    }
}

static void lcd_init(void) {
    transfer_done = xSemaphoreCreateBinary();

    spi_bus_config_t bus = {
        .mosi_io_num = PIN_MOSI,
        .miso_io_num = -1,
        .sclk_io_num = PIN_CLK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = sizeof(framebuffer),
    };
    ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO));

    esp_lcd_panel_io_spi_config_t io_config = {
        .cs_gpio_num = PIN_CS,
        .dc_gpio_num = PIN_DC,
        .pclk_hz = 80 * 1000 * 1000,
        .trans_queue_depth = 1,
        .on_color_trans_done = on_transfer_done,
        .lcd_cmd_bits = 8,
        .lcd_param_bits = 8,
    };
    esp_lcd_panel_io_handle_t io;
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi(SPI2_HOST, &io_config, &io));

    esp_lcd_panel_dev_config_t panel_config = {
        .reset_gpio_num = PIN_RST,
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB,
        .bits_per_pixel = 16,
    };
    ESP_ERROR_CHECK(esp_lcd_new_panel_st7789(io, &panel_config, &panel));
    ESP_ERROR_CHECK(esp_lcd_panel_reset(panel));
    ESP_ERROR_CHECK(esp_lcd_panel_init(panel));
    ESP_ERROR_CHECK(esp_lcd_panel_mirror(panel, true, false));
    ESP_ERROR_CHECK(esp_lcd_panel_swap_xy(panel, true));
    ESP_ERROR_CHECK(esp_lcd_panel_set_gap(panel, LCD_X_OFF, LCD_Y_OFF));
    ESP_ERROR_CHECK(esp_lcd_panel_invert_color(panel, true));

    // Il framebuffer e' ancora nero: cancella tutto il pannello, bordi compresi
    present(0, LCD_W / 2);
    xSemaphoreTake(transfer_done, portMAX_DELAY);
    present(LCD_W / 2, LCD_W / 2);

    ESP_ERROR_CHECK(esp_lcd_panel_disp_on_off(panel, true));
    ESP_ERROR_CHECK(gpio_set_direction(PIN_BL, GPIO_MODE_OUTPUT));
    ESP_ERROR_CHECK(gpio_set_level(PIN_BL, 1));
}

void render_init(GBE_System *gb) {
    lcd_init();
    gb->ppu.start_line = start_line;
    xTaskCreatePinnedToCore(draw_task, "draw", 4096, gb, 5, NULL, 1);
}

bool render_should_close(void) {
    return false;
}

// Le righe sono gia' state disegnate nel framebuffer da draw_task
void render_frame(void) {
    xSemaphoreTake(transfer_done, portMAX_DELAY);
    present(BORDER_W, GBE_SCREEN_W);
}

void render_end_loop(void) {
    vTaskDelay(1); // lascia girare l'idle task (watchdog) anche se siamo in ritardo
    // Il prossimo frame non deve sovrascrivere le righe che il DMA sta ancora inviando
    xSemaphoreTake(transfer_done, portMAX_DELAY);
    xSemaphoreGive(transfer_done);
}
