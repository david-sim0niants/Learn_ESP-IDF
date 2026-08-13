#include <esp_wifi.h>
#include <nvs_flash.h>

static void csi_rx_callback(void *ctx, wifi_csi_info_t *data)
{
    printf("CSI length: %d\n", data->len);

    for (int i = 0; i < data->len; i++) {
        printf("%d ", data->buf[i]);
    }

    printf("\n");
}

int print_csi(void)
{
    nvs_flash_init();

    esp_netif_init();
    esp_event_loop_create_default();

    esp_netif_create_default_wifi_sta();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_start());

    wifi_csi_config_t csi_config = {
        .lltf_en = true,
        .htltf_en = true,
        .stbc_htltf2_en = true,
        .ltf_merge_en = true,
        .channel_filter_en = false,
        .manu_scale = false,
        .shift = false,
    };

    ESP_ERROR_CHECK(esp_wifi_set_csi_rx_cb(&csi_rx_callback, NULL));
    ESP_ERROR_CHECK(esp_wifi_set_csi_config(&csi_config));

    ESP_ERROR_CHECK(esp_wifi_set_promiscuous(true));
    ESP_ERROR_CHECK(esp_wifi_set_csi(true));

    while (1) {
        vTaskDelay(1000 / portTICK_PERIOD_MS);
    }

    return 0;
}
