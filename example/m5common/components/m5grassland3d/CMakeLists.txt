# The M5Stack front end of grassland3d: the frame loop on two cores, the
# touch input and the panel output (PPA + MIPI-DSI on the CoreP4X).
# Every project under example/m5*/ sees this directory; one for another
# target (the CoreS3 demorig) must not fail on it, so there the component is
# registered empty and only a project that requires it fails.
if(NOT IDF_TARGET STREQUAL "esp32p4")
    idf_component_register()
    return()
endif()

idf_component_register(
    SRCS "runner.cpp" "panel_ppa.cpp"
    INCLUDE_DIRS "."
    REQUIRES grassland3d m5unified m5gfx esp_timer esp_driver_ppa esp_mm
)

target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra)
