cmake_minimum_required(VERSION 3.28)
if(NOT DEFINED CMAKE_OSX_DEPLOYMENT_TARGET AND "$ENV{MACOSX_DEPLOYMENT_TARGET}" STREQUAL "")
    set(CMAKE_OSX_DEPLOYMENT_TARGET "14.4" CACHE STRING "Match the minimum OS in the pinned Qt frameworks")
endif()
project(LuaIDE VERSION 1.0.0 LANGUAGES C CXX)
if(NOT APPLE OR NOT CMAKE_SYSTEM_PROCESSOR STREQUAL "arm64")
    message(FATAL_ERROR "The Qt package pin currently targets macOS arm64.")
endif()
enable_language(OBJCXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_OBJCXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_AUTOGEN_PARALLEL 3)
set_property(GLOBAL PROPERTY JOB_POOLS compile=5)
set(CMAKE_JOB_POOL_COMPILE compile)
# Prefer the active command-line tools over Xcode's bundled Python.
set(Python3_FIND_FRAMEWORK LAST)
find_package(Python3 3.9 REQUIRED COMPONENTS Interpreter)
execute_process(COMMAND "${Python3_EXECUTABLE}" -c "import jinja2"
    RESULT_VARIABLE jinja_status ERROR_QUIET)
if(NOT jinja_status EQUAL 0)
    message(FATAL_ERROR "AzAutoGen needs Jinja2 in ${Python3_EXECUTABLE}. Activate the build environment and install scripts/requirements.txt.")
endif()
include(cmake/Dependencies.cmake)

# Use the O3DE profile facilities even for optimized binaries. The game
# Release configuration compiles out services required by the debugger.
add_compile_definitions(AZ_MONOLITHIC_BUILD AZ_PROFILE_BUILD _PROFILE
    AZ_ENABLE_DEBUG_TOOLS AZ_ENABLE_TRACING AZ_BUILD_CONFIGURATION_TYPE="profile"
    ALLOW_SETTINGS_REGISTRY_DEVELOPMENT_OVERRIDES=0 O3DE_STARTUP_CFG_FILE_CHECK_OVERRIDE=0)
add_compile_options(-Wno-deprecated-declarations -Wno-deprecated-volatile
    -Wno-deprecated-enum-enum-conversion -Wno-unknown-warning-option)
add_link_options(-Wl,-dead_strip)
set(framework "${PROJECT_SOURCE_DIR}/Code/Framework")
function(upstream_files target)
    foreach(list IN LISTS ARGN)
        get_filename_component(dir "${list}" DIRECTORY)
        include("${list}")
        if(target STREQUAL "AzCore")
            list(FILTER FILES EXCLUDE REGEX "^(Compression/|IO/Compressor)")
            list(REMOVE_ITEM FILES ${az_lua_sources})
        endif()
        list(TRANSFORM FILES PREPEND "${dir}/")
        target_sources(${target} PRIVATE ${FILES})
    endforeach()
endfunction()

function(az_library target)
    set(root "${framework}/${target}")
    add_library(${target} STATIC)
    target_include_directories(${target} PUBLIC "${root}" "${root}/Platform/Common" "${root}/Platform/Mac")
endfunction()

# Only these AzCore files use Lua's C API. Compile them against the same
# headers as their runner and share the rest of the engine across versions.
set(az_lua_sources Script/ScriptContext.cpp Script/ScriptContextDebug.cpp
    Script/ScriptProperty.cpp Script/ScriptPropertyTable.cpp Script/ScriptSystemComponent.cpp)
az_library(AzCore)
upstream_files(AzCore "${framework}/AzCore/AzCore/azcore_files.cmake"
    "${framework}/AzCore/AzCore/std/azstd_files.cmake" "${framework}/AzCore/Platform/Mac/platform_mac_files.cmake")
foreach(allocator OSAllocator PoolAllocator SystemAllocator)
    set_source_files_properties("${framework}/AzCore/AzCore/Memory/${allocator}.cpp" PROPERTIES COMPILE_DEFINITIONS O3DE_STACK_CAPTURE_DEPTH=3)
