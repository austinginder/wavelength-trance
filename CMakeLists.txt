cmake_minimum_required(VERSION 3.21)

set(CMAKE_OSX_DEPLOYMENT_TARGET 11.0 CACHE STRING "Minimum macOS version")
project(wavelength-trance VERSION 0.1.2 LANGUAGES C CXX)
if (APPLE)
  enable_language(OBJC OBJCXX)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
set(CMAKE_VISIBILITY_INLINES_HIDDEN ON)
if (NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

set(WT_PLUGIN_NAME "Wavelength Trance")
set(WT_PLUGIN_ID "run.wavelength.trance")

include(FetchContent)
# choc (ISC): the embedded WebView the editor runs in, plus JSON for presets
FetchContent_Declare(choc
  GIT_REPOSITORY https://github.com/Tracktion/choc.git
  GIT_TAG 9606a6615b592605993d92733cdfd6ca6ecbd825
  SOURCE_SUBDIR wt-no-build)
FetchContent_MakeAvailable(choc)

# Windows builds are cross-compiled with llvm-mingw (scripts/build-release.sh): link the C++
# runtime in, name the modules without mingw's "lib" prefix, and give the VST3 SDK the <exception>
# include its threadchecker_win32.cpp leaves out (MSVC pulls it in through other headers).
if (MINGW)
  add_link_options(-static)
  set(CMAKE_SHARED_LIBRARY_PREFIX "")
  set(CMAKE_SHARED_MODULE_PREFIX "")
  add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-include$<SEMICOLON>exception>)
endif()

set(WT_WARNINGS -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare)

# The browser build (emcmake cmake -S . -B build-web): the engine as WebAssembly plus the demo page
# around the editor, and no plugin formats. See web/readme.md.
if (EMSCRIPTEN)
  add_compile_options(-fwasm-exceptions)
  add_link_options(-fwasm-exceptions)
endif()

# DSP, parameters and presets: no plugin API, so tools, tests and the browser build use it directly.
add_library(wt_core STATIC
  src/params.cpp
  src/engine.cpp
  src/voice.cpp
  src/presets.cpp
  src/factory_presets.cpp)
target_include_directories(wt_core PUBLIC src)
target_include_directories(wt_core SYSTEM PUBLIC ${choc_SOURCE_DIR})
target_compile_options(wt_core PRIVATE ${WT_WARNINGS})
target_compile_definitions(wt_core PUBLIC WT_VERSION="${PROJECT_VERSION}")

if (EMSCRIPTEN)
  include(cmake/web.cmake)
  return()
endif()

# CLAP: the plugin ABI (header-only, MIT)
FetchContent_Declare(clap
  GIT_REPOSITORY https://github.com/free-audio/clap.git
  GIT_TAG 1.2.10
  GIT_SHALLOW TRUE)
# VST3 SDK (MIT since 3.8): the tag clap-wrapper v0.16 is built against; only what clap-wrapper
# compiles, so no SDK targets of its own
FetchContent_Declare(vst3sdk
  GIT_REPOSITORY https://github.com/steinbergmedia/vst3sdk.git
  GIT_TAG v3.8.0_build_66
  GIT_SHALLOW TRUE
  GIT_SUBMODULES base pluginterfaces public.sdk
  SOURCE_SUBDIR wt-no-build)
# clap-wrapper (MIT): turns the CLAP into VST3, AUv2 and a standalone app
FetchContent_Declare(clap_wrapper
  GIT_REPOSITORY https://github.com/free-audio/clap-wrapper.git
  GIT_TAG v0.16.0
  GIT_SHALLOW TRUE
  SOURCE_SUBDIR wt-no-build)
FetchContent_MakeAvailable(clap vst3sdk clap_wrapper)

set(VST3_SDK_ROOT ${vst3sdk_SOURCE_DIR} CACHE PATH "" FORCE)
# The standalone app's audio (RtAudio) on macOS is Core Audio only: Homebrew's PulseAudio or JACK would
# otherwise be picked up and linked in, and the app wouldn't run on Macs without them.
if (APPLE)
  set(RTAUDIO_API_PULSE OFF CACHE BOOL "" FORCE)
  set(RTAUDIO_API_JACK OFF CACHE BOOL "" FORCE)
endif()
set(CLAP_WRAPPER_DOWNLOAD_DEPENDENCIES TRUE CACHE BOOL "" FORCE)
add_subdirectory(${clap_wrapper_SOURCE_DIR} ${CMAKE_BINARY_DIR}/clap-wrapper EXCLUDE_FROM_ALL)

# The editor's HTML is compiled into the binary.
set(WT_UI_SOURCE ${CMAKE_SOURCE_DIR}/ui/index.html)
set(WT_UI_GENERATED ${CMAKE_BINARY_DIR}/generated/ui_resources.cpp)
add_custom_command(
  OUTPUT ${WT_UI_GENERATED}
  COMMAND ${CMAKE_COMMAND} -DINPUT=${WT_UI_SOURCE} -DOUTPUT=${WT_UI_GENERATED} -P ${CMAKE_SOURCE_DIR}/cmake/embed.cmake
  DEPENDS ${WT_UI_SOURCE} ${CMAKE_SOURCE_DIR}/cmake/embed.cmake
  COMMENT "Embedding the editor UI")

