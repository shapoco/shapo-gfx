# The M5Stack front end of grassland3d: the frame loop on two cores, the
# touch input and the panel output (PPA + MIPI-DSI on the CoreP4X).
if(NOT IDF_TARGET STREQUAL "esp32p4")
    message(FATAL_ERROR "m5grassland3d has a panel output for the ESP32-P4 (PPA) only")
endif()

idf_component_register(
    SRCS "runner.cpp" "panel_ppa.cpp"
    INCLUDE_DIRS "."
    REQUIRES grassland3d m5unified m5gfx esp_timer esp_driver_ppa esp_mm
)

target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra)
