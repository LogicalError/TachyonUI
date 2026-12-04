# The tutorial's app (docs/tutorial.md). The tests build my_app.cpp too, to check the
# tutorial's panels behave as it says.
tachyon_add_example(my_app main.cpp my_app.cpp my_app.h LIBS gui_docking)
