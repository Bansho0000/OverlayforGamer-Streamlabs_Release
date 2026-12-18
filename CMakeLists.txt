cmake_minimum_required(VERSION 3.28...3.30)

project(overlay-for-gamer-streamlabs VERSION 0.6.0 LANGUAGES C CXX RC)

# The overlay itself is the unmodified plugin DLL built in the main project.
# This project only contains the small host app that loads it.
set(OFG_MAIN_DIR "${CMAKE_SOURCE_DIR}/../OverlayforGamer" CACHE PATH
    "Main Overlay for Gamer project (headers, obs.lib and the built plugin)")
set(OFG_OBS_DIR "C:/Program Files/obs-studio" CACHE PATH
    "Installed OBS Studio 33.x (its libobs runtime files are copied)")

cmake_path(ABSOLUTE_PATH OFG_MAIN_DIR NORMALIZE)
set(OFG_PLUGIN_DIR "${OFG_MAIN_DIR}/build_x64/rundir/RelWithDebInfo")
set(OFG_OBS_SDK_DIR "${OFG_MAIN_DIR}/.deps")

foreach(_required
    "${OFG_PLUGIN_DIR}/overlay-for-gamer.dll"
    "${OFG_PLUGIN_DIR}/overlay-for-gamer/skins"
    "${OFG_OBS_SDK_DIR}/include/obs.h"
    "${OFG_OBS_SDK_DIR}/lib/obs.lib"
    "${OFG_OBS_DIR}/bin/64bit/obs.dll"
    "${OFG_OBS_DIR}/data/libobs/default.effect")
  if(NOT EXISTS "${_required}")
    message(FATAL_ERROR "Not found: ${_required}\n"
      "Build the main project first, and install OBS Studio 33.x.")
  endif()
endforeach()

# Spout2 SDK (BSD-2-Clause), linked statically.
include(FetchContent)
FetchContent_Declare(
  spout2
  URL https://github.com/leadedge/Spout2/archive/refs/tags/2.007.018.tar.gz
  URL_HASH SHA256=8200dd90b20cc0b2acbb3879f907b62b83f596c99a4c6ba0c61c38c94cdafcc5
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
  SOURCE_SUBDIR do-not-add-subdirectory
)
FetchContent_MakeAvailable(spout2)
set(_spout_gl "${spout2_SOURCE_DIR}/SPOUTSDK/SpoutGL")
set(_spout_dx "${spout2_SOURCE_DIR}/SPOUTSDK/SpoutDirectX/SpoutDX")
add_library(
  spoutdx STATIC
    "${_spout_dx}/SpoutDX.cpp"
    "${_spout_gl}/SpoutCopy.cpp"
    "${_spout_gl}/SpoutDirectX.cpp"
    "${_spout_gl}/SpoutFrameCount.cpp"
    "${_spout_gl}/SpoutSenderNames.cpp"
    "${_spout_gl}/SpoutSharedMemory.cpp"
    "${_spout_gl}/SpoutUtils.cpp"
)
target_include_directories(spoutdx SYSTEM PUBLIC "${_spout_dx}" "${_spout_gl}")
target_compile_options(spoutdx PRIVATE /W0)
target_link_libraries(spoutdx PUBLIC d3d11 dxgi)

add_library(libobs-sdk INTERFACE)
target_include_directories(libobs-sdk SYSTEM INTERFACE "${OFG_OBS_SDK_DIR}/include")
target_link_libraries(libobs-sdk INTERFACE "${OFG_OBS_SDK_DIR}/lib/obs.lib")

# Everything the app needs at run time goes into one folder.
set(OFG_APP_DIR "${CMAKE_BINARY_DIR}/app")

