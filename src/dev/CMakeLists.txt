add_library(filescope_dev STATIC dev.cpp git.cpp parse.cpp)
target_include_directories(filescope_dev PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(filescope_dev PUBLIC filescope_core PkgConfig::GIOMM PkgConfig::SIGC)
filescope_configure_target(filescope_dev)
