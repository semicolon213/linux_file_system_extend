add_library(filescope_automation STATIC automation.cpp)
target_include_directories(filescope_automation PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(filescope_automation PUBLIC filescope_core filescope_job filescope_fs
                                                  PkgConfig::GLIBMM)
filescope_configure_target(filescope_automation)
