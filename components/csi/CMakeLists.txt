idf_component_register(
    SRCS "wifi_csi.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES esp_wifi esp_netif nvs_flash
)