endforeach()
target_link_libraries(AzCore PUBLIC cityhash rapid "-framework AppKit" "-framework Foundation" PRIVATE mimalloc)
target_precompile_headers(AzCore PRIVATE
    "$<$<COMPILE_LANGUAGE:CXX>:<AzCore/Component/Component.h$<ANGLE-R>>"
    "$<$<COMPILE_LANGUAGE:CXX>:<AzCore/Serialization/SerializeContext.h$<ANGLE-R>>")

include(cmake/Packets.cmake)
az_library(AzNetworking)
upstream_files(AzNetworking "${framework}/AzNetworking/AzNetworking/aznetworking_files.cmake"
    "${framework}/AzNetworking/Platform/Mac/platform_mac_files.cmake")
az_packets(AzNetworking "${framework}/AzNetworking" AzNetworking/AutoGen CorePackets)
target_link_libraries(AzNetworking PUBLIC AzCore)

az_library(AzFramework)
target_sources(AzFramework PRIVATE
    Code/Framework/AzFramework/AzFramework/IO/LocalFileIO.cpp
    Code/Framework/AzFramework/Platform/Common/UnixLike/AzFramework/IO/LocalFileIO_UnixLike.cpp
    Code/Framework/AzFramework/AzFramework/Script/ScriptDebugAgentBus.cpp
    Code/Framework/AzFramework/AzFramework/Script/ScriptDebugMsgReflection.cpp
    Code/Framework/AzFramework/AzFramework/Script/ScriptRemoteDebugging.cpp)
target_link_libraries(AzFramework PUBLIC AzNetworking)

set(remote "${PROJECT_SOURCE_DIR}/Gems/RemoteTools/Code")
add_library(RemoteTools STATIC "${remote}/Source/RemoteToolsSystemComponent.cpp"
    "${remote}/Source/Utilities/RemoteToolsJoinThread.cpp")
target_include_directories(RemoteTools PUBLIC "${remote}/Source")
az_packets(RemoteTools "${remote}" Source/AutoGen RemoteTools)
target_link_libraries(RemoteTools PUBLIC AzFramework)

function(az_ui target root)
    set_target_properties(${target} PROPERTIES AUTOMOC ON AUTOUIC ON AUTORCC ON
        AUTOUIC_SEARCH_PATHS "${root}")
endfunction()
az_library(AzQtComponents)
upstream_files(AzQtComponents "${framework}/AzQtComponents/AzQtComponents/azqtcomponents_files.cmake"
    "${framework}/AzQtComponents/AzQtComponents/Platform/Mac/platform_mac_files.cmake")
az_ui(AzQtComponents "${framework}/AzQtComponents")
target_include_directories(AzQtComponents PRIVATE "${framework}/AzQtComponents/AzQtComponents")
target_link_libraries(AzQtComponents PUBLIC Qt6::Widgets Qt6::Svg Qt6::SvgWidgets Qt6::Xml AzFramework)

az_library(AzToolsFramework)
set(tools "${framework}/AzToolsFramework/AzToolsFramework")
file(GLOB_RECURSE tools_ui CONFIGURE_DEPENDS "${tools}/UI/*.cpp" "${tools}/UI/*.h" "${tools}/UI/*.hxx")
target_sources(AzToolsFramework PRIVATE "${tools}/API/ToolsApplicationAPI.cpp" ${tools_ui})
target_compile_definitions(AzToolsFramework PUBLIC LUAIDE_RPE_ONLY)
az_ui(AzToolsFramework "${framework}/AzToolsFramework")
target_link_libraries(AzToolsFramework PUBLIC AzQtComponents RemoteTools)

# The Color metatype must precede any moc use of QVariant::fromValue.
set_source_files_properties("${PROJECT_BINARY_DIR}/AzQtComponents_autogen/mocs_compilation.cpp"
    PROPERTIES COMPILE_OPTIONS "-include;AzQtComponents/Components/Widgets/ColorPicker/QtMetaTypes.h")

