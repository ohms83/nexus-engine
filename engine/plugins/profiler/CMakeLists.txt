if(NOT TARGET nexus-profiler)
    message(FATAL_ERROR "nexus-profiler requires the TracyClient target from engine/3rdparty")
endif()