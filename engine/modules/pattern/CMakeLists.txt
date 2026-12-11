set(TARGET_NAME nexus-pattern)
set(NXS_PATTERN_PUBLIC_HEADER_DIR ${CMAKE_CURRENT_SOURCE_DIR}/include)

file(GLOB_RECURSE NXS_PATTERN_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp
)

# A collection of design pattern code
add_library(${TARGET_NAME} SHARED ${NXS_PATTERN_SOURCES})

target_compile_definitions(${TARGET_NAME} PRIVATE NXS_EXPORTS)

target_include_directories(${TARGET_NAME}
    PUBLIC ${NXS_PATTERN_PUBLIC_HEADER_DIR}
)

target_link_libraries(${TARGET_NAME}
    PUBLIC  nexus-config
    PRIVATE nexus-debug
    PRIVATE nexus-container
)
