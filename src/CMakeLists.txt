# GUI Library - Static library containing all low-level GUI code
list(APPEND GUI_FILES
  # Core
  gui_core/gui_base_types.h
  gui_core/gui_base_types.cpp
  gui_core/gui_math3d.h
  gui_core/gui_math3d.cpp

  gui_core/gui_easing.h
  gui_core/gui_enum_operators.h
  gui_core/gui_hash.h

  gui_core/gui_id.h
  gui_core/gui_id_map.h
  gui_core/gui_recent_id_map.h
  gui_core/gui_id_manager.h
  gui_core/gui_id_manager.cpp
  gui_core/gui_from_chars.h
  gui_core/gui_json.h
  gui_core/gui_json.cpp

  gui_core/gui_platform.h
  gui_core/gui_resources.h
  gui_core/gui_resources.cpp
  gui_core/gui_embedded_files_internal.h
  gui_core/gui_result.h
  gui_core/gui_units.h


  # Frame
  gui_core/frame/gui_frame_pipeline.h
  gui_core/frame/gui_frame_pipeline.cpp
  gui_core/frame/gui_frame_clock.h
  gui_core/frame/gui_frame_clock.cpp
  gui_core/frame/gui_redraw.h
  gui_core/frame/gui_redraw.cpp


  # Diagnostics
  gui_core/diagnostics/gui_profiler.h
  gui_core/diagnostics/gui_profiler.cpp
  gui_core/diagnostics/gui_logging.h
  gui_core/diagnostics/gui_logging.cpp

  # Memory
  gui_core/memory/gui_allocation_hooks.h
  gui_core/memory/gui_tracking_allocator.h
  gui_core/memory/gui_tracking_allocator.cpp
  gui_core/memory/gui_library_allocator.h
  gui_core/memory/gui_library_allocator.cpp


  # State
  gui_core/state/gui_tab_chain_manager.cpp
  gui_core/state/gui_tab_chain_manager.h
  gui_core/state/gui_state_atomic_values.h
  gui_core/state/gui_scroll_management.cpp
  gui_core/state/gui_scroll_management.h
  gui_core/state/gui_interaction_state.h
  gui_core/state/gui_interaction_state.cpp
  gui_core/state/gui_drag_drop_state.h
  gui_core/state/gui_drag_drop_state.cpp
  gui_core/state/gui_state_manager.h
  gui_core/state/gui_state_manager.cpp

  # Elements
  gui_core/elements/gui_element_flags.h
  gui_core/elements/gui_element.h
  gui_core/elements/gui_element_iterators.h
  gui_core/elements/gui_element_iterators.cpp
  gui_core/elements/gui_element_storage.cpp
  gui_core/elements/gui_element_storage.h
  gui_core/elements/gui_element_data_store.h
  gui_core/elements/gui_element_data_store.cpp

  
  # Layout  
  gui_core/layout/gui_constraints.h
  gui_core/layout/gui_constraints.cpp
  gui_core/layout/gui_layout_engine.cpp
  gui_core/layout/gui_layout_engine.h
  gui_core/layout/gui_layout_flexbox.cpp
  gui_core/layout/gui_layout_flexbox.h
  gui_core/layout/gui_layout_grid.cpp
  gui_core/layout/gui_layout_grid.h
  gui_core/layout/gui_layout_helpers.cpp
  gui_core/layout/gui_layout_helpers.h


  # Style
  gui_core/style/gui_style.h
  gui_core/style/gui_style.cpp
  gui_core/style/gui_style_ref.h
  gui_core/style/gui_style_text.h
  gui_core/style/gui_style_text.cpp
  gui_core/style/gui_color_conversions.h
  gui_core/style/gui_style_gradient.h
  gui_core/style/gui_style_gradient.cpp
  gui_core/style/gui_style_manager.cpp
  gui_core/style/gui_style_manager.h
  gui_core/style/gui_gradient_manager.cpp
  gui_core/style/gui_gradient_manager.h
  gui_core/style/gui_style_sheet.h
  gui_core/style/gui_style_sheet_internal.h
  gui_core/style/gui_style_sheet.cpp
  gui_core/style/gui_style_sheet_properties.cpp


  # Input
  gui_core/input/gui_input_state.h
  gui_core/input/gui_input_enums.h
  gui_core/input/gui_input_manager.h
  gui_core/input/gui_undo_history.h
  gui_core/input/gui_input_manager.cpp
  gui_core/input/gui_drag_drop.h
  gui_core/input/gui_drag_drop.cpp
  gui_core/input/gui_platform_input_handler.h
  gui_core/input/gui_input_handler_func.h
  gui_core/input/gui_pointer_drag.h
  gui_core/input/gui_pointer_drag.cpp
  gui_core/input/gui_gesture.h
  gui_core/input/gui_gesture.cpp
  gui_core/input/gui_input_handler_broadcaster.h
  gui_core/input/gui_command_manager.h


  # Windows
  gui_core/windows/gui_window_registry.h
  gui_core/windows/gui_window_flags.h
  gui_core/windows/gui_window_backend.h
  gui_core/windows/gui_window_backend.cpp
  gui_core/windows/gui_layered_fade.h
  gui_core/windows/gui_layered_fade.cpp
  gui_core/windows/gui_layered_window.h
  gui_core/windows/gui_layered_window.cpp
  gui_core/windows/gui_os_window_manager.cpp
  gui_core/windows/gui_image_window_backend.h
  gui_core/windows/gui_image_window_backend.cpp
  gui_core/windows/null/gui_null_window_backend.h
  gui_core/windows/null/gui_null_window_backend.cpp
  gui_core/windows/gui_os_window_manager.h
  gui_core/windows/gui_window_sync.h
  gui_core/windows/gui_window_sync.cpp
  
  
  # Text
  gui_core/text/gui_numeric_field_config.h
  gui_core/text/gui_numeric_type.h
  gui_core/text/gui_numeric_text.h
  gui_core/text/gui_numeric_text.cpp
  gui_core/text/gui_text_converter.h
  gui_core/text/gui_utf8.h
  gui_core/text/gui_icon_text_placement.h
  gui_core/text/gui_text_atlas_manager.h
  gui_core/text/gui_text_system.h
  gui_core/text/gui_clipboard.h


  # Text/Skribidi Backend
  gui_core/text/skribidi/gui_default_fonts_skribidi.cpp
  gui_core/text/skribidi/gui_text_system_skribidi.cpp
  gui_core/text/skribidi/gui_text_system_skribidi.h
  gui_core/text/skribidi/gui_text_editor_system_skribidi.cpp
  gui_core/text/skribidi/gui_text_editor_registration_skribidi.cpp
  gui_core/text/skribidi/gui_text_editor_input_skribidi.cpp
  gui_core/text/skribidi/internal/gui_skribidi_context.cpp
  gui_core/text/skribidi/internal/gui_skribidi_context.h
  gui_core/text/skribidi/internal/gui_default_fonts_skribidi.h
  gui_core/text/skribidi/internal/nanosvg_bridge.cpp
  gui_core/text/skribidi/internal/nanosvg_bridge.h
  


  # Graphics
  gui_core/graphics/gui_buffer.h

  gui_core/graphics/gui_custom_draw_context.h
  gui_core/graphics/gui_custom_draw_context.cpp

  gui_core/graphics/gui_graphics_context.h
  gui_core/graphics/gui_gpu_choice.cpp
  gui_core/graphics/gui_gpu_choice.h

  gui_core/graphics/gui_image.h

  gui_core/graphics/gui_primitive_renderer.h
  gui_core/graphics/gui_primitive_renderer.cpp

  gui_core/graphics/gui_render_primitives.h
  gui_core/graphics/gui_image_batcher.h
  gui_core/graphics/gui_image_batcher.cpp
  gui_core/graphics/gui_image_set_text_atlas.h
  gui_core/graphics/gui_pixel_snap.h

  gui_core/graphics/gui_renderer.h
  gui_core/graphics/gui_renderer.cpp

  gui_core/graphics/gui_rhi.h
  gui_core/graphics/gui_graphics_api.h
  gui_core/graphics/gui_default_graphics_context.h
  gui_core/graphics/gui_default_graphics_context.cpp

  gui_core/graphics/null/gui_null_graphics_context.h
  gui_core/graphics/null/gui_null_graphics_context.cpp

)

