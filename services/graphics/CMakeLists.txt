cmake_minimum_required(VERSION 3.16)
project(hios_graphics_core C)
find_package(Python3 COMPONENTS Interpreter REQUIRED)

set(HIOS_INTER_FONT_GENERATED
  ${CMAKE_CURRENT_BINARY_DIR}/hios_gfx_font_inter_generated.c)
add_custom_command(
  OUTPUT ${HIOS_INTER_FONT_GENERATED}
  COMMAND ${Python3_EXECUTABLE}
    ${CMAKE_CURRENT_SOURCE_DIR}/../../tools/generate_hios_inter_font.py
    --font ${CMAKE_CURRENT_SOURCE_DIR}/../../assets/fonts/InterVariable.ttf
    --output ${HIOS_INTER_FONT_GENERATED}
  DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/../../tools/generate_hios_inter_font.py
    ${CMAKE_CURRENT_SOURCE_DIR}/../../assets/fonts/InterVariable.ttf
  VERBATIM)

add_library(hios-graphics-core STATIC
  ${HIOS_INTER_FONT_GENERATED}
  src/hios_graphics.c
  src/hios_glass.c
  src/hios_gfx_damage.c
  src/hios_gfx_scene.c
  src/hios_gfx_window_chrome.c
  src/hios_gfx_icon.c
  src/hios_gfx_dock.c
  src/hios_gfx_menubar.c
  src/hios_gfx_control_center.c
  src/hios_gfx_menu_popover.c
  src/hios_gfx_menu_controller.c
  src/hios_gfx_desktop_shell.c
  src/hios_gfx_wallpaper.c
  src/hios_gfx_launcher.c
  src/hios_display_service.c
  src/hios_gfx_coverage.c)