set(ide "${PROJECT_SOURCE_DIR}/Code/Tools/LuaIDE")
add_library(LuaIDEApp OBJECT standalone/RunController.cpp standalone/RunController.h
    standalone/LuaVersion.cpp standalone/LuaVersion.h
    standalone/SyntaxChecker.cpp standalone/SyntaxChecker.h
    standalone/ScriptOutput.cpp standalone/ScriptOutput.h
    standalone/WorkspacePanel.cpp standalone/WorkspacePanel.h standalone/WorkspacePreferences.h)
target_include_directories(LuaIDEApp PRIVATE standalone)
include("${ide}/lua_ide_files.cmake")
list(FILTER FILES EXCLUDE REGEX "AssetDatabaseLocationListener")
list(TRANSFORM FILES PREPEND "${ide}/")
target_sources(LuaIDEApp PRIVATE ${FILES} "${tools}/UI/LegacyFramework/Resources/sharedResources.qrc"
    "${tools}/UI/PropertyEditor/Resources/Icons.qrc")
target_include_directories(LuaIDEApp PRIVATE "${ide}" "${ide}/Source/Editor" "${ide}/Source/LUA")
target_compile_definitions(LuaIDEApp PRIVATE STANDALONETOOLS_ENABLE_LUA_IDE)
az_ui(LuaIDEApp "${ide}")

include(CTest)
# Generate completion lists from the bundled standard libraries so the editor
# can load matching completions directly from resources when switching versions.
list(TRANSFORM az_lua_sources PREPEND "${framework}/AzCore/AzCore/")
set(library_script "${PROJECT_SOURCE_DIR}/scripts/standard-library.lua")
set(library_dir "${PROJECT_BINARY_DIR}/lua-library")
file(MAKE_DIRECTORY "${library_dir}")
foreach(version 5.1 5.2 5.3 5.4 5.5)
    if(version STREQUAL "5.5")
        set(suffix "")
        set(runtime lua)
    else()
        set(suffix "-${version}")
        string(REPLACE "." "" runtime "lua${version}")
    endif()
    set(name LuaIDERunner${suffix})
    add_library(${name}Script STATIC ${az_lua_sources})
    target_link_libraries(${name}Script PUBLIC AzCore ${runtime})
    add_executable(${name} standalone/Runner.cpp standalone/DebugSession.cpp)
    target_link_libraries(${name} PRIVATE RemoteTools ${name}Script)
    # Keep Lua's public C API available to require() even with -dead_strip.
    target_link_options(${name} PRIVATE "LINKER:-exported_symbol,_lua_*"
        "LINKER:-exported_symbol,_luaL_*" "LINKER:-exported_symbol,_luaopen_*")
    list(APPEND runners ${name})
    list(APPEND runner_files "$<TARGET_FILE:${name}>")
    set(library "${library_dir}/${version}.txt")
    add_custom_command(OUTPUT "${library}"
        COMMAND ${name} -- "${library_script}" "${library}" "${version}"
        DEPENDS ${name} "${library_script}" VERBATIM)
    list(APPEND libraries "${library}")
    if(BUILD_TESTING)
        set(module LuaIDEModuleTest${suffix})
        add_library(${module} MODULE tests/Module.c)
        set_target_properties(${module} PROPERTIES PREFIX "" OUTPUT_NAME "luaide_test${suffix}" SUFFIX ".so")
        target_include_directories(${module} PRIVATE "$<TARGET_PROPERTY:${runtime},INTERFACE_INCLUDE_DIRECTORIES>")
        target_link_options(${module} PRIVATE "LINKER:-undefined,dynamic_lookup")
        list(APPEND test_modules ${module})
    endif()
endforeach()
qt_add_resources(LuaIDEApp lua_libraries PREFIX "/lua" BASE "${library_dir}" FILES ${libraries})
target_link_libraries(LuaIDEApp PUBLIC AzToolsFramework LuaIDERunnerScript)

