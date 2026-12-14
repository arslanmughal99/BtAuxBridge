idf_component_register(
    SRCS "audio_out.c" "audio_out_i2s.c" "audio_out_dac.c"
    INCLUDE_DIRS "include"
    REQUIRES driver freertos board_pins
)