list(APPEND GUI_FILES
  gui_core/windows/gui_default_window_backend.h
  gui_core/windows/gui_default_window_backend.cpp)

# Files compiled into a library from cmake/EmbedFiles.cmake: `entries` are "key=path" pairs,
# `function` the tachyon::detail function that returns them, `source` the .cpp written.
function(tachyon_embed_files source function entries inputs comment)
  string(REPLACE ";" "|" _arg "${entries}")
  add_custom_command(
    OUTPUT "${source}"
    COMMAND "${CMAKE_COMMAND}" "-DOUTPUT=${source}" -DFUNCTION=${function}
            "-DFILES=${_arg}" -P "${PROJECT_SOURCE_DIR}/cmake/EmbedFiles.cmake"
    DEPENDS ${inputs} "${PROJECT_SOURCE_DIR}/cmake/EmbedFiles.cmake"
    COMMENT "${comment}"
    VERBATIM)
endfunction()

# The default themes and fonts, compiled into gui_core (TACHYON_EMBED_RESOURCES).
set(_tachyon_embedded_resources
  themes/dark.css
  themes/light.css
  themes/styles.css
  fonts/Inter/Inter-Regular.ttf
  fonts/Inter/Inter-Medium.ttf
  fonts/Inter/Inter-SemiBold.ttf
  fonts/Inter/Inter-Bold.ttf
  fonts/Inter/Inter-Italic.ttf
  fonts/Inter/Inter-BoldItalic.ttf
  fonts/JetBrainsMono/JetBrainsMono-Regular.ttf
  fonts/JetBrainsMono/JetBrainsMono-Bold.ttf)
