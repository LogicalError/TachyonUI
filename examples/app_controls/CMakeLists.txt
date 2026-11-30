# App-level parts the examples build on, which belong to one kind of app rather than the
# library: the file system, file icons and thumbnails of the showcase's Files panel.
add_library(tachyon_app_controls STATIC
  gui_file_system.h
  gui_file_system.cpp
  gui_file_icons.h
  gui_file_icons.cpp
  gui_file_thumbnails.h
  gui_file_thumbnails.cpp)
# Included as <app_controls/...>.
target_include_directories(tachyon_app_controls PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_link_libraries(tachyon_app_controls PUBLIC gui_core)
tachyon_apply_compile_options(tachyon_app_controls)
set_target_properties(tachyon_app_controls PROPERTIES FOLDER "Examples")
