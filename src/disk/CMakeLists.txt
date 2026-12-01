find_package(Threads REQUIRED)
add_library(filescope_disk STATIC disk.cpp mounts.cpp treemap.cpp)
target_include_directories(filescope_disk PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(filescope_disk PUBLIC filescope_core PkgConfig::GLIBMM PkgConfig::SIGC
                                    PRIVATE Threads::Threads)
filescope_configure_target(filescope_disk)
