#pragma once

#include <stddef.h>
#include <stdint.h>

#include <esp_err.h>
#include <esp_lcd_panel_dev.h>
#include <esp_lcd_types.h>

#ifdef __cplusplus
extern "C" {
#endif

struct st7735s_init_cmd {
    uint8_t cmd;
    const void* data;
    size_t data_bytes;
    unsigned int delay_ms; /* delay after the command */
};

/*
 * Optional, passed via esp_lcd_panel_dev_config_t.vendor_config.
 * Replaces the driver's default power/frame-rate/gamma init sequence.
 * MADCTL and COLMOD are always sent afterwards from the dev config.
 */
struct st7735s_vendor_config {
    const struct st7735s_init_cmd* init_cmds;
    size_t init_cmds_size;
};

/**
 * Create an esp_lcd panel for the ST7735S controller.
 *
 * Supported bits_per_pixel: 12 (RGB444), 16 (RGB565), 18 (RGB666, sent as 24).
 * Only big-endian color data is supported (the controller has no RAMCTRL).
 *
 * @return ESP_OK, ESP_ERR_INVALID_ARG, ESP_ERR_NOT_SUPPORTED or ESP_ERR_NO_MEM
 */
esp_err_t esp_lcd_new_panel_st7735s(
    esp_lcd_panel_io_handle_t io, const esp_lcd_panel_dev_config_t* config,
    esp_lcd_panel_handle_t* ret_panel
);

#ifdef __cplusplus
}
#endif