set(_tachyon_resource_entries "")
set(_tachyon_resource_inputs "")
if(TACHYON_EMBED_RESOURCES)
  foreach(_resource IN LISTS _tachyon_embedded_resources)
    list(APPEND _tachyon_resource_entries "${_resource}=${PROJECT_SOURCE_DIR}/workdirectory/${_resource}")
    list(APPEND _tachyon_resource_inputs "${PROJECT_SOURCE_DIR}/workdirectory/${_resource}")
  endforeach()
endif()
set(_tachyon_resources_source "${PROJECT_BINARY_DIR}/generated/gui_core/gui_embedded_resources.cpp")
tachyon_embed_files("${_tachyon_resources_source}" EmbeddedResourceFiles "${_tachyon_resource_entries}"
                    "${_tachyon_resource_inputs}" "Compiling the default themes and fonts into gui_core")

add_library(gui_core STATIC ${GUI_FILES} "${_tachyon_resources_source}")
source_group("Generated" FILES "${_tachyon_resources_source}")

# Version header, generated from the project version.
configure_file(gui_core/gui_version.h.in "${PROJECT_BINARY_DIR}/generated/gui_core/gui_version.h" @ONLY)

target_include_directories(gui_core PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
  $<BUILD_INTERFACE:${PROJECT_BINARY_DIR}/generated>
  $<INSTALL_INTERFACE:include>)
source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR}/.. FILES ${GUI_FILES})

target_link_libraries(gui_core PRIVATE skribidi nanosvg)
# nanosvg is header-only, included from the third-party cache, whose headers the build
# doesn't track: the one file that compiles it is rebuilt when the cache's copy changes.
if(EXISTS "${TACHYON_TP_INSTALL}/include/nanosvg/nanosvg.h")
  set_source_files_properties(${CMAKE_CURRENT_SOURCE_DIR}/gui_core/text/skribidi/internal/nanosvg_bridge.cpp
    PROPERTIES OBJECT_DEPENDS "${TACHYON_TP_INSTALL}/include/nanosvg/nanosvg.h")
endif()

# ---- Backends ---------------------------------------------------------------
# Each backend is a library of its own, so an app that brings its own links none of them,
# nor their third-party libraries. gui_backend_default links the ones built and registers
# them with gui_core before main.

set(TACHYON_BACKEND_TARGETS "")

