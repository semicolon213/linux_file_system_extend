add_library(filescope_arc STATIC arc.cpp document.cpp)
target_include_directories(filescope_arc PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(filescope_arc PUBLIC filescope_core PkgConfig::GIOMM
                      PRIVATE PkgConfig::GLIBMM filescope_opt_libarchive)
filescope_configure_target(filescope_arc)
