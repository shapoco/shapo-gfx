idf_component_register(SRCS "app_main.cpp" REQUIRES cyd_board shader3d esp_timer)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra)
