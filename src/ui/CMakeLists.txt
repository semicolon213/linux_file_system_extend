add_library(filescope_ui STATIC ui.cpp change_panel.cpp disk_view.cpp git_view.cpp
                                organize_dialog.cpp preview.cpp tray.cpp)
target_include_directories(filescope_ui PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(filescope_ui
  PUBLIC PkgConfig::GTKMM
  PRIVATE filescope_core filescope_job filescope_fs filescope_mon filescope_nav filescope_dash
          filescope_diff filescope_his filescope_search filescope_trash filescope_pre filescope_disk
          filescope_dev filescope_automation
          PkgConfig::AYATANA)
if(TARGET filescope_arc)
  target_link_libraries(filescope_ui PRIVATE filescope_arc filescope_opt_libarchive)
endif()
foreach(feature gtksourceview poppler vte)
  if(TARGET filescope_opt_${feature})
    target_link_libraries(filescope_ui PRIVATE filescope_opt_${feature})
  endif()
endforeach()
if(TARGET filescope_opt_vte)
  target_sources(filescope_ui PRIVATE terminal_panel.cpp)
endif()
filescope_configure_target(filescope_ui)

foreach(state active paused warning)
  configure_file(icons/filescope-${state}-symbolic.svg
                 ${PROJECT_BINARY_DIR}/tray-icons/filescope-${state}-symbolic.svg COPYONLY)
endforeach()
