idf_component_register(
    SRCS "app_main.cpp" "../core/audio.cpp" "../core/synthetic.cpp"
         "../core/settings.cpp" "../core/renderer.cpp" "../core/visualizer.cpp"
         "../core/spectrum.cpp" "../core/radial.cpp" "../core/kaleidoscope.cpp"
         "../core/aurora.cpp" "../core/morphing.cpp"
    PRIV_INCLUDE_DIRS "../core"
    PRIV_REQUIRES board esp_timer
)
target_compile_features(${COMPONENT_LIB} PRIVATE cxx_std_17)
