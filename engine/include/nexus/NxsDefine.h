#pragma once

#include <memory>
#include <cstring>
#include <functional>
#include <cstdint>

#include "NxsDataType.h"

#ifdef _WIN32
    #ifdef NXS_EXPORTS
        #define NXS_API __declspec(dllexport)
    #else
        #define NXS_API __declspec(dllimport)
    #endif
    #define NXS_API_EXPORT __declspec(dllexport) 
#else
    // Linux and macOS (GCC / Clang)
    #ifdef NXS_EXPORTS
        #define NXS_API __attribute__((visibility("default")))
    #else
        #define NXS_API 
    #endif
    #define NXS_API_EXPORT __attribute__((visibility("default")))
#endif

#ifdef NXS_BUILD_DEBUG
constexpr char const* NXS_BUILD_CFG = "Debug";
#elif defined(NXS_BUILD_RELWITHDEBINFO)
constexpr char const* NXS_BUILD_CFG = "RelWithDebInfo";
#elif defined(NXS_BUILD_RELEASE)
constexpr char const* NXS_BUILD_CFG = "Release";
#else
constexpr char const* NXS_BUILD_CFG = "Unknown";
#endif

#if defined(_WIN32)
    #ifndef NXS_PLATFORM_WINDOWS
        #define NXS_PLATFORM_WINDOWS 1
    #endif
#endif

#define NODISCARD [[nodiscard]]
#define MAYBE_UNUSED [[maybe_unused]]

#define NXS_NAMESPACE namespace nxs
#define USING_NAMESPACE_NXS using namespace nxs

#define NXS_INHERIT(Parent) private: using Base = Parent;

//! A shorthand definition for static_cast<>
#define CAST static_cast
//! A shorthand definition for dynamic_cast<>
#define D_CAST dynamic_cast
//! A shorthand definition for const_cast<>
#define C_CAST const_cast
//! A shorthand definition for reinterpret_cast<>
#define R_CAST reinterpret_cast
#define PTR_CAST std::dynamic_pointer_cast

#define SHORT_CAST(x)   CAST<int16_t>(x)
#define INT_CAST(x)     CAST<int32_t>(x)
#define INT64_CAST(x)   CAST<int64_t>(x)
#define BYTE_CAST(x)    CAST<uint8_t>(x)
#define USHORT_CAST(x)  CAST<uint16_t>(x)
#define UINT_CAST(x)    CAST<uint32_t>(x)
#define UINT64_CAST(x)  CAST<uint64_t>(x)
#define FLOAT_CAST(x)   CAST<float>(x)
#define DOUBLE_CAST(x)  CAST<double>(x)
#define SIZE_CAST(x)    CAST<size_t>(x)

#define SINGLETON(Type) static Type& Instance() { static Type instance; return instance; }

#ifdef NXS_PLATFORM_WINDOWS
#define NXS_STRNCPY(dst, dstsize, src, count) strncpy_s(dst, dstsize, src, count)
#else
#define NXS_STRNCPY(dst, dstsize, src, count) strncpy(dst, src, count)
#endif

#define NXS_INVALID_ID 0
#define NXS_MAX_IDENTIFIER UINT32_MAX

NXS_NAMESPACE
{
    using Identifier = uint32_t;

    /**
     * Reference counting type. This is just an alias to @c std::shared_ptr.
     */
    template<typename T>
    using Ref = std::shared_ptr<T>;

    /**
     * Auto-release pointer. This is just an alias to @c std::unique_ptr.
     */
    template<typename T>
    using Ptr = std::unique_ptr<T>;

    template<typename T>
    using WeakRef = std::weak_ptr<T>;

    template<typename T, class... _Types>
    Ref<T> NewRef(_Types&&... _Args) { return std::make_shared<T>(std::forward<_Types>(_Args)...); }
    
    template<typename T, class... _Types>
    Ptr<T> NewPtr(_Types&&... _Args) { return std::make_unique<T>(std::forward<_Types>(_Args)...); }

    enum class PixelFormat
    {
        None,
        //! Single channel grayscale.
        Grey,
        //! 8-bit Red channel
        Red,
        //! 8-bit Green channel
        Green,
        //! 8-bit Blue channel
        Blue,
        //! 8-bit Alpha channel
        Alpha,
        //! 16-bit greyscale. Normally used for the alpha or dissolvemap.
        RedGreen,
        //! 24-bit RGB color without alpha
        RGB,
        //! 32-bit RGBA color.
        RGBA,
        Depth,
        Stencil,
        //! 24-bit depth and 8-bit stencil buffer
        DepthStencil,
        //! 16-bit per color RGB color without alpha
        RGB_16F,
        //! 16-bit per color RGBA color.
        RGBA_16F,

        Num
    };

    inline bool IsColorPixel(const PixelFormat format)
    {
        return format != PixelFormat::None &&
            format != PixelFormat::Depth &&
            format != PixelFormat::Stencil &&
            format != PixelFormat::DepthStencil;
    }

    template<typename T>
    bool IsA(T* obj)
    {
        return D_CAST<T>(obj) != nullptr;
    }

    namespace detail
    {
        inline bool g_shuttingDown = false;
    }

    inline bool IsShuttingDown()
    {
        return detail::g_shuttingDown;
    }
}