#include "st7735s-driver.h"

#include <stdlib.h>
#include <sys/cdefs.h>

#include <driver/gpio.h>
#include <esp_check.h>
#include <esp_lcd_panel_commands.h>
#include <esp_lcd_panel_interface.h>
#include <esp_lcd_panel_io.h>
#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#define container_of(ptr, type, member) __containerof(ptr, type, member)

/* Datasheet: wait 120 ms after reset / sleep-out before the next command. */
#define RESET_DELAY_MS 120
#define SLPOUT_DELAY_MS 120

#define CMD_FRMCTR1 0xb1 /* frame rate, normal mode */
#define CMD_FRMCTR2 0xb2 /* frame rate, idle mode */
#define CMD_FRMCTR3 0xb3 /* frame rate, partial mode */
#define CMD_INVCTR 0xb4  /* display inversion control */
#define CMD_PWCTR1 0xc0
#define CMD_PWCTR2 0xc1
#define CMD_PWCTR3 0xc2
#define CMD_PWCTR4 0xc3
#define CMD_PWCTR5 0xc4
#define CMD_VMCTR1 0xc5  /* VCOM */
#define CMD_GMCTRP1 0xe0 /* positive gamma */
#define CMD_GMCTRN1 0xe1 /* negative gamma */

#define INIT_CMD(c, ...)                                                       \
    {                                                                          \
        .cmd = (c),                                                            \
        .data = (const uint8_t[]){ __VA_ARGS__ },                              \
        .data_bytes = sizeof((const uint8_t[]){ __VA_ARGS__ }),                \
    }

/* Sitronix reference init sequence for the ST7735S. */
static const struct st7735s_init_cmd default_init_cmds[] = {
    INIT_CMD(CMD_FRMCTR1, 0x05, 0x3c, 0x3c),
    INIT_CMD(CMD_FRMCTR2, 0x05, 0x3c, 0x3c),
    INIT_CMD(CMD_FRMCTR3, 0x05, 0x3c, 0x3c, 0x05, 0x3c, 0x3c),
    INIT_CMD(CMD_INVCTR, 0x03),
    INIT_CMD(CMD_PWCTR1, 0x28, 0x08, 0x04),
    INIT_CMD(CMD_PWCTR2, 0xc0),
    INIT_CMD(CMD_PWCTR3, 0x0d, 0x00),
    INIT_CMD(CMD_PWCTR4, 0x8d, 0x2a),
    INIT_CMD(CMD_PWCTR5, 0x8d, 0xee),
    INIT_CMD(CMD_VMCTR1, 0x1a),
    INIT_CMD(
        CMD_GMCTRP1, 0x04, 0x22, 0x07, 0x0a, 0x2e, 0x30, 0x25, 0x2a, 0x28, 0x26,
        0x2e, 0x3a, 0x00, 0x01, 0x03, 0x13
    ),
    INIT_CMD(
        CMD_GMCTRN1, 0x04, 0x16, 0x06, 0x0d, 0x2d, 0x26, 0x23, 0x27, 0x27, 0x25,
        0x2d, 0x3b, 0x00, 0x01, 0x04, 0x13
    ),
};

static const char* TAG = "st7735s";

struct st7735s {
    esp_lcd_panel_t base;
    esp_lcd_panel_io_handle_t io;
    const struct st7735s_init_cmd* init_cmds;
    size_t init_cmds_size;
    gpio_num_t reset_gpio;
    bool reset_level;
    int x_gap;
    int y_gap;
    uint8_t bits_per_pixel; /* bits per pixel in the framebuffer */
    uint8_t madctl;
    uint8_t colmod;
};

static inline struct st7735s* to_st7735s(esp_lcd_panel_t* panel)
{
    return container_of(panel, struct st7735s, base);
}

static esp_err_t tx_cmd(struct st7735s* lcd, int cmd)
{
    return esp_lcd_panel_io_tx_param(lcd->io, cmd, NULL, 0);
}

static esp_err_t tx_cmd_u8(struct st7735s* lcd, int cmd, uint8_t val)
{
    return esp_lcd_panel_io_tx_param(lcd->io, cmd, &val, 1);
}

static esp_err_t tx_addr_set(struct st7735s* lcd, int cmd, int start, int end)
{
    uint8_t data[] = { start >> 8, start & 0xff, end >> 8, end & 0xff };

    return esp_lcd_panel_io_tx_param(lcd->io, cmd, data, sizeof(data));
}

static esp_err_t st7735s_del(esp_lcd_panel_t* panel)
{
    struct st7735s* lcd = to_st7735s(panel);

    if (lcd->reset_gpio >= 0)
        gpio_reset_pin(lcd->reset_gpio);
    free(lcd);
    return ESP_OK;
}

