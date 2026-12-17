#include <string.h>

#include <driver/gpio.h>
#include <driver/spi_master.h>
#include <esp_heap_caps.h>
#include <esp_lcd_io_spi.h>
#include <esp_lcd_panel_io.h>
#include <esp_lcd_panel_ops.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

// #include "sonar.h"
#include "wifi_ap.h"
#include "st7735s-driver.h"

#define LCD_HOST SPI3_HOST
#define LCD_PCLK_HZ (20 * 1000 * 1000)
#define LCD_PIN_SDA GPIO_NUM_13
#define LCD_PIN_SCL GPIO_NUM_14
#define LCD_PIN_RST GPIO_NUM_26
#define LCD_PIN_CS GPIO_NUM_32
#define LCD_PIN_DC GPIO_NUM_25
#define LCD_WIDTH 128
#define LCD_HEIGHT 160

static void lcd_bus_init(void)
{
    spi_bus_config_t bus_config = {
        .miso_io_num = -1,
        .mosi_io_num = LCD_PIN_SDA,
        .sclk_io_num = LCD_PIN_SCL,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = LCD_WIDTH * LCD_HEIGHT * 2,
    };

    ESP_ERROR_CHECK(spi_bus_initialize(LCD_HOST, &bus_config, SPI_DMA_CH_AUTO));
}

static esp_lcd_panel_io_handle_t lcd_io_init(void)
{
    esp_lcd_panel_io_spi_config_t io_config = {
        .cs_gpio_num = LCD_PIN_CS,
        .dc_gpio_num = LCD_PIN_DC,
        .spi_mode = 0,
        .pclk_hz = LCD_PCLK_HZ,
        .trans_queue_depth = 10,
        .lcd_cmd_bits = 8,
        .lcd_param_bits = 8,
    };
    esp_lcd_panel_io_handle_t io;

    ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi(
        (esp_lcd_spi_bus_handle_t)LCD_HOST, &io_config, &io
    ));
    return io;
}

static esp_lcd_panel_handle_t lcd_panel_create(esp_lcd_panel_io_handle_t io)
{
    esp_lcd_panel_dev_config_t panel_config = {
        .reset_gpio_num = LCD_PIN_RST,
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB,
        .bits_per_pixel = 16,
    };
    esp_lcd_panel_handle_t panel;

    ESP_ERROR_CHECK(esp_lcd_new_panel_st7735s(io, &panel_config, &panel));
    return panel;
}

static void lcd_panel_power_up(esp_lcd_panel_handle_t panel)
{
    ESP_ERROR_CHECK(esp_lcd_panel_reset(panel));
    ESP_ERROR_CHECK(esp_lcd_panel_init(panel));
    ESP_ERROR_CHECK(esp_lcd_panel_disp_on_off(panel, true));
}

static esp_lcd_panel_handle_t lcd_init(esp_lcd_panel_io_handle_t* ret_io)
{
    esp_lcd_panel_handle_t panel;

    lcd_bus_init();
    *ret_io = lcd_io_init();
    panel = lcd_panel_create(*ret_io);
    lcd_panel_power_up(panel);
    return panel;
}

static void lcd_deinit(esp_lcd_panel_handle_t panel, esp_lcd_panel_io_handle_t io)
{
    esp_lcd_panel_del(panel);
    esp_lcd_panel_io_del(io);
    spi_bus_free(LCD_HOST);
}

#define SQUARE_SIZE 30

/*
 * esp_lcd queues color transfers and returns before DMA is done, so the
 * buffer must outlive the call: allocate once and keep it.
 */
static void lcd_draw_square(esp_lcd_panel_handle_t panel)
{
    static uint16_t* buf;

    if (! buf) {
        buf = heap_caps_malloc(
            SQUARE_SIZE * SQUARE_SIZE * sizeof(*buf), MALLOC_CAP_DMA
        );
        assert(buf);
        for (int i = 0; i < SQUARE_SIZE * SQUARE_SIZE; ++i)
            buf[i] = 0x1f00; /* blue (0x001f) in big-endian */
    }

    ESP_ERROR_CHECK(esp_lcd_panel_draw_bitmap(
        panel, 1, 1, 1 + SQUARE_SIZE, 1 + SQUARE_SIZE, buf
    ));
}

void app_main(void)
{
    wifi_ap_config_t ap_config;
    memset(&ap_config, 0, sizeof(ap_config));

    // const char ssid[] = "Sonar Control AP";
    // const char password[] = "ultrasonic";
    //
    // memcpy(ap_config.ssid, ssid, sizeof(ssid));;
    // memcpy(ap_config.password, password, sizeof(password));;
    // ap_config.ssid_len = 0;
    // ap_config.channel = 0;
    // ap_config.authmode = WIFI_AUTH_WPA2_PSK;
    // ap_config.ssid_hidden = 0;
    // ap_config.max_connection = 16;
    // ap_config.beacon_interval = 100;
    //
    // start_wifi_ap(&ap_config);

    esp_lcd_panel_io_handle_t lcd_io;
    esp_lcd_panel_handle_t lcd = lcd_init(&lcd_io);

    while (true) {
        lcd_draw_square(lcd);
        vTaskDelay(pdMS_TO_TICKS(2000));
    }

    lcd_deinit(lcd, lcd_io);

    // gpio_install_isr_service(0);
    // sonar_main();
    // gpio_uninstall_isr_service();

    // stop_wifi_ap();
}
