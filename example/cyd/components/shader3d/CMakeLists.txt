# The shader3d demo (example/common/shader3d/, shared with the WASM build) as
# an ESP-IDF component.
set(SHADER3D_COMMON ${CMAKE_CURRENT_LIST_DIR}/../../../common/shader3d)

# ShapoGFX is a component named after its directory: "shapo-gfx", unless the
# repository was cloned under another name
get_filename_component(SHAPOGFX_COMPONENT "${CMAKE_CURRENT_LIST_DIR}/../../../.." ABSOLUTE)
get_filename_component(SHAPOGFX_COMPONENT "${SHAPOGFX_COMPONENT}" NAME)

file(GLOB SHADER3D_SRCS "${SHADER3D_COMMON}/*.cpp")
idf_component_register(
    SRCS ${SHADER3D_SRCS}
    INCLUDE_DIRS "${SHADER3D_COMMON}"
    REQUIRES ${SHAPOGFX_COMPONENT}
    LDFRAGMENTS "linker.lf"
)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra)