# tachyon_add_backend(<target> <shader function> <shader list var> <files>...)
# A static backend library on gui_core, with the shaders in <shader list var> compiled in as
# tachyon::detail::<shader function>() when the list isn't empty.
function(tachyon_add_backend target shader_function shader_list)
  set(_files ${ARGN})
  set(_sources ${_files})
  if(shader_function AND NOT "${${shader_list}}" STREQUAL "")
    set(_entries "")
    foreach(_shader IN LISTS ${shader_list})
      get_filename_component(_shader_name "${_shader}" NAME)
      list(APPEND _entries "${_shader_name}=${_shader}")
    endforeach()
    set(_shaders_source "${PROJECT_BINARY_DIR}/generated/${target}/${target}_shaders.cpp")
    tachyon_embed_files("${_shaders_source}" ${shader_function} "${_entries}" "${${shader_list}}"
                        "Compiling the shaders into ${target}")
    list(APPEND _sources "${_shaders_source}")
    source_group("Generated" FILES "${_shaders_source}")
  endif()
  add_library(${target} STATIC ${_sources})
  add_library(TachyonUI::${target} ALIAS ${target})
  source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR}/.. FILES ${_files})
  target_link_libraries(${target} PUBLIC gui_core)
  if(APPLE)
    # Automatic reference counting for the Objective-C objects.
    target_compile_options(${target} PRIVATE $<$<COMPILE_LANGUAGE:OBJCXX>:-fobjc-arc>)
  endif()
  tachyon_apply_compile_options(${target})
  tachyon_precompile_headers(${target} <algorithm> <array> <cmath> <functional> <memory> <span> <string> <string_view> <unordered_map> <unordered_set> <vector>)
  set_target_properties(${target} PROPERTIES FOLDER "Backends")
  set(TACHYON_BACKEND_TARGETS ${TACHYON_BACKEND_TARGETS} ${target} PARENT_SCOPE)
endfunction()

# The Vulkan backend (TACHYON_VULKAN).
if(TACHYON_VULKAN)
  tachyon_add_backend(gui_backend_vulkan VulkanShaderFiles TACHYON_SHADER_FILES_VULKAN
    gui_core/graphics/vulkan/vk_defaults.h

    gui_core/graphics/vulkan/vk_descriptors.cpp
    gui_core/graphics/vulkan/vk_descriptors.h

    gui_core/graphics/vulkan/vk_device_context.cpp
    gui_core/graphics/vulkan/vk_device_context.h

    gui_core/graphics/vulkan/vk_graphics_context.cpp
    gui_core/graphics/vulkan/vk_graphics_context.h

    gui_core/graphics/vulkan/vk_image.h
    gui_core/graphics/vulkan/vk_images.cpp
    gui_core/graphics/vulkan/vk_images.h

    gui_core/graphics/vulkan/vk_initializers.cpp
    gui_core/graphics/vulkan/vk_initializers.h

    gui_core/graphics/vulkan/vk_meshes.h

    gui_core/graphics/vulkan/vk_pipelines.cpp
    gui_core/graphics/vulkan/vk_pipelines.h


    gui_core/graphics/vulkan/vk_rhi.cpp
    gui_core/graphics/vulkan/vk_rhi.h

    gui_core/graphics/vulkan/vk_text_atlas_manager.cpp
    gui_core/graphics/vulkan/vk_text_atlas_manager.h

    gui_core/graphics/vulkan/vk_types.h

    gui_core/graphics/vulkan/vk_upload_worker.cpp
    gui_core/graphics/vulkan/vk_upload_worker.h

    gui_core/graphics/vulkan/vk_window_context.cpp
    gui_core/graphics/vulkan/vk_window_context.h)
  # vma and the Vulkan headers are PUBLIC because the public device-context headers
  # expose Vulkan and VMA types (host-provided device). Everything else is an
  # implementation detail of the static library.
  target_link_libraries(gui_backend_vulkan
    PUBLIC  vma Vulkan::Headers
    PRIVATE Vulkan::Vulkan vkbootstrap)
  option(TACHYON_VMA_IMPLEMENTATION "Compile VMA's implementation into gui_backend_vulkan; off when the host links its own VMA" ON)
  target_compile_definitions(gui_backend_vulkan
    PUBLIC  TACHYON_VULKAN=1
    PRIVATE TACHYON_VMA_IMPLEMENTATION=$<BOOL:${TACHYON_VMA_IMPLEMENTATION}>)