target_include_directories(hios-graphics-core PUBLIC include)
target_compile_features(hios-graphics-core PUBLIC c_std_11)
target_compile_options(hios-graphics-core PRIVATE -Wall -Wextra -Werror -Wpedantic)
include(CTest)
if(BUILD_TESTING)
  add_executable(hios-graphics-font-inter-test
    ../../tests/c/hios_gfx_font_inter_test.c)
  target_include_directories(hios-graphics-font-inter-test PRIVATE include)
  target_compile_options(hios-graphics-font-inter-test PRIVATE -Wall -Wextra -Werror -Wpedantic)
  target_link_libraries(hios-graphics-font-inter-test PRIVATE hios-graphics-core)
  add_test(NAME hios-graphics-font-inter COMMAND hios-graphics-font-inter-test)

  add_executable(hios-graphics-glass-workspace-test
    ../../tests/c/hios_gfx_glass_workspace_test.c)
  target_include_directories(hios-graphics-glass-workspace-test PRIVATE include)
  target_compile_options(hios-graphics-glass-workspace-test PRIVATE -Wall -Wextra -Werror -Wpedantic)
  target_link_libraries(hios-graphics-glass-workspace-test PRIVATE hios-graphics-core)
  add_test(NAME hios-graphics-glass-workspace COMMAND hios-graphics-glass-workspace-test)

  add_executable(hios-display-service-test
    ../../tests/c/hios_display_service_test.c
    src/hios_display_service.c
    src/hios_graphics.c)
  target_include_directories(hios-display-service-test PRIVATE include)
  target_compile_options(hios-display-service-test PRIVATE -Wall -Wextra -Werror -Wpedantic)
  add_test(NAME hios-display-service COMMAND hios-display-service-test)

  add_executable(hios-graphics-core-test
    ../../tests/c/hios_graphics_test.c
    src/hios_graphics.c
    src/hios_glass.c)
  target_include_directories(hios-graphics-core-test PRIVATE include)
  target_compile_options(hios-graphics-core-test PRIVATE -Wall -Wextra -Werror -Wpedantic)
  add_test(NAME hios-graphics-core COMMAND hios-graphics-core-test)

  add_executable(hios-graphics-damage-test
    ../../tests/c/hios_gfx_damage_test.c
    src/hios_gfx_damage.c
    src/hios_graphics.c)
  target_include_directories(hios-graphics-damage-test PRIVATE include)
  target_compile_options(hios-graphics-damage-test PRIVATE -Wall -Wextra -Werror -Wpedantic)
  add_test(NAME hios-graphics-damage COMMAND hios-graphics-damage-test)

  add_executable(hios-graphics-scene-test
    ../../tests/c/hios_gfx_scene_test.c
    src/hios_gfx_scene.c
    src/hios_gfx_window_chrome.c
    src/hios_gfx_damage.c
    src/hios_glass.c
    src/hios_graphics.c)
  target_include_directories(hios-graphics-scene-test PRIVATE include)
  target_compile_options(hios-graphics-scene-test PRIVATE -Wall -Wextra -Werror -Wpedantic)
  add_test(NAME hios-graphics-scene COMMAND hios-graphics-scene-test)

  add_executable(hios-graphics-window-chrome-test
    ../../tests/c/hios_gfx_window_chrome_test.c
    src/hios_gfx_window_chrome.c
    src/hios_glass.c
    src/hios_graphics.c)
  target_include_directories(hios-graphics-window-chrome-test PRIVATE include)
  target_compile_options(hios-graphics-window-chrome-test PRIVATE -Wall -Wextra -Werror -Wpedantic)
  add_test(NAME hios-graphics-window-chrome COMMAND hios-graphics-window-chrome-test)

  add_executable(hios-graphics-dock-test
    ../../tests/c/hios_gfx_dock_test.c
    src/hios_gfx_icon.c
    src/hios_gfx_dock.c
    src/hios_glass.c
    src/hios_graphics.c)
  target_include_directories(hios-graphics-dock-test PRIVATE include)
  target_compile_options(hios-graphics-dock-test PRIVATE -Wall -Wextra -Werror -Wpedantic)
  add_test(NAME hios-graphics-dock COMMAND hios-graphics-dock-test)

  add_executable(hios-graphics-icon-test
    ../../tests/c/hios_gfx_icon_test.c
    src/hios_gfx_icon.c
    src/hios_graphics.c)
  target_include_directories(hios-graphics-icon-test PRIVATE include)
  target_compile_options(hios-graphics-icon-test PRIVATE -Wall -Wextra -Werror -Wpedantic)
  add_test(NAME hios-graphics-icon COMMAND hios-graphics-icon-test)

  add_executable(hios-graphics-menubar-test
    ../../tests/c/hios_gfx_menubar_test.c
    src/hios_gfx_menubar.c
    src/hios_glass.c
    src/hios_graphics.c)
  target_include_directories(hios-graphics-menubar-test PRIVATE include)
  target_compile_options(hios-graphics-menubar-test PRIVATE -Wall -Wextra -Werror -Wpedantic)
  add_test(NAME hios-graphics-menubar COMMAND hios-graphics-menubar-test)

  add_executable(hios-graphics-control-center-test
    ../../tests/c/hios_gfx_control_center_test.c
    src/hios_gfx_control_center.c
    src/hios_glass.c
    src/hios_graphics.c)
  target_include_directories(hios-graphics-control-center-test PRIVATE include)
  target_compile_options(hios-graphics-control-center-test PRIVATE -Wall -Wextra -Werror -Wpedantic)
  add_test(NAME hios-graphics-control-center COMMAND hios-graphics-control-center-test)

  add_executable(hios-graphics-menu-popover-test
    ../../tests/c/hios_gfx_menu_popover_test.c
    src/hios_gfx_menu_popover.c
    src/hios_glass.c
    src/hios_graphics.c)
  target_include_directories(hios-graphics-menu-popover-test PRIVATE include)
  target_compile_options(hios-graphics-menu-popover-test PRIVATE -Wall -Wextra -Werror -Wpedantic)
  add_test(NAME hios-graphics-menu-popover COMMAND hios-graphics-menu-popover-test)

  add_executable(hios-graphics-menu-controller-test
    ../../tests/c/hios_gfx_menu_controller_test.c
    src/hios_gfx_menu_controller.c
    src/hios_gfx_menubar.c
    src/hios_gfx_menu_popover.c
    src/hios_glass.c
    src/hios_graphics.c)
  target_include_directories(hios-graphics-menu-controller-test PRIVATE include)
  target_compile_options(hios-graphics-menu-controller-test PRIVATE -Wall -Wextra -Werror -Wpedantic)
  add_test(NAME hios-graphics-menu-controller COMMAND hios-graphics-menu-controller-test)

  add_executable(hios-graphics-desktop-shell-test
    ../../tests/c/hios_gfx_desktop_shell_test.c
    src/hios_gfx_icon.c
    src/hios_gfx_desktop_shell.c
    src/hios_gfx_launcher.c
    src/hios_gfx_menu_controller.c
    src/hios_gfx_menubar.c
    src/hios_gfx_menu_popover.c
    src/hios_gfx_control_center.c
    src/hios_gfx_dock.c
    src/hios_gfx_scene.c
    src/hios_gfx_window_chrome.c
    src/hios_gfx_damage.c
    src/hios_gfx_wallpaper.c
    src/hios_glass.c
    src/hios_graphics.c)
  target_include_directories(hios-graphics-desktop-shell-test PRIVATE include)
  target_compile_options(hios-graphics-desktop-shell-test PRIVATE -Wall -Wextra -Werror -Wpedantic)
  add_test(NAME hios-graphics-desktop-shell COMMAND hios-graphics-desktop-shell-test)

  add_executable(hios-graphics-wallpaper-test
    ../../tests/c/hios_gfx_wallpaper_test.c
    src/hios_gfx_wallpaper.c
    src/hios_graphics.c)
  target_include_directories(hios-graphics-wallpaper-test PRIVATE include)
  target_compile_options(hios-graphics-wallpaper-test PRIVATE -Wall -Wextra -Werror -Wpedantic)
  add_test(NAME hios-graphics-wallpaper COMMAND hios-graphics-wallpaper-test)

  add_executable(hios-graphics-launcher-test
    ../../tests/c/hios_gfx_launcher_test.c
    src/hios_gfx_icon.c
    src/hios_gfx_launcher.c
    src/hios_glass.c
    src/hios_graphics.c)
  target_include_directories(hios-graphics-launcher-test PRIVATE include)
  target_compile_options(hios-graphics-launcher-test PRIVATE -Wall -Wextra -Werror -Wpedantic)
  add_test(NAME hios-graphics-launcher COMMAND hios-graphics-launcher-test)

  add_executable(hios-graphics-scene-chrome-test
    ../../tests/c/hios_gfx_scene_chrome_test.c
    src/hios_gfx_scene.c
    src/hios_gfx_window_chrome.c
    src/hios_gfx_damage.c
    src/hios_glass.c
    src/hios_graphics.c)
  target_include_directories(hios-graphics-scene-chrome-test PRIVATE include)
  target_compile_options(hios-graphics-scene-chrome-test PRIVATE -Wall -Wextra -Werror -Wpedantic)
  add_test(NAME hios-graphics-scene-chrome COMMAND hios-graphics-scene-chrome-test)


  add_executable(hios-graphics-coverage-test
    ../../tests/c/hios_gfx_coverage_test.c
    src/hios_gfx_coverage.c
    src/hios_graphics.c)
  target_include_directories(hios-graphics-coverage-test PRIVATE include)
  target_compile_options(hios-graphics-coverage-test PRIVATE -Wall -Wextra -Werror -Wpedantic)
  add_test(NAME hios-graphics-coverage COMMAND hios-graphics-coverage-test)


  add_executable(hios-graphics-a8-test
    ../../tests/c/hios_gfx_a8_test.c
    src/hios_graphics.c)
  target_include_directories(hios-graphics-a8-test PRIVATE include)
  target_compile_options(hios-graphics-a8-test PRIVATE -Wall -Wextra -Werror -Wpedantic)
  add_test(NAME hios-graphics-a8 COMMAND hios-graphics-a8-test)

  add_executable(hios-desktop-boot-test
    ../../tests/c/hios_desktop_boot_test.c
    ../../bootstrap/src/hios_desktop_boot.c)
  target_include_directories(hios-desktop-boot-test PRIVATE
    include
    ../../bootstrap/include
    ../../services/input/include)
  target_compile_options(hios-desktop-boot-test PRIVATE
    -Wall -Wextra -Werror -Wpedantic)
  target_link_libraries(hios-desktop-boot-test PRIVATE hios-graphics-core)
  add_test(NAME hios-desktop-boot COMMAND hios-desktop-boot-test)
endif()
