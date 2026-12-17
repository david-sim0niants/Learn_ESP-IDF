#pragma once

#include <esp_err.h>
#include <esp_lcd_panel_dev.h>
#include <esp_lcd_types.h>

#ifdef __cplusplus
extern "C" {
#endif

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
