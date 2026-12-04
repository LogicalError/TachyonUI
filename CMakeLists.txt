cmake_minimum_required(VERSION 3.22)
# Libraries listed twice on a link line (a static library's private dependency that a
# program also links) appear once where the linker doesn't need them repeated; Apple's
# linker warns about the duplicates otherwise. CMake 3.29 and newer.
if(POLICY CMP0156)
  cmake_policy(SET CMP0156 NEW)
endif()
# Visual Studio runs independent custom commands (each shader's compile) in parallel instead of
# one after another. CMake 3.27 and newer.
if(POLICY CMP0147)
  cmake_policy(SET CMP0147 NEW)
endif()

# macOS 13.3 or newer: the Metal backend's bindless textures (MTLResourceID) are Metal 3's, and
# std::to_chars for floating point is 13.3's.
if(APPLE AND NOT CMAKE_OSX_DEPLOYMENT_TARGET)
  set(CMAKE_OSX_DEPLOYMENT_TARGET "13.3" CACHE STRING "The oldest macOS the programs run on")
endif()

set(TACHYON_VERSION 1.1.0)
project(TachyonUI VERSION ${TACHYON_VERSION} LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# vcpkg's Visual Studio integration links every library vcpkg has installed into every
# project. With an SDL3 among them there are two SDLs in one process, and each SDL call
# goes to either. Off, unless the build uses vcpkg's toolchain file.
if(CMAKE_GENERATOR MATCHES "Visual Studio" AND NOT VCPKG_TOOLCHAIN)
  list(APPEND CMAKE_VS_GLOBALS "VcpkgEnabled=false")
endif()

# Built on its own, programs go to bin/ and the resources load from workdirectory/.
# Inside another project nothing is written to the source tree: the host decides
# where programs go, and the resources (compiled shaders, copies of the fonts and
# themes) are put together in the build tree.
if(PROJECT_IS_TOP_LEVEL)
  set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${PROJECT_SOURCE_DIR}/bin")
  set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${PROJECT_SOURCE_DIR}/bin")
  set(TACHYON_BUILD_RESOURCE_DIR "${PROJECT_SOURCE_DIR}/workdirectory")
else()
  set(TACHYON_BUILD_RESOURCE_DIR "${PROJECT_BINARY_DIR}/resources")
endif()

set_property(GLOBAL PROPERTY USE_FOLDERS ON)
set_property(GLOBAL PROPERTY PREDEFINED_TARGETS_FOLDER "CMakeTargets")

list(APPEND CMAKE_MODULE_PATH "${PROJECT_SOURCE_DIR}/cmake")

# On by default only when this is the top-level project.
option(TACHYON_BUILD_SHOWCASE "Build the showcase application" ${PROJECT_IS_TOP_LEVEL})
option(TACHYON_BUILD_TESTS    "Build the tests"                ${PROJECT_IS_TOP_LEVEL})
option(TACHYON_BUILD_EXAMPLES "Build the small examples"       ${PROJECT_IS_TOP_LEVEL})
# Off: no SDL at all; the host passes its own window backend (SetWindowBackend).
option(TACHYON_SDL "Build the SDL window backend and clipboard" ON)

# Use the host's copy of a dependency instead of building the bundled one: a
# target the host already defined (SDL3::SDL3, harfbuzz::harfbuzz,
# GPUOpen::VulkanMemoryAllocator), or else find_package().
option(TACHYON_SYSTEM_SDL      "Use the host's SDL3 instead of the bundled one"      OFF)
option(TACHYON_SYSTEM_HARFBUZZ "Use the host's harfbuzz instead of the bundled one"  OFF)
option(TACHYON_SYSTEM_VMA      "Use the host's VulkanMemoryAllocator instead of the bundled one" OFF)

# The Noto fallback fonts (other scripts, emoji, symbols; about 87 MB) are optional:
# an app loads them with InitializeOptions::fallbackFonts. Off: resources and the
# package carry only the built-in fonts.
option(TACHYON_FALLBACK_FONTS "Ship the optional Noto fallback fonts with the resources" OFF)

# The default themes and fonts are compiled into gui_core (about 3 MB), so an app needs no
# resource files. Off: they load from the resource root only, so every app (the examples
# included) must call SetResourceRoot with a folder that holds themes/ and fonts/.
option(TACHYON_EMBED_RESOURCES "Compile the default themes and fonts into the library" ON)

# The graphics backends built in. Vulkan is the default, and Metal on macOS; an app picks
# another (Direct3D 12 on Windows, Vulkan through MoltenVK on macOS, SDL GPU) with
# InitializeOptions::graphicsAPI. With none, the app runs on the null backend (no GPU, nothing
# drawn).
if(APPLE)
  # Metal needs no SDK beyond Xcode's or the Command Line Tools'; Vulkan needs MoltenVK.
  option(TACHYON_METAL "Build the Metal graphics backend (macOS)" ON)
  option(TACHYON_VULKAN "Build the Vulkan graphics backend (through MoltenVK on macOS)" OFF)
else()
  set(TACHYON_METAL OFF)
  option(TACHYON_VULKAN "Build the Vulkan graphics backend" ON)
endif()
if(WIN32)
  option(TACHYON_D3D12 "Build the Direct3D 12 graphics backend" OFF)
else()
  set(TACHYON_D3D12 OFF)
endif()
if(APPLE)
  # The Metal backend and the SDL backend's macOS window code are Objective-C++ (.mm).
  enable_language(OBJCXX)
  set(CMAKE_OBJCXX_STANDARD 20)
  set(CMAKE_OBJCXX_STANDARD_REQUIRED ON)
  set(CMAKE_OBJCXX_EXTENSIONS OFF)
endif()
# SDL3's GPU API, over Vulkan, Direct3D 12 or Metal. It needs SDL (TACHYON_SDL).
option(TACHYON_SDLGPU "Build the SDL GPU graphics backend (over Vulkan, Direct3D 12 or Metal)" OFF)
if(TACHYON_SDLGPU AND NOT TACHYON_SDL)
  message(FATAL_ERROR "TACHYON_SDLGPU needs TACHYON_SDL")
endif()

if(TACHYON_VULKAN)
  find_package(Vulkan REQUIRED)
elseif(TACHYON_SDLGPU)
  # SDL GPU names its Vulkan driver's options with Vulkan's structs: the headers only. Without
  # the Vulkan SDK (macOS, on Metal) gui_core takes the copy SDL carries.
  find_package(Vulkan QUIET)
endif()

include(CompilerOptions)
include(Submodules)
include(ThirdPartyCache)
include(Shaders)

add_subdirectory(src)
if(TACHYON_BUILD_EXAMPLES OR TACHYON_BUILD_SHOWCASE)
  add_subdirectory(examples)
endif()
# Visual Studio runs the showcase on F5, not ALL_BUILD.
if(PROJECT_IS_TOP_LEVEL AND TARGET showcase)
  set_property(DIRECTORY "${PROJECT_SOURCE_DIR}" PROPERTY VS_STARTUP_PROJECT showcase)
endif()

# The graphics backends compile the shaders in.
foreach(_backend IN LISTS TACHYON_BACKEND_TARGETS)
  add_dependencies(${_backend} tachyon_shaders)
endforeach()
if(NOT PROJECT_IS_TOP_LEVEL)
  add_dependencies(gui_core tachyon_resources)
endif()

# ---- Packaging -------------------------------------------------------------
# `cmake --install <build> --config Debug|Release --prefix <dir>` produces a
# self-contained package: the gui_core / gui_controls / gui_dialogs / gui_backend_* libraries, their headers,
# runtime resources (themes, fonts, icons, compiled shaders), and the bundled
# third-party libraries, plus a TachyonUIConfig.cmake so consumers use
# find_package(TachyonUI CONFIG). Install both configurations into the same
# prefix to ship Debug and Release side by side.
# Inside another project the host decides what to install; its own targets (a VMA
# it builds itself, say) can't be part of this package's export.
option(TACHYON_INSTALL "Generate the install rules and the package" ${PROJECT_IS_TOP_LEVEL})
if(TACHYON_INSTALL)
  option(TACHYON_INSTALL_THIRD_PARTY "Bundle the prebuilt third-party libraries into the install prefix" ON)

  include(CMakePackageConfigHelpers)
  set(TACHYON_RESOURCE_INSTALL_DIR "share/TachyonUI/resources")

  # gui_backend_default is an object library: its object file is installed, and a program
  # that links it gets that file on its link line.
  install(TARGETS gui_core gui_controls gui_dialogs gui_curves gui_color gui_views gui_nodes gui_docking ${TACHYON_BACKEND_TARGETS}
    EXPORT TachyonUITargets
    ARCHIVE DESTINATION "lib/$<CONFIG>"
    OBJECTS DESTINATION "lib/$<CONFIG>/objects")

  # Public headers only: *_internal.h and internal/ folders are the library's own.
  set(_tachyon_header_excludes PATTERN "*_internal.h" EXCLUDE PATTERN "internal" EXCLUDE)
  if(NOT TACHYON_SDL)
    list(APPEND _tachyon_header_excludes PATTERN "sdl" EXCLUDE)
  endif()
  install(DIRECTORY src/gui_core src/gui_controls src/gui_dialogs src/gui_curves src/gui_color src/gui_views src/gui_nodes src/gui_docking
    DESTINATION include
    FILES_MATCHING PATTERN "*.h"
    ${_tachyon_header_excludes})
  install(FILES "${PROJECT_BINARY_DIR}/generated/gui_core/gui_version.h"
    DESTINATION include/gui_core)

  install(FILES LICENSE THIRD_PARTY_NOTICES.txt DESTINATION share/TachyonUI)

  set(_tachyon_resource_excludes PATTERN showcase.css EXCLUDE PATTERN app_controls.css EXCLUDE)
  if(NOT TACHYON_FALLBACK_FONTS)
    list(APPEND _tachyon_resource_excludes PATTERN Noto-otf EXCLUDE)
  endif()
  install(DIRECTORY
      workdirectory/themes
      workdirectory/fonts
      workdirectory/icons
    DESTINATION "${TACHYON_RESOURCE_INSTALL_DIR}"
    ${_tachyon_resource_excludes})

  if(TACHYON_INSTALL_THIRD_PARTY)
    # Only the static SDL goes into the package, whatever else the third-party cache holds,
    # so SDL3::SDL3 there means the static library.
    set(_tachyon_shared_sdl_excludes "")
    if(TACHYON_SDL AND NOT TACHYON_SYSTEM_SDL)
      set(_tachyon_shared_sdl_excludes
        PATTERN "SDL3sharedTargets*" EXCLUDE
        PATTERN "SDL3.dll" EXCLUDE   PATTERN "SDL3d.dll" EXCLUDE   PATTERN "SDL3d.pdb" EXCLUDE
        PATTERN "SDL3.lib" EXCLUDE   PATTERN "SDL3d.lib" EXCLUDE
        PATTERN "libSDL3.so*" EXCLUDE PATTERN "libSDL3*.dylib" EXCLUDE)
    endif()
    # The libraries linked only privately (text shaping, SVG, vk-bootstrap) go in as library
    # files alone: their headers, package configs and pkg-config files stay out, and the
    # package's own config defines their targets from TachyonUILinkOnlyDeps.cmake. SDL3, VMA and
    # D3D12MA keep theirs, as the public headers include them.
    set(_tachyon_link_only_deps skribidi::skribidi SheenBidi::SheenBidi libunibreak::libunibreak
                                budouxc::budouxc nanosvg vkbootstrap)
    set(_tachyon_link_only_excludes
      PATTERN "skribidi" EXCLUDE      PATTERN "SheenBidi" EXCLUDE   PATTERN "sheenbidi.pc" EXCLUDE
      PATTERN "libunibreak" EXCLUDE   PATTERN "budouxc" EXCLUDE     PATTERN "nanosvg" EXCLUDE
      PATTERN "vkbootstrap" EXCLUDE)
    if(NOT TACHYON_SYSTEM_HARFBUZZ)
      list(APPEND _tachyon_link_only_deps harfbuzz::harfbuzz)
      list(APPEND _tachyon_link_only_excludes PATTERN "harfbuzz" EXCLUDE PATTERN "harfbuzz.pc" EXCLUDE)
    endif()
    include(PackageLinkOnlyDeps)
    tachyon_write_link_only_deps("${CMAKE_CURRENT_BINARY_DIR}/TachyonUILinkOnlyDeps.cmake" ${_tachyon_link_only_deps})
    install(FILES "${CMAKE_CURRENT_BINARY_DIR}/TachyonUILinkOnlyDeps.cmake" DESTINATION lib/cmake/TachyonUI)

    install(DIRECTORY "${TACHYON_TP_INSTALL}/"
      DESTINATION .
      PATTERN ".stamp-*" EXCLUDE
      PATTERN "gtest*" EXCLUDE
      PATTERN "gmock*" EXCLUDE
      PATTERN "GTest" EXCLUDE
      PATTERN "SDL3_test*" EXCLUDE
      PATTERN "SDL3testTargets*" EXCLUDE
      ${_tachyon_link_only_excludes}
      ${_tachyon_shared_sdl_excludes})
  endif()

  install(EXPORT TachyonUITargets
    FILE TachyonUITargets.cmake
    NAMESPACE TachyonUI::
    DESTINATION lib/cmake/TachyonUI)

  configure_package_config_file(
    "${PROJECT_SOURCE_DIR}/cmake/TachyonUIConfig.cmake.in"
    "${CMAKE_CURRENT_BINARY_DIR}/TachyonUIConfig.cmake"
    INSTALL_DESTINATION lib/cmake/TachyonUI
    PATH_VARS TACHYON_RESOURCE_INSTALL_DIR)

  write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/TachyonUIConfigVersion.cmake"
    VERSION ${TACHYON_VERSION}
    COMPATIBILITY SameMinorVersion)

  install(FILES
      "${CMAKE_CURRENT_BINARY_DIR}/TachyonUIConfig.cmake"
      "${CMAKE_CURRENT_BINARY_DIR}/TachyonUIConfigVersion.cmake"
    DESTINATION lib/cmake/TachyonUI)
endif()

if(TACHYON_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()

# The API reference, where Doxygen is installed: cmake --build build --target tachyon_docs
# writes it to build/docs/html. The guides in docs/ are its pages.
find_package(Doxygen QUIET)
if(DOXYGEN_FOUND AND PROJECT_IS_TOP_LEVEL)
  add_custom_target(tachyon_docs
    COMMAND "${CMAKE_COMMAND}" -E env "DOXYGEN_OUTPUT=${PROJECT_BINARY_DIR}/docs" "TACHYON_VERSION=${TACHYON_VERSION}"
            "${DOXYGEN_EXECUTABLE}" docs/Doxyfile
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
    SOURCES docs/Doxyfile
    COMMENT "Building the API reference"
    VERBATIM)
  set_target_properties(tachyon_docs PROPERTIES FOLDER "CMakeTargets")
endif()
