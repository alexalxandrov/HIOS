cmake_minimum_required(VERSION 3.16)
project(hios_input_core C)
add_library(hios-input-core STATIC
  src/hios_input.c
  src/hios_input_hid_boot.c)
target_include_directories(hios-input-core PUBLIC include)
target_compile_features(hios-input-core PUBLIC c_std_11)
target_compile_options(hios-input-core PRIVATE -Wall -Wextra -Werror -Wpedantic)
include(CTest)
if(BUILD_TESTING)
  add_executable(hios-input-core-test
    ../../tests/c/hios_input_test.c
    src/hios_input.c)
  target_include_directories(hios-input-core-test PRIVATE include)
  target_compile_options(hios-input-core-test PRIVATE -Wall -Wextra -Werror -Wpedantic)
  add_test(NAME hios-input-core COMMAND hios-input-core-test)

  add_executable(hios-input-hid-boot-test
    ../../tests/c/hios_input_hid_boot_test.c
    src/hios_input.c
    src/hios_input_hid_boot.c)
  target_include_directories(hios-input-hid-boot-test PRIVATE include)
  target_compile_options(hios-input-hid-boot-test PRIVATE -Wall -Wextra -Werror -Wpedantic)
  add_test(NAME hios-input-hid-boot COMMAND hios-input-hid-boot-test)
endif()
