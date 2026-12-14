idf_component_register(
    SRCS "bt_sink.c"
    INCLUDE_DIRS "include"
    REQUIRES bt nvs_flash freertos audio_out board_pins driver
)
