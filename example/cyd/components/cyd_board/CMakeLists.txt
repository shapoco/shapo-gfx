# The board: panel, touch and their calibration, kept in NVS. Depends on
# ShapoGFX (the calibration screen) only.
get_filename_component(SHAPOGFX_COMPONENT "${CMAKE_CURRENT_LIST_DIR}/../../../.." ABSOLUTE)
get_filename_component(SHAPOGFX_COMPONENT "${SHAPOGFX_COMPONENT}" NAME)

idf_component_register(
    SRCS "cyd_board.cpp" "panel_spi.cpp" "touch_xpt2046.cpp" "touch_calib.cpp"
    INCLUDE_DIRS "."
    REQUIRES ${SHAPOGFX_COMPONENT} esp_driver_spi esp_driver_gpio esp_timer nvs_flash
)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra)

# idf.py -DCYD_LCD_HZ=80000000 build: the SPI clock of the panel
if(DEFINED CYD_LCD_HZ)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE CYD_LCD_HZ=${CYD_LCD_HZ})
endif()