endif()

# The Direct3D 12 backend (TACHYON_D3D12, Windows).
if(TACHYON_D3D12)
  tachyon_add_backend(gui_backend_d3d12 D3D12ShaderFiles TACHYON_SHADER_FILES_D3D12
    gui_core/graphics/d3d12/d3d12_common.h
    gui_core/graphics/d3d12/d3d12_device.cpp
    gui_core/graphics/d3d12/d3d12_device.h
    gui_core/graphics/d3d12/d3d12_graphics_context.cpp
    gui_core/graphics/d3d12/d3d12_graphics_context.h
    gui_core/graphics/d3d12/d3d12_rhi.cpp
    gui_core/graphics/d3d12/d3d12_rhi.h
    gui_core/graphics/d3d12/d3d12_window_context.cpp
    gui_core/graphics/d3d12/d3d12_window_context.h)
  target_link_libraries(gui_backend_d3d12 PRIVATE d3d12 dxgi d3d12ma)
  target_compile_definitions(gui_backend_d3d12 PUBLIC TACHYON_D3D12=1)
endif()

# The SDL GPU backend (TACHYON_SDLGPU), on SDL's own library.
if(TACHYON_SDLGPU)
  tachyon_add_backend(gui_backend_sdlgpu SDLGPUShaderFiles TACHYON_SHADER_FILES_SDLGPU
    gui_core/graphics/sdlgpu/sdlgpu_device.cpp
    gui_core/graphics/sdlgpu/sdlgpu_device.h
    gui_core/graphics/sdlgpu/sdlgpu_graphics_context.cpp
    gui_core/graphics/sdlgpu/sdlgpu_graphics_context.h
    gui_core/graphics/sdlgpu/sdlgpu_rhi.cpp
    gui_core/graphics/sdlgpu/sdlgpu_rhi.h
    gui_core/graphics/sdlgpu/sdlgpu_window_context.cpp
    gui_core/graphics/sdlgpu/sdlgpu_window_context.h)
  # Its Vulkan options (SDL_GPUVulkanOptions) are Vulkan's feature structs: the headers only.
  # SDL's headers are PUBLIC, as the public SDL GPU header holds SDL's types
  # (SDLGPUSceneRender, the host's device and textures).
  target_link_libraries(gui_backend_sdlgpu PUBLIC SDL3::Headers PRIVATE ${TACHYON_SDL_TARGET})
  if(TARGET Vulkan::Headers)
    target_link_libraries(gui_backend_sdlgpu PRIVATE Vulkan::Headers)
  else()
    target_include_directories(gui_backend_sdlgpu SYSTEM PRIVATE
      $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/third_party/SDL/src/video/khronos>)
  endif()
  target_compile_definitions(gui_backend_sdlgpu PUBLIC TACHYON_SDLGPU=1)
endif()

# The Metal backend (TACHYON_METAL, macOS), in Objective-C++.
if(TACHYON_METAL)
  tachyon_add_backend(gui_backend_metal MetalShaderFiles TACHYON_SHADER_FILES_METAL
    gui_core/graphics/metal/metal_device.h
    gui_core/graphics/metal/metal_device.mm
    gui_core/graphics/metal/metal_graphics_context.h
    gui_core/graphics/metal/metal_graphics_context.mm
    gui_core/graphics/metal/metal_rhi.h
    gui_core/graphics/metal/metal_rhi.mm
    gui_core/graphics/metal/metal_window_context.h
    gui_core/graphics/metal/metal_window_context.mm)
  # PUBLIC: the static library's users link them too.
  target_link_libraries(gui_backend_metal PUBLIC
    "-framework Metal" "-framework QuartzCore" "-framework AppKit" "-framework Foundation")
  target_compile_definitions(gui_backend_metal PUBLIC TACHYON_METAL=1)
endif()