function(ofg_setup_target target)
  target_compile_features(${target} PRIVATE cxx_std_17)
  target_compile_options(${target} PRIVATE /W4 /utf-8 /permissive-)
  target_compile_definitions(${target} PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
endfunction()

configure_file(src/app.rc.in "${CMAKE_BINARY_DIR}/generated/app.rc" @ONLY)

add_executable(
  OverlayForGamerStreamlabs WIN32
    src/main.cpp
    src/app.manifest
    src/resource.h
    src/channel.hpp
    src/channel.cpp
    src/main-window.hpp
    src/main-window.cpp
    src/obs-host.hpp
    src/obs-host.cpp
    src/overlay-renderer.hpp
    src/overlay-renderer.cpp
    src/overlay-sender.hpp
    src/overlay-sender.cpp
    src/preview.hpp
    src/preview.cpp
    src/property-panel.hpp
    src/property-panel.cpp
    src/settings.hpp
    src/settings.cpp
    src/strings.hpp
    src/strings.cpp
    src/text.hpp
    src/theme.hpp
    src/theme.cpp
    src/update-logic.hpp
    src/update-logic.cpp
    src/updater.hpp
    src/updater.cpp
    src/widgets.hpp
    src/widgets.cpp
    "${CMAKE_BINARY_DIR}/generated/app.rc"
)
ofg_setup_target(OverlayForGamerStreamlabs)
target_include_directories(OverlayForGamerStreamlabs PRIVATE src data)
target_link_libraries(OverlayForGamerStreamlabs PRIVATE
  libobs-sdk spoutdx comctl32 comdlg32 uxtheme dwmapi gdiplus winhttp bcrypt)
target_compile_definitions(OverlayForGamerStreamlabs PRIVATE OFGS_VERSION=L"${PROJECT_VERSION}")
set_target_properties(OverlayForGamerStreamlabs PROPERTIES
  RUNTIME_OUTPUT_DIRECTORY "${OFG_APP_DIR}$<0:>")

set(_runtime_dlls
  obs.dll libobs-d3d11.dll libobs-winrt.dll w32-pthreads.dll zlib.dll
  avcodec-62.dll avformat-62.dll avutil-60.dll swscale-9.dll swresample-6.dll
  libx264-164.dll librist.dll srt.dll)
list(TRANSFORM _runtime_dlls PREPEND "${OFG_OBS_DIR}/bin/64bit/")

# The C++ runtime goes next to the exe, so nothing else has to be installed.
set(CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS_SKIP TRUE)
set(CMAKE_INSTALL_UCRT_LIBRARIES FALSE)
include(InstallRequiredSystemLibraries)
list(APPEND _runtime_dlls ${CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS})

# Runs on every build, so a rebuilt plugin DLL or changed skins are picked up
# even when nothing in this project changed. The folders are emptied first:
# skins removed from the main project must not stay behind.
add_custom_target(
  app-files ALL
  COMMAND ${CMAKE_COMMAND} -E copy_if_different ${_runtime_dlls} "${OFG_APP_DIR}"
  COMMAND ${CMAKE_COMMAND} -E rm -rf "${OFG_APP_DIR}/data" "${OFG_APP_DIR}/plugin"
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${OFG_OBS_DIR}/data/libobs" "${OFG_APP_DIR}/data/libobs"
  COMMAND ${CMAKE_COMMAND} -E copy
    "${CMAKE_SOURCE_DIR}/data/recover-alpha.effect" "${OFG_APP_DIR}/data/recover-alpha.effect"
  COMMAND ${CMAKE_COMMAND} -E make_directory "${OFG_APP_DIR}/plugin"
  COMMAND ${CMAKE_COMMAND} -E copy "${OFG_PLUGIN_DIR}/overlay-for-gamer.dll" "${OFG_APP_DIR}/plugin"
  COMMAND ${CMAKE_COMMAND} -E copy_directory
    "${OFG_PLUGIN_DIR}/overlay-for-gamer" "${OFG_APP_DIR}/plugin/overlay-for-gamer"
  COMMENT "Collecting the files the app needs"
  VERBATIM
)
add_dependencies(app-files OverlayForGamerStreamlabs)

# Developer tool: draws every skin the way the app does and compares it with
# the plugin's own drawing. Run it with tests/run-skin-check.ps1.
if(EXISTS "${CMAKE_SOURCE_DIR}/tests/skin-check.cpp")
  add_executable(
    skin-check
      tests/skin-check.cpp
      tests/test-image.hpp
      src/obs-host.hpp
      src/obs-host.cpp
      src/overlay-renderer.hpp
      src/overlay-renderer.cpp
  )
  ofg_setup_target(skin-check)
  target_include_directories(skin-check PRIVATE src)
  target_link_libraries(skin-check PRIVATE libobs-sdk)
  set_target_properties(skin-check PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/skin-check$<0:>")
endif()

# Developer tool: receives through the Spout plugin shipped with Streamlabs
# Desktop and compares the result with the overlay drawn directly.
# Run it with tests/run-receive-test.ps1.
if(EXISTS "${CMAKE_SOURCE_DIR}/tests/receive-test.cpp")
  add_executable(receive-test tests/receive-test.cpp tests/test-image.hpp src/obs-host.hpp src/obs-host.cpp)
  ofg_setup_target(receive-test)
  target_include_directories(receive-test PRIVATE src)
  target_compile_definitions(receive-test PRIVATE OFGS_STREAMLABS_LIBOBS)
  target_link_libraries(receive-test PRIVATE libobs-sdk)
  set_target_properties(receive-test PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/receive-test$<0:>")
endif()

# Unit tests of the auto update's decisions. No network. Run them with
# ctest --test-dir build_x64 -C RelWithDebInfo --output-on-failure
if(EXISTS "${CMAKE_SOURCE_DIR}/tests/updater-test.cpp")
  enable_testing()
  add_executable(updater-test tests/updater-test.cpp src/update-logic.hpp src/update-logic.cpp)
  ofg_setup_target(updater-test)
  target_include_directories(updater-test PRIVATE src)
  target_link_libraries(updater-test PRIVATE libobs-sdk winhttp bcrypt)
  set_target_properties(updater-test PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/updater-test$<0:>")
  add_dependencies(updater-test app-files)
  add_test(NAME updater-test COMMAND updater-test)
  # obs.dll is in the app's folder.
  set_tests_properties(updater-test PROPERTIES
    ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${OFG_APP_DIR}")
endif()
