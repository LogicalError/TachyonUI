# App-level parts the examples build on, which belong to one kind of app rather than the
# library: the file system, file icons and thumbnails of the showcase's Files panel, and a
# timeline and a 3D viewport, written on the library's public API. Their styles are in
# themes/app_controls.css.
add_library(tachyon_app_controls STATIC
  gui_app_controls.h
  gui_app_controls.cpp
  gui_timeline_types.h
  gui_timeline_internal.h
  gui_timeline_helpers.cpp
  controls_timeline.cpp
  controls_timeline_editor.cpp
  gui_viewport_types.h
  gui_viewport_helpers.cpp
  controls_viewport.cpp
  gui_file_system.h
  gui_file_system.cpp
  gui_file_icons.h
  gui_file_icons.cpp
  gui_file_thumbnails.h
  gui_file_thumbnails.cpp)
# Included as <app_controls/...>.
target_include_directories(tachyon_app_controls PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_link_libraries(tachyon_app_controls PUBLIC gui_controls)
tachyon_apply_compile_options(tachyon_app_controls)
set_target_properties(tachyon_app_controls PROPERTIES FOLDER "Examples")
