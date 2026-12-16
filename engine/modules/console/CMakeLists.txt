set(TARGET_NAME nexus-console)
set(NXS_CONSOLE_PUBLIC_HEADER_DIR ${CMAKE_CURRENT_SOURCE_DIR}/include)

file(GLOB_RECURSE NXS_CONSOLE_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp
)

add_library(${TARGET_NAME} SHARED ${NXS_CONSOLE_SOURCES})

target_compile_definitions(${TARGET_NAME} PRIVATE NXS_EXPORTS)

target_include_directories(${TARGET_NAME}
    PUBLIC ${NXS_CONSOLE_PUBLIC_HEADER_DIR}
)

target_link_libraries(${TARGET_NAME}
    PRIVATE nexus-core
    PRIVATE nexus-debug
    PRIVATE nexus-serialize

    PUBLIC nexus-config
    PUBLIC nexus-container
)
