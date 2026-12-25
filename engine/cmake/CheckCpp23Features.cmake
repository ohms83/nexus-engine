include(CheckCXXSourceCompiles)
include(CMakePushCheckState)

cmake_push_check_state()
list(APPEND CMAKE_REQUIRED_INCLUDES
    "${ENGINE_INCLUDE_DIR}"
    "${ENGINE_MODULE_DIR}/container/include"
    "${MIMALLOC_SOURCE_DIR}/include"
)
check_cxx_source_compiles([=[
    #include "nexus/container/Array.h"
    #include <ranges>
    #include <string_view>
    #include <string>

    std::string join(const nxs::Array<std::string_view>& tokens, std::string_view delimiter) {
        auto joined_view = tokens | std::views::join_with(delimiter);
        return joined_view | std::ranges::to<std::string>();
    }

    std::size_t total_size(const nxs::Array<std::string>& tokens) {
        return std::ranges::fold_left(tokens, std::size_t{0}, [](std::size_t sum, const std::string& token) {
            return sum + token.size();
        });
    }

    int main() { return 0; }
]=] HAS_CPP23_STRING_JOIN_RANGES)
cmake_pop_check_state()

if (NOT HAS_CPP23_STRING_JOIN_RANGES)
    message(STATUS "C++23 string join ranges unavailable; using fallback")
    target_compile_definitions(nexus-config INTERFACE NXS_HAS_CPP23_STRING_JOIN_RANGES=0)
else ()
    target_compile_definitions(nexus-config INTERFACE NXS_HAS_CPP23_STRING_JOIN_RANGES=1)
endif()