set(icon "${PROJECT_BINARY_DIR}/LuaIDE.icns")
add_custom_command(OUTPUT "${icon}" COMMAND /usr/bin/sips -s format icns
    "${ide}/Source/Editor/hex_lua.ico" --out "${icon}" DEPENDS "${ide}/Source/Editor/hex_lua.ico" VERBATIM)
add_executable(LuaIDE MACOSX_BUNDLE)
target_link_libraries(LuaIDE PRIVATE LuaIDEApp)
set_target_properties(LuaIDE PROPERTIES MACOSX_BUNDLE_GUI_IDENTIFIER org.o3de.luaide
    MACOSX_BUNDLE_BUNDLE_NAME LuaIDE MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
    MACOSX_BUNDLE_ICON_FILE LuaIDE.icns MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
    MACOSX_BUNDLE_COPYRIGHT "Contributors to the Open 3D Engine Project")
add_custom_target(bundle_assets
    COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_BUNDLE_CONTENT_DIR:LuaIDE>/MacOS"
        "$<TARGET_BUNDLE_CONTENT_DIR:LuaIDE>/Resources"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different ${runner_files}
        "$<TARGET_BUNDLE_CONTENT_DIR:LuaIDE>/MacOS"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${icon}" "$<TARGET_BUNDLE_CONTENT_DIR:LuaIDE>/Resources"
    DEPENDS ${runners} "${icon}" VERBATIM)
add_dependencies(LuaIDE bundle_assets)
option(LUAIDE_LINK_MAPS "Generate Apple linker maps for the dependency audit" OFF)
if(LUAIDE_LINK_MAPS)
    foreach(target LuaIDE ${runners})
        target_link_options(${target} PRIVATE "LINKER:-map,${PROJECT_BINARY_DIR}/${target}.map")
    endforeach()
endif()

if(BUILD_TESTING)
    find_package(Qt6 6.12.0 EXACT REQUIRED COMPONENTS Test)
    add_executable(LuaIDEGuiTests tests/GuiTests.cpp tests/WorkspaceTests.cpp tests/NativeMenu.mm)
    add_dependencies(LuaIDEGuiTests ${runners})
    target_include_directories(LuaIDEGuiTests PRIVATE "${ide}" "${ide}/Source/LUA")
    target_link_libraries(LuaIDEGuiTests PRIVATE LuaIDEApp Qt6::Test)
    foreach(test IN ITEMS editor close folders workspace versions version_debug debugger execution output program live busy inspection persistence chunks)
        add_test(NAME ${test} COMMAND Python3::Interpreter "${PROJECT_SOURCE_DIR}/tests/gui.py"
            "$<TARGET_FILE:LuaIDEGuiTests>" ${test})
        set_tests_properties(${test} PROPERTIES RESOURCE_LOCK luaide_port)
    endforeach()
    add_test(NAME runner COMMAND Python3::Interpreter "${PROJECT_SOURCE_DIR}/tests/runner.py"
        "$<TARGET_FILE:LuaIDERunner>" "$<TARGET_FILE:LuaIDEModuleTest>")
endif()

add_custom_target(package_macos
    COMMAND Python3::Interpreter "${PROJECT_SOURCE_DIR}/scripts/package_macos.py"
        "$<TARGET_BUNDLE_DIR:LuaIDE>" "${qt_SOURCE_DIR}/qt" "${PROJECT_SOURCE_DIR}/dist"
    DEPENDS LuaIDE VERBATIM USES_TERMINAL)
if(BUILD_TESTING)
    add_custom_target(verify_package
        COMMAND Python3::Interpreter "${PROJECT_SOURCE_DIR}/tests/package.py"
            "${PROJECT_SOURCE_DIR}/dist/LuaIDE-${PROJECT_VERSION}-macOS-arm64.zip"
            --test-binary "$<TARGET_FILE:LuaIDEGuiTests>"
            --native-module "$<TARGET_FILE:LuaIDEModuleTest>"
        DEPENDS package_macos LuaIDEGuiTests ${test_modules} VERBATIM USES_TERMINAL)
endif()
