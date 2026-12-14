# The M5Stack front end of grassland3d: the frame loop on two cores, the
# touch input and the panel output (PPA + MIPI-DSI on the CoreP4X, SPI on the
# CoreS3).
if(IDF_TARGET STREQUAL "esp32p4")
    set(PANEL_SRC "panel_ppa.cpp")
    set(PANEL_REQUIRES esp_driver_ppa esp_mm)
else()
    set(PANEL_SRC "panel_spi.cpp")
    set(PANEL_REQUIRES "")
endif()

idf_component_register(
    SRCS "runner.cpp" "${PANEL_SRC}"
    INCLUDE_DIRS "."
    REQUIRES grassland3d m5unified m5gfx esp_timer ${PANEL_REQUIRES}
)

target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra)
