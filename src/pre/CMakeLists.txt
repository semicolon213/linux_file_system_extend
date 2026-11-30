add_library(filescope_pre STATIC pre.cpp)
target_include_directories(filescope_pre PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(filescope_pre PUBLIC filescope_core PRIVATE PkgConfig::GLIBMM)
filescope_configure_target(filescope_pre)
