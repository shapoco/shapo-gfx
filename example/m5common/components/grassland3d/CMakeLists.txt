# The grassland3d scene (example/common/grassland3d/, shared with the WASM
# build) as an ESP-IDF component.
set(GRASSLAND3D_COMMON ${CMAKE_CURRENT_LIST_DIR}/../../../common/grassland3d)

# ShapoGFX is a component named after its directory: "shapo-gfx", unless the
# repository was cloned under another name
get_filename_component(SHAPOGFX_COMPONENT
    "${CMAKE_CURRENT_LIST_DIR}/../../../.." ABSOLUTE)
get_filename_component(SHAPOGFX_COMPONENT "${SHAPOGFX_COMPONENT}" NAME)

file(GLOB GRASSLAND3D_SRCS "${GRASSLAND3D_COMMON}/*.cpp")

idf_component_register(
    SRCS ${GRASSLAND3D_SRCS}
    INCLUDE_DIRS "${GRASSLAND3D_COMMON}"
    REQUIRES ${SHAPOGFX_COMPONENT}
)

target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra)

# Without these, fmax() and fmin() are library calls on the Xtensa cores, as
# they have to return the number where one argument is a NaN. The scene makes
# no NaNs. Divisions are calls as well, so those by constants are to become
# multiplications.
if(CONFIG_IDF_TARGET_ARCH_XTENSA)
    target_compile_options(${COMPONENT_LIB} PRIVATE
        -fno-math-errno -ffinite-math-only -fno-signed-zeros
        -freciprocal-math)
endif()

# The ESP32-S3 draws 320x240 pixels: a coarser terrain for it (PUBLIC, as it
# sizes the classes). Its code comes from flash through a cache of 32 KB that
# the two cores share, so the shader of the grass and the scanline loop of the
# renderer go to internal RAM.
if(IDF_TARGET STREQUAL "esp32s3")
    target_compile_definitions(${COMPONENT_LIB} PUBLIC GRASSLAND3D_TERRAIN_CELLS=8)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE
        "GRASSLAND3D_HOT_ATTR=__attribute__((section(\".iram1.grassland3d\")))")
    idf_component_get_property(SHAPOGFX_LIB ${SHAPOGFX_COMPONENT} COMPONENT_LIB)
    target_compile_definitions(${SHAPOGFX_LIB} PRIVATE
        "SHAPOGFX3D_HOT_ATTR=__attribute__((section(\".iram1.gfx3d\")))")
endif()