# The CLAP itself, as a static library clap-wrapper links into every format.
add_library(wt_impl STATIC
  src/plugin.cpp
  src/gui/editor.cpp
  ${WT_UI_GENERATED})
target_link_libraries(wt_impl PUBLIC wt_core clap clap-wrapper-extensions)
target_compile_options(wt_impl PRIVATE ${WT_WARNINGS})
target_compile_definitions(wt_impl PUBLIC WT_PLUGIN_ID="${WT_PLUGIN_ID}" WT_PLUGIN_NAME="${WT_PLUGIN_NAME}")
if (APPLE)
  target_link_libraries(wt_impl PUBLIC "-framework WebKit" "-framework Cocoa" "-framework Foundation")
elseif (UNIX)
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(WEBKIT REQUIRED IMPORTED_TARGET gtk+-3.0 webkit2gtk-4.1)
  target_link_libraries(wt_impl PUBLIC PkgConfig::WEBKIT)
endif()

# The standalone app: clap-wrapper's Windows host needs MSVC (WIL), so mingw builds go without it.
if (MINGW)
  set(WT_STANDALONE "")
else()
  set(WT_STANDALONE STANDALONE_CONFIGURATIONS standalone "${WT_PLUGIN_NAME}" "${WT_PLUGIN_ID}")
endif()

make_clapfirst_plugins(
  TARGET_NAME wavelength-trance
  IMPL_TARGET wt_impl
  OUTPUT_NAME "${WT_PLUGIN_NAME}"
  ENTRY_SOURCE src/entry.cpp
  BUNDLE_IDENTIFIER "${WT_PLUGIN_ID}"
  BUNDLE_VERSION ${PROJECT_VERSION}
  COPY_AFTER_BUILD FALSE
  PLUGIN_FORMATS CLAP VST3 AUV2
  ASSET_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/plugins
  AUV2_MANUFACTURER_NAME "Wavelength"
  AUV2_MANUFACTURER_CODE "Wvln"
  AUV2_SUBTYPE_CODE "WvTr"
  AUV2_INSTRUMENT_TYPE "aumu"
  ${WT_STANDALONE})

# clap-wrapper copies the AU's real Info.plist (with its AudioComponents entry) into the bundle only
# when the AU relinks, but every CMake configure rewrites the bundle's plist with a plain default. Copy
# it on every build so a reconfigure can't leave an AU that macOS doesn't see.
if (APPLE)
  add_custom_target(wt_auv2_plist ALL
    COMMAND ${CMAKE_COMMAND} -E copy
      ${CMAKE_BINARY_DIR}/wavelength-trance_auv2-build-helper-output/auv2_Info.plist
      "$<TARGET_BUNDLE_CONTENT_DIR:wavelength-trance_auv2>/Info.plist"
    DEPENDS wavelength-trance_auv2
    COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_SOURCE_DIR}/assets/icon.icns
      "$<TARGET_BUNDLE_CONTENT_DIR:wavelength-trance_auv2>/Resources/Icon.icns"
    COMMAND plutil -replace CFBundleIconFile -string Icon "$<TARGET_BUNDLE_CONTENT_DIR:wavelength-trance_auv2>/Info.plist"
    COMMENT "Refreshing the AU's Info.plist and icon")
  # clap-wrapper names the standalone app "<name>.standalone", which isn't a valid bundle identifier
  add_custom_command(TARGET wavelength-trance_standalone POST_BUILD
    COMMAND plutil -replace CFBundleIdentifier -string "${WT_PLUGIN_ID}.standalone"
      "$<TARGET_BUNDLE_CONTENT_DIR:wavelength-trance_standalone>/Info.plist")
  include(cmake/icon.cmake)
  foreach(format clap vst3 standalone)
    add_bundle_icon(wavelength-trance_${format} ${CMAKE_SOURCE_DIR}/assets/icon.icns)
  endforeach()
endif()

# Tools: offline renderer (drives the CLAP in-process) and the parameter table as JSON.
add_executable(wt-render tools/render.cpp)
target_link_libraries(wt-render PRIVATE wt_impl)
target_compile_options(wt-render PRIVATE ${WT_WARNINGS})

add_executable(wt-params tools/params_json.cpp)
target_link_libraries(wt-params PRIVATE wt_core)

# Tests
add_executable(wt-test-state tests/state_roundtrip.cpp)
target_link_libraries(wt-test-state PRIVATE wt_impl)

add_executable(wt-test-editor tests/editor_json.cpp)
target_link_libraries(wt-test-editor PRIVATE wt_impl)

add_executable(wt-test-arp tests/arp_order.cpp)
target_link_libraries(wt-test-arp PRIVATE wt_core)
target_compile_options(wt-test-arp PRIVATE ${WT_WARNINGS})

add_executable(wt-test-text tests/text_roundtrip.cpp)
target_link_libraries(wt-test-text PRIVATE wt_core)

add_executable(wt-test-chorus tests/chorus_ensemble.cpp)
target_include_directories(wt-test-chorus PRIVATE src)
