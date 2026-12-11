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
