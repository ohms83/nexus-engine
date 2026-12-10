include(script/CMakeLists.txt)
include(utils/CMakeLists.txt)

set(EDITOR_SOURCES
    NexusEditor.cpp
    NexusEditor.h
)

add_executable(nexus-editor
    ${EDITOR_SOURCES}
    ${EDITOR_SCRIPT_SOURCES}
    ${EDITOR_UTILS_SOURCES})

get_filename_component(NXS_PROJECT_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)

set(NXS_TOOLS_DIR "${NXS_PROJECT_ROOT}/tools")
set(NXS_TRACY_DIR "${NXS_TOOLS_DIR}/tracy")
set(NXS_TRACY_PROFILE_OUTPUT_DIR "${NXS_TRACY_DIR}/profiles")
set(NXS_TRACY_PROFILER "${NXS_TRACY_DIR}/tracy-profiler.exe")
set(NXS_TRACY_CAPTURE "${NXS_TRACY_DIR}/tracy-capture.exe")

target_compile_definitions(nexus-editor PRIVATE
    NXS_TOOLS_DIR="${NXS_PROJECT_ROOT}/tools"
    NXS_TRACY_DIR="${NXS_TRACY_DIR}"
    NXS_TRACY_PROFILE_OUTPUT_DIR="${NXS_TRACY_PROFILE_OUTPUT_DIR}"
    NXS_TRACY_PROFILER="${NXS_TRACY_PROFILER}"
    NXS_TRACY_CAPTURE="${NXS_TRACY_CAPTURE}"
)

target_link_libraries(nexus-editor nexus-engine)
add_dependencies(nexus-editor nexus-rhi-opengl)