static esp_err_t st7735s_reset(esp_lcd_panel_t* panel)
{
    struct st7735s* lcd = to_st7735s(panel);

    if (lcd->reset_gpio >= 0) {
        gpio_set_level(lcd->reset_gpio, lcd->reset_level);
        vTaskDelay(pdMS_TO_TICKS(10));
        gpio_set_level(lcd->reset_gpio, ! lcd->reset_level);
    } else {
        ESP_RETURN_ON_ERROR(tx_cmd(lcd, LCD_CMD_SWRESET), TAG, "SWRESET");
    }
    vTaskDelay(pdMS_TO_TICKS(RESET_DELAY_MS));
    return ESP_OK;
}

static esp_err_t run_init_cmds(struct st7735s* lcd)
{
    for (size_t i = 0; i < lcd->init_cmds_size; ++i) {
        const struct st7735s_init_cmd* c = &lcd->init_cmds[i];

        ESP_RETURN_ON_ERROR(
            esp_lcd_panel_io_tx_param(lcd->io, c->cmd, c->data, c->data_bytes),
            TAG, "init cmd 0x%02x", c->cmd
        );
        if (c->delay_ms)
            vTaskDelay(pdMS_TO_TICKS(c->delay_ms));
    }
    return ESP_OK;
}

static esp_err_t st7735s_init(esp_lcd_panel_t* panel)
{
    struct st7735s* lcd = to_st7735s(panel);

    ESP_RETURN_ON_ERROR(tx_cmd(lcd, LCD_CMD_SLPOUT), TAG, "SLPOUT");
    vTaskDelay(pdMS_TO_TICKS(SLPOUT_DELAY_MS));
    ESP_RETURN_ON_ERROR(run_init_cmds(lcd), TAG, "init cmds");
    ESP_RETURN_ON_ERROR(
        tx_cmd_u8(lcd, LCD_CMD_MADCTL, lcd->madctl), TAG, "MADCTL"
    );
    ESP_RETURN_ON_ERROR(
        tx_cmd_u8(lcd, LCD_CMD_COLMOD, lcd->colmod), TAG, "COLMOD"
    );
    return ESP_OK;
}

static esp_err_t st7735s_draw_bitmap(
    esp_lcd_panel_t* panel, int x_start, int y_start, int x_end, int y_end,
    const void* color_data
)
{
    struct st7735s* lcd = to_st7735s(panel);
    size_t len;

    ESP_RETURN_ON_FALSE(
        x_start < x_end && y_start < y_end, ESP_ERR_INVALID_ARG, TAG,
        "invalid window"
    );

    x_start += lcd->x_gap;
    x_end += lcd->x_gap;
    y_start += lcd->y_gap;
    y_end += lcd->y_gap;

    ESP_RETURN_ON_ERROR(
        tx_addr_set(lcd, LCD_CMD_CASET, x_start, x_end - 1), TAG, "CASET"
    );
    ESP_RETURN_ON_ERROR(
        tx_addr_set(lcd, LCD_CMD_RASET, y_start, y_end - 1), TAG, "RASET"
    );

    len =
        (size_t)(x_end - x_start) * (y_end - y_start) * lcd->bits_per_pixel / 8;
    ESP_RETURN_ON_ERROR(
        esp_lcd_panel_io_tx_color(lcd->io, LCD_CMD_RAMWR, color_data, len), TAG,
        "RAMWR"
    );
    return ESP_OK;
}

static esp_err_t st7735s_invert_color(esp_lcd_panel_t* panel, bool invert)
{
    return tx_cmd(to_st7735s(panel), invert ? LCD_CMD_INVON : LCD_CMD_INVOFF);
}

static esp_err_t
st7735s_update_madctl(struct st7735s* lcd, uint8_t mask, bool set)
{
    if (set)
        lcd->madctl |= mask;
    else
        lcd->madctl &= ~mask;
    return tx_cmd_u8(lcd, LCD_CMD_MADCTL, lcd->madctl);
}

static esp_err_t
st7735s_mirror(esp_lcd_panel_t* panel, bool mirror_x, bool mirror_y)
{
    struct st7735s* lcd = to_st7735s(panel);

    lcd->madctl &= ~(LCD_CMD_MX_BIT | LCD_CMD_MY_BIT);
    if (mirror_x)
        lcd->madctl |= LCD_CMD_MX_BIT;
    if (mirror_y)
        lcd->madctl |= LCD_CMD_MY_BIT;
    return tx_cmd_u8(lcd, LCD_CMD_MADCTL, lcd->madctl);
}

static esp_err_t st7735s_swap_xy(esp_lcd_panel_t* panel, bool swap)
{
    return st7735s_update_madctl(to_st7735s(panel), LCD_CMD_MV_BIT, swap);
}

static esp_err_t st7735s_set_gap(esp_lcd_panel_t* panel, int x_gap, int y_gap)
{
    struct st7735s* lcd = to_st7735s(panel);

    lcd->x_gap = x_gap;
    lcd->y_gap = y_gap;
    return ESP_OK;
}

static esp_err_t st7735s_disp_on_off(esp_lcd_panel_t* panel, bool on)
{
    return tx_cmd(to_st7735s(panel), on ? LCD_CMD_DISPON : LCD_CMD_DISPOFF);
}

