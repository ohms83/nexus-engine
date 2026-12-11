# Build mimalloc as a static allocator for engine consumers.
FetchContent_Declare(
  mimalloc
  GIT_REPOSITORY https://github.com/microsoft/mimalloc.git
  GIT_TAG        v3.5.1
  GIT_SHALLOW    TRUE
)
set(MI_BUILD_SHARED ON CACHE BOOL "Build mimalloc as a shared library" FORCE)
set(MI_BUILD_STATIC OFF CACHE BOOL "Build mimalloc as a static library" FORCE)
set(MI_BUILD_OBJECT OFF CACHE BOOL "Build mimalloc as an object library" FORCE)
set(MI_BUILD_TESTS OFF CACHE BOOL "Build mimalloc tests" FORCE)
set(MI_OVERRIDE OFF CACHE BOOL "Override the standard C malloc interface" FORCE)
set(MI_WIN_REDIRECT OFF CACHE BOOL "Disable Windows malloc redirection DLL" FORCE)
if(MINGW AND MI_BUILD_SHARED)
  set(MI_WIN_INIT "TLS_DLLMAIN" CACHE STRING "Use DllMain on MinGW shared builds to avoid duplicate init" FORCE)
endif()
set(MI_DEBUG OFF CACHE STRING "Disable mimalloc debug checks to avoid MSVC #warning incompatibility" FORCE)
set(MI_USE_CXX OFF CACHE STRING "Build mimalloc as plain C instead of C++" FORCE)
FetchContent_MakeAvailable(mimalloc)