# The SDL window backend and clipboard (TACHYON_SDL). It makes the windows' surfaces for the
# graphics backends built, so it links them.
if(TACHYON_SDL)
  set(_tachyon_sdl_files
    gui_core/windows/sdl/gui_window_backend_sdl.cpp
    gui_core/windows/sdl/gui_window_backend_sdl.h
    gui_core/windows/sdl/gui_sdl_clipboard.cpp
    gui_core/windows/sdl/gui_sdl_clipboard.h)
  if(TACHYON_VULKAN)
    list(APPEND _tachyon_sdl_files
      gui_core/windows/sdl/gui_window_backend_sdl_vulkan.cpp
      gui_core/windows/sdl/gui_window_backend_sdl_vulkan.h)
  endif()
  if(APPLE)
    list(APPEND _tachyon_sdl_files
      gui_core/windows/sdl/gui_window_backend_sdl_cocoa.h
      gui_core/windows/sdl/gui_window_backend_sdl_cocoa.mm)
  endif()
  tachyon_add_backend(gui_backend_sdl "" "" ${_tachyon_sdl_files})
  target_link_libraries(gui_backend_sdl PRIVATE ${TACHYON_SDL_TARGET})
  foreach(_graphics gui_backend_vulkan gui_backend_sdlgpu gui_backend_metal)
    if(TARGET ${_graphics})
      target_link_libraries(gui_backend_sdl PUBLIC ${_graphics})
    endif()
  endforeach()
  if(APPLE)   # the cursor size from the universal-access preferences; the windows' views
    target_link_libraries(gui_backend_sdl PUBLIC
      "-framework CoreFoundation" "-framework AppKit" "-framework Foundation")
  endif()
  target_compile_definitions(gui_backend_sdl PUBLIC TACHYON_SDL=1)
endif()

# The backends built, registered before main: an object library, so its one file is always
# linked into the program (a static library's would be dropped, as nothing calls into it).
# CMake adds an object library's objects only to the targets that link it directly.
add_library(gui_backend_default OBJECT gui_backend_default/gui_backend_default.cpp)
add_library(TachyonUI::gui_backend_default ALIAS gui_backend_default)
target_link_libraries(gui_backend_default PUBLIC gui_core ${TACHYON_BACKEND_TARGETS})
# The graphics backends and the SDL backend built, 0 or 1 each, for code that uses one only
# when it's there.
target_compile_definitions(gui_backend_default PUBLIC
  TACHYON_VULKAN=$<BOOL:${TACHYON_VULKAN}>
  TACHYON_D3D12=$<BOOL:${TACHYON_D3D12}>
  TACHYON_METAL=$<BOOL:${TACHYON_METAL}>
  TACHYON_SDLGPU=$<BOOL:${TACHYON_SDLGPU}>
  TACHYON_SDL=$<BOOL:${TACHYON_SDL}>)
tachyon_apply_compile_options(gui_backend_default)
set_target_properties(gui_backend_default PROPERTIES FOLDER "Backends")
list(APPEND TACHYON_BACKEND_TARGETS gui_backend_default)


#target_precompile_headers(gui_core PUBLIC <optional> <string> <vector> <unordered_map> <memory> )


# GUI Controls - Widget toolkit library (controls, fields, frame handling, menu manager)
list(APPEND GUI_CONTROLS_FILES
  gui_controls/gui_application.h
  gui_controls/gui_application_internal.h
  gui_controls/gui_application.cpp
  gui_controls/gui_content.h
  gui_controls/gui_widget_state_types.h
  gui_controls/gui_menu_manager.h
  gui_controls/gui_menu_manager.cpp

  gui_controls/subsystems/gui_subsystem_state.h

  gui_controls/subsystems/gui_label_group_subsystem.h
  gui_controls/subsystems/gui_label_group_subsystem.cpp

  gui_controls/subsystems/gui_button_group_subsystem.h
  gui_controls/subsystems/gui_button_group_subsystem.cpp

  gui_controls/subsystems/gui_swatch_styles.h


  gui_controls/subsystems/gui_reorderable_subsystem.h
  gui_controls/subsystems/gui_reorderable_subsystem.cpp

  gui_controls/subsystems/gui_ui_cache_subsystem.h
  gui_controls/subsystems/gui_ui_cache_subsystem.cpp



  gui_controls/gui_theme.h
  gui_controls/gui_theme.cpp

  gui_controls/gui_default_handlers.h
  gui_controls/gui_default_handlers.cpp
  gui_controls/gui_sizer_handlers.cpp
  gui_controls/gui_label_handlers.cpp

  gui_controls/gui_type_dimensions.h

  gui_controls/gui_tooltip_manager.h
  gui_controls/gui_tooltip_manager.cpp
  
  gui_controls/gui_label_binding.h
  gui_controls/gui_label_binding.cpp

  gui_controls/gui_transition_manager.h
  gui_controls/gui_transition_manager.cpp



  gui_controls/controls.cpp
  gui_controls/controls_box_fields.cpp
  gui_controls/controls_menus.cpp
  gui_controls/controls_tooltips_menus.cpp
  gui_controls/controls_reorderable.cpp
  gui_controls/controls_scrollbar.cpp
  gui_controls/controls_tabs.cpp
  gui_controls/gui_ui_state.cpp
  gui_controls/controls_toolbar_dock.h
  gui_controls/gui_tab_types.h
  gui_controls/controls_toolbar_dock.cpp
)

add_library(gui_controls STATIC ${GUI_CONTROLS_FILES})

# The same names as the installed package, for a host that adds this project.
add_library(TachyonUI::gui_core ALIAS gui_core)
add_library(TachyonUI::gui_controls ALIAS gui_controls)

# Dialogs: message boxes, toasts and banners, and progress. An extension on gui_controls: its
# controls are free functions that take the application.
set(GUI_DIALOGS_FILES
  gui_dialogs/gui_dialogs.h
  gui_dialogs/gui_dialogs_internal.h
  gui_dialogs/gui_dialogs.cpp
  gui_dialogs/gui_message_dialog_types.h
  gui_dialogs/gui_message_dialog.cpp
  gui_dialogs/gui_notification_types.h
  gui_dialogs/gui_notifications.cpp
  gui_dialogs/gui_progress_types.h
  gui_dialogs/gui_progress.cpp)
add_library(gui_dialogs STATIC ${GUI_DIALOGS_FILES})
add_library(TachyonUI::gui_dialogs ALIAS gui_dialogs)
source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR}/.. FILES ${GUI_DIALOGS_FILES})
target_link_libraries(gui_dialogs PUBLIC gui_controls)

# Curves: the curve field and its editor, and plots. An extension on gui_controls.
set(GUI_CURVES_FILES
  gui_curves/gui_curves.h
  gui_curves/gui_curves.cpp
  gui_curves/gui_curve_types.h
  gui_curves/gui_curve_helpers.cpp
  gui_curves/controls_curve.cpp
  gui_curves/gui_plot_types.h
  gui_curves/gui_plot_grid_internal.h
  gui_curves/gui_plot_helpers.cpp
  gui_curves/controls_plot.cpp)
add_library(gui_curves STATIC ${GUI_CURVES_FILES})
add_library(TachyonUI::gui_curves ALIAS gui_curves)
source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR}/.. FILES ${GUI_CURVES_FILES})
target_link_libraries(gui_curves PUBLIC gui_controls)

# Color: the color field and picker, the gradient field and editor, the shadow field. An
# extension on gui_controls.
set(GUI_COLOR_FILES
  gui_color/gui_color.h
  gui_color/gui_color.cpp
  gui_color/gui_color_state.h
  gui_color/controls_color_internal.h
  gui_color/controls_color.cpp
  gui_color/controls_gradient.cpp)
add_library(gui_color STATIC ${GUI_COLOR_FILES})
add_library(TachyonUI::gui_color ALIAS gui_color)
source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR}/.. FILES ${GUI_COLOR_FILES})
target_link_libraries(gui_color PUBLIC gui_controls)