static esp_err_t st7735s_disp_sleep(esp_lcd_panel_t* panel, bool sleep)
{
    struct st7735s* lcd = to_st7735s(panel);

    ESP_RETURN_ON_ERROR(
        tx_cmd(lcd, sleep ? LCD_CMD_SLPIN : LCD_CMD_SLPOUT), TAG, "SLPIN/OUT"
    );
    vTaskDelay(pdMS_TO_TICKS(SLPOUT_DELAY_MS));
    return ESP_OK;
}

static esp_err_t
parse_rgb_order(const esp_lcd_panel_dev_config_t* config, uint8_t* madctl)
{
    switch (config->rgb_ele_order) {
        case LCD_RGB_ELEMENT_ORDER_RGB:
            *madctl = 0;
            return ESP_OK;
        case LCD_RGB_ELEMENT_ORDER_BGR:
            *madctl = LCD_CMD_BGR_BIT;
            return ESP_OK;
        default:
            ESP_LOGE(TAG, "unsupported RGB element order");
            return ESP_ERR_NOT_SUPPORTED;
    }
}

static esp_err_t parse_pixel_format(
    const esp_lcd_panel_dev_config_t* config, uint8_t* colmod,
    uint8_t* bits_per_pixel
)
{
    switch (config->bits_per_pixel) {
        case 12:
            *colmod = 0x03;
            *bits_per_pixel = 12;
            return ESP_OK;
        case 16:
            *colmod = 0x05;
            *bits_per_pixel = 16;
            return ESP_OK;
        case 18:
            /* each component occupies the high 6 bits of a byte */
            *colmod = 0x06;
            *bits_per_pixel = 24;
            return ESP_OK;
        default:
            ESP_LOGE(TAG, "unsupported bits per pixel");
            return ESP_ERR_NOT_SUPPORTED;
    }
}

static esp_err_t
parse_config(struct st7735s* lcd, const esp_lcd_panel_dev_config_t* config)
{
    ESP_RETURN_ON_FALSE(
        config->data_endian == LCD_RGB_DATA_ENDIAN_BIG, ESP_ERR_NOT_SUPPORTED,
        TAG, "only big-endian color data is supported"
    );
    ESP_RETURN_ON_ERROR(parse_rgb_order(config, &lcd->madctl), TAG, "config");
    ESP_RETURN_ON_ERROR(
        parse_pixel_format(config, &lcd->colmod, &lcd->bits_per_pixel), TAG,
        "config"
    );

    if (config->vendor_config) {
        const struct st7735s_vendor_config* vc = config->vendor_config;

        ESP_RETURN_ON_FALSE(
            vc->init_cmds || ! vc->init_cmds_size, ESP_ERR_INVALID_ARG, TAG,
            "init_cmds is NULL"
        );
        lcd->init_cmds = vc->init_cmds;
        lcd->init_cmds_size = vc->init_cmds_size;
    } else {
        lcd->init_cmds = default_init_cmds;
        lcd->init_cmds_size =
            sizeof(default_init_cmds) / sizeof(default_init_cmds[0]);
    }

    lcd->reset_gpio = config->reset_gpio_num;
    lcd->reset_level = config->flags.reset_active_high;
    return ESP_OK;
}

static esp_err_t setup_reset_gpio(gpio_num_t gpio)
{
    gpio_config_t io_conf = { .mode = GPIO_MODE_OUTPUT };

    if (gpio < 0)
        return ESP_OK;
    io_conf.pin_bit_mask = 1ULL << gpio;
    return gpio_config(&io_conf);
}

static void setup_ops(esp_lcd_panel_t* base)
{
    base->del = st7735s_del;
    base->reset = st7735s_reset;
    base->init = st7735s_init;
    base->draw_bitmap = st7735s_draw_bitmap;
    base->invert_color = st7735s_invert_color;
    base->mirror = st7735s_mirror;
    base->swap_xy = st7735s_swap_xy;
    base->set_gap = st7735s_set_gap;
    base->disp_on_off = st7735s_disp_on_off;
    base->disp_sleep = st7735s_disp_sleep;
}

esp_err_t esp_lcd_new_panel_st7735s(
    esp_lcd_panel_io_handle_t io, const esp_lcd_panel_dev_config_t* config,
    esp_lcd_panel_handle_t* ret_panel
)
{
    struct st7735s config_lcd = { 0 };
    struct st7735s* lcd;

    ESP_RETURN_ON_FALSE(
        io && config && ret_panel, ESP_ERR_INVALID_ARG, TAG, "invalid argument"
    );
    ESP_RETURN_ON_ERROR(parse_config(&config_lcd, config), TAG, "parse config");
    ESP_RETURN_ON_ERROR(
        setup_reset_gpio(config_lcd.reset_gpio), TAG, "reset gpio"
    );

    lcd = malloc(sizeof(*lcd));
    if (! lcd) {
        if (config_lcd.reset_gpio >= 0)
            gpio_reset_pin(config_lcd.reset_gpio);
        return ESP_ERR_NO_MEM;
    }

    *lcd = config_lcd;
    lcd->io = io;
    setup_ops(&lcd->base);

    *ret_panel = &lcd->base;
    return ESP_OK;
}
