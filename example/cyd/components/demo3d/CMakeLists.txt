# The demo3d demo (example/common/demo3d/, shared with the WASM and RP2350
# builds) as an ESP-IDF component.
set(DEMO3D_COMMON ${CMAKE_CURRENT_LIST_DIR}/../../../common/demo3d)

# ShapoGFX is a component named after its directory: "shapo-gfx", unless the
# repository was cloned under another name
get_filename_component(SHAPOGFX_COMPONENT "${CMAKE_CURRENT_LIST_DIR}/../../../.." ABSOLUTE)
get_filename_component(SHAPOGFX_COMPONENT "${SHAPOGFX_COMPONENT}" NAME)

# (the linker fragment names ShapoGFX's archive)
configure_file(${CMAKE_CURRENT_LIST_DIR}/linker.lf.in ${CMAKE_CURRENT_BINARY_DIR}/linker.lf @ONLY)

file(GLOB DEMO3D_SRCS "${DEMO3D_COMMON}/*.cpp")
idf_component_register(
    SRCS ${DEMO3D_SRCS}
    INCLUDE_DIRS "${DEMO3D_COMMON}"
    REQUIRES ${SHAPOGFX_COMPONENT}
    LDFRAGMENTS "${CMAKE_CURRENT_BINARY_DIR}/linker.lf"
)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra)
