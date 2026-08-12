idf_component_register(
    SRCS "wifi_ap.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_wifi esp_netif
    PRIV_REQUIRES nvs_flash
)
