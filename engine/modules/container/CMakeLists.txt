set(TARGET_NAME nexus-container)
set(NXS_CONTAINER_PUBLIC_HEADER_DIR ${CMAKE_CURRENT_SOURCE_DIR}/include)

add_library(${TARGET_NAME} INTERFACE)

target_include_directories(${TARGET_NAME}
    INTERFACE ${NXS_CONTAINER_PUBLIC_HEADER_DIR}
)

# Expose mimalloc include directories for headers that include mimalloc.h
# This is needed because nexus-container/Array.h includes "mimalloc.h"
# and modules that link to nexus-container need access to the mimalloc headers
get_target_property(MIMALLOC_INCLUDE_DIR mimalloc INTERFACE_INCLUDE_DIRECTORIES)
if(MIMALLOC_INCLUDE_DIR)
    # Add to nexus-container's interface includes
    target_include_directories(${TARGET_NAME} INTERFACE ${MIMALLOC_INCLUDE_DIR})
endif()

target_link_libraries(${TARGET_NAME}
    INTERFACE nexus-config
    INTERFACE mimalloc
)