# Views: list, tree and grid views, tables, the settings panel. An extension on gui_controls.
set(GUI_VIEWS_FILES
  gui_views/gui_views.h
  gui_views/gui_views.cpp
  gui_views/gui_table_types.h
  gui_views/gui_tree_grid_types.h
  gui_views/gui_tree_utils.h
  gui_views/gui_table_helpers.h
  gui_views/gui_table_helpers.cpp
  gui_views/controls_table_internal.h
  gui_views/controls_table.cpp
  gui_views/controls_table_cells.cpp
  gui_views/controls_table_handlers.cpp
  gui_views/controls_table_virtual.cpp
  gui_views/controls_tree_list.cpp
  gui_views/controls_grid_view.cpp
  gui_views/controls_settings.cpp)
add_library(gui_views STATIC ${GUI_VIEWS_FILES})
add_library(TachyonUI::gui_views ALIAS gui_views)
source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR}/.. FILES ${GUI_VIEWS_FILES})
target_link_libraries(gui_views PUBLIC gui_controls)

# Nodes: the node view and state machines. An extension on gui_controls.
set(GUI_NODES_FILES
  gui_nodes/gui_nodes.h
  gui_nodes/gui_nodes.cpp
  gui_nodes/gui_node_view_types.h
  gui_nodes/gui_node_view_helpers.h
  gui_nodes/gui_node_view_helpers.cpp
  gui_nodes/controls_node_view.cpp)
add_library(gui_nodes STATIC ${GUI_NODES_FILES})
add_library(TachyonUI::gui_nodes ALIAS gui_nodes)
source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR}/.. FILES ${GUI_NODES_FILES})
target_link_libraries(gui_nodes PUBLIC gui_controls)

# Docking: docked and floating panels, documents and layout presets. An extension on
# gui_controls; it hooks into the frame (GUIApplication::OnFrameStage).
set(GUI_DOCKING_FILES
  gui_docking/gui_docking.h
  gui_docking/gui_docking.cpp
  gui_docking/gui_docking_internal.h
  gui_docking/gui_docking_types.h
  gui_docking/gui_dock_node.h
  gui_docking/gui_dock_node.cpp
  gui_docking/gui_layout_presets.h
  gui_docking/gui_layout_presets.cpp
  gui_docking/gui_docking_state.cpp
  gui_docking/controls_docking.cpp
  gui_docking/controls_documents.cpp)
add_library(gui_docking STATIC ${GUI_DOCKING_FILES})
add_library(TachyonUI::gui_docking ALIAS gui_docking)
source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR}/.. FILES ${GUI_DOCKING_FILES})
target_link_libraries(gui_docking PUBLIC gui_controls)

# Where GUIApplication::SetResourceRoot finds the resources in this build; the
# installed package defines it for its own folder.
target_compile_definitions(gui_controls INTERFACE
  $<BUILD_INTERFACE:TACHYON_RESOURCE_DIR="${TACHYON_BUILD_RESOURCE_DIR}">)

target_include_directories(gui_controls PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
  $<INSTALL_INTERFACE:include>)
source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR}/.. FILES ${GUI_CONTROLS_FILES})

target_link_libraries(gui_controls PUBLIC gui_core)


tachyon_apply_compile_options(gui_core)
tachyon_apply_compile_options(gui_controls)
tachyon_apply_compile_options(gui_dialogs)
tachyon_apply_compile_options(gui_curves)
tachyon_apply_compile_options(gui_color)
tachyon_apply_compile_options(gui_views)
tachyon_apply_compile_options(gui_nodes)
tachyon_apply_compile_options(gui_docking)
tachyon_precompile_headers(gui_core <algorithm> <array> <cmath> <functional> <memory> <span> <string> <string_view> <unordered_map> <unordered_set> <vector>)
tachyon_precompile_headers(gui_controls <algorithm> <array> <cmath> <functional> <memory> <span> <string> <string_view> <unordered_map> <unordered_set> <vector> <gui_controls/gui_application.h>)
set_target_properties(gui_core gui_controls gui_dialogs gui_curves gui_color gui_views gui_nodes gui_docking PROPERTIES FOLDER "Core")

# For the install rules and the package.
set(TACHYON_BACKEND_TARGETS ${TACHYON_BACKEND_TARGETS} PARENT_SCOPE)
