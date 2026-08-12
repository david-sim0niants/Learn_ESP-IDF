idf_component_register(
    SRCS "sonar.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES esp_driver_gpio esp_driver_dac esp_timer common
)
