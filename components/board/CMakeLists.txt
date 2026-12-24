idf_component_register(
    SRCS "crowpanel.cpp" "mic_pdm.cpp" "mic_v2.cpp"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES esp_driver_gpio esp_driver_i2c esp_driver_i2s esp_driver_ledc
                  esp_lcd esp_hw_support esp_psram
)
target_compile_features(${COMPONENT_LIB} PRIVATE cxx_std_17)
