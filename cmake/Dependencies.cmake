# Upstream archive pins are from Code/3rdParty and BuiltInPackages_mac_arm64.
set(LUAIDE_DOWNLOADS "${PROJECT_SOURCE_DIR}/.deps" CACHE PATH "Verified third-party archive cache")
file(MAKE_DIRECTORY "${LUAIDE_DOWNLOADS}")
include(FetchContent)
function(archive name url sha256)
    get_filename_component(filename "${url}" NAME)
    set(local "${LUAIDE_DOWNLOADS}/${filename}")
    if(NOT EXISTS "${local}")
        message(STATUS "Downloading ${filename}")
        file(DOWNLOAD "${url}" "${local}.partial" EXPECTED_HASH "SHA256=${sha256}" TLS_VERIFY ON)
        file(RENAME "${local}.partial" "${local}")
    endif()
    FetchContent_Declare(${name} URL "${local}" URL_HASH "SHA256=${sha256}"
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE SOURCE_SUBDIR exclude_upstream_build)
    FetchContent_MakeAvailable(${name})
    set(${name}_SOURCE_DIR "${${name}_SOURCE_DIR}" PARENT_SCOPE)
endfunction()

archive(lua "https://github.com/lua/lua/archive/refs/tags/v5.5.1.tar.gz"
    ffed0b0e2987e66b0142491b26c63170ffd2d86e425ff3703799f4933fd91810)
archive(rapidjson "https://github.com/Tencent/rapidjson/archive/24b5e7a8b27f42fa16b96fc70aade9106cf7102f.tar.gz"
    2d2601a82d2d3b7e143a3c8d43ef616671391034bc46891a9816b79cf2d3e7a8)
archive(mimalloc "https://github.com/microsoft/mimalloc/archive/refs/tags/v3.7.2.tar.gz"
    17dc88504eeb6afd06608fb3ee9ded73e1b482a8a606fbccf195a0fd3200b7eb)
archive(zlib "https://github.com/madler/zlib/archive/refs/tags/v1.4.tar.gz"
    4331355048e286908260fdbeaa0b8cf75ceaf2907c75855a093a6487c7032aaa)
archive(zstd "https://github.com/meta/zstd/archive/refs/tags/v1.6.0.tar.gz"
    289bb207935e5b4f241239f9832e665fa6b9636c3f87f479e125371e13842b8e)
archive(qt "https://prod.packages.o3debinaries.org/qt-6.12.0-rev3-mac-arm64.tar.xz"
    854e6e06d8badf260f55472fb5118ee9f9ac2843f832eb2fab893755996df54d)
archive(openssl "https://prod.packages.o3debinaries.org/OpenSSL-4.1.1-rev3-mac-a64.tar.xz"
    e00f1c655fea465507f54a772b3761634b84833762c3cc6c9783a4dbde07fb8d)

list(PREPEND CMAKE_PREFIX_PATH "${qt_SOURCE_DIR}/qt")
find_package(Qt6 6.12.0 EXACT REQUIRED COMPONENTS Widgets Svg SvgWidgets Xml)

add_library(OpenSSL INTERFACE)
target_include_directories(OpenSSL SYSTEM INTERFACE "${openssl_SOURCE_DIR}/OpenSSL/include")
target_link_libraries(OpenSSL INTERFACE "${openssl_SOURCE_DIR}/OpenSSL/lib/libssl.a"
    "${openssl_SOURCE_DIR}/OpenSSL/lib/libcrypto.a" "-framework Security")

set(thirdparty "${PROJECT_SOURCE_DIR}/Code/3rdParty")
foreach(dep IN ITEMS zlib zstd mimalloc lua)
    include("${thirdparty}/${dep}/files.cmake")
    add_library(${dep} STATIC ${FILES})
endforeach()
target_include_directories(zlib SYSTEM PUBLIC "${zlib_SOURCE_DIR}")
target_compile_definitions(zlib PRIVATE HAVE_UNISTD_H)
target_include_directories(zstd SYSTEM PUBLIC "${zstd_SOURCE_DIR}/lib")
target_sources(zstd PRIVATE "${zstd_SOURCE_DIR}/lib/common/xxhash.c")
target_compile_definitions(zstd PRIVATE ZSTD_DISABLE_ASM ZSTD_MULTITHREAD ZSTD_LEGACY_SUPPORT=4)
target_include_directories(mimalloc SYSTEM PUBLIC "${mimalloc_SOURCE_DIR}/include")
target_compile_definitions(mimalloc PRIVATE MI_OPT_SIMD=1 MI_SKIP_COLLECT_ON_EXIT=1 MI_PROFILE=0)
target_compile_definitions(lua PRIVATE MAKE_LIB LUA_USE_MACOSX)
foreach(header lua.h lauxlib.h lualib.h luaconf.h)
    configure_file("${lua_SOURCE_DIR}/${header}" "include/Lua/${header}" COPYONLY)
endforeach()
target_include_directories(lua SYSTEM PUBLIC "${PROJECT_BINARY_DIR}/include")
add_library(cityhash STATIC "${thirdparty}/cityhash/Source/city.cpp")
target_include_directories(cityhash SYSTEM PUBLIC "${thirdparty}/cityhash/Include")
add_library(rapid INTERFACE)
target_include_directories(rapid SYSTEM INTERFACE "${thirdparty}/rapidxml/Include" "${rapidjson_SOURCE_DIR}/include")
