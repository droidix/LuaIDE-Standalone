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

# Release archives have a src/ directory and separate C sources. Keep each
# public header tree private to consumers of that exact interpreter ABI.
function(lua_release target version sha256)
    archive(${target} "https://www.lua.org/ftp/lua-${version}.tar.gz" "${sha256}")
    set(src "${${target}_SOURCE_DIR}/src")
    file(GLOB sources "${src}/*.c")
    list(REMOVE_ITEM sources "${src}/lua.c" "${src}/luac.c" "${src}/print.c")
    add_library(${target} STATIC ${sources})
    # Lua 5.1's LUA_USE_MACOSX selects the obsolete dyld object loader.
    target_compile_definitions(${target} PRIVATE LUA_USE_POSIX LUA_USE_DLOPEN)
    foreach(header lua.h lauxlib.h lualib.h luaconf.h)
        configure_file("${src}/${header}" "${target}/include/Lua/${header}" COPYONLY)
    endforeach()
    target_include_directories(${target} SYSTEM PUBLIC "${PROJECT_BINARY_DIR}/${target}/include")
endfunction()
lua_release(lua51 5.1.5 2640fc56a795f29d28ef15e13c34a47e223960b0240e8cb0a82d9b0738695333)
lua_release(lua52 5.2.4 b9e2e4aad6789b3b63a056d442f7b39f0ecfca3ae0f1fc0ae4e9614401b69f4b)
lua_release(lua53 5.3.6 fc5fd69bb8736323f026672b1b7235da613d7177e72558893a0bdcd320466d60)
lua_release(lua54 5.4.9 2335b6c582a52654f94612bf10d2f4672805d05329aa6568b1d8cd9e5c6fb8e6)

archive(rapidjson "https://github.com/Tencent/rapidjson/archive/24b5e7a8b27f42fa16b96fc70aade9106cf7102f.tar.gz"
    2d2601a82d2d3b7e143a3c8d43ef616671391034bc46891a9816b79cf2d3e7a8)
archive(mimalloc "https://github.com/microsoft/mimalloc/archive/refs/tags/v3.7.2.tar.gz"
    17dc88504eeb6afd06608fb3ee9ded73e1b482a8a606fbccf195a0fd3200b7eb)
archive(qt "https://prod.packages.o3debinaries.org/qt-6.12.0-rev3-mac-arm64.tar.xz"
    854e6e06d8badf260f55472fb5118ee9f9ac2843f832eb2fab893755996df54d)

list(PREPEND CMAKE_PREFIX_PATH "${qt_SOURCE_DIR}/qt")
find_package(Qt6 6.12.0 EXACT REQUIRED COMPONENTS Widgets Svg SvgWidgets Xml)
# The pinned macOS SDK exports its include directory as an unquoted SHELL
# option. Pass the two arguments separately so paths with spaces survive.
get_target_property(qt_options Qt6::Platform INTERFACE_COMPILE_OPTIONS)
string(REPLACE "SHELL:-idirafter " "-idirafter;" qt_options "${qt_options}")
set_property(TARGET Qt6::Platform PROPERTY INTERFACE_COMPILE_OPTIONS "${qt_options}")

set(thirdparty "${PROJECT_SOURCE_DIR}/Code/3rdParty")
foreach(dep IN ITEMS mimalloc lua)
    include("${thirdparty}/${dep}/files.cmake")
    add_library(${dep} STATIC ${FILES})
endforeach()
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
