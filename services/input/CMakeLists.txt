cmake_minimum_required(VERSION 3.16)
project(hios_input_core C)
add_library(hios-input-core STATIC
  src/hios_input.c
  src/hios_input_hid_boot.c
  src/hios_input_ps2.c
  src/hios_input_i8042.c
  src/hios_input_i2c_hid.c
  src/hios_input_i2c_dw.c
  src/hios_input_i2c_hid_transport.c
  src/hios_input_i2c_hid_touch.c)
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

  add_executable(hios-input-ps2-test
    ../../tests/c/hios_input_ps2_test.c
    src/hios_input.c
    src/hios_input_ps2.c
    src/hios_input_i8042.c)
  target_include_directories(hios-input-ps2-test PRIVATE include)
  target_compile_options(hios-input-ps2-test PRIVATE -Wall -Wextra -Werror -Wpedantic)
  add_test(NAME hios-input-ps2 COMMAND hios-input-ps2-test)

  add_executable(hios-input-i2c-hid-test
    ../../tests/c/hios_input_i2c_hid_test.c
    src/hios_input_i2c_hid.c)
  target_include_directories(hios-input-i2c-hid-test PRIVATE include)
  target_compile_options(hios-input-i2c-hid-test PRIVATE -Wall -Wextra -Werror -Wpedantic)
  add_test(NAME hios-input-i2c-hid COMMAND hios-input-i2c-hid-test)

  add_executable(hios-input-i2c-dw-test
    ../../tests/c/hios_input_i2c_dw_test.c
    src/hios_input_i2c_dw.c)
  target_include_directories(hios-input-i2c-dw-test PRIVATE include)
  target_compile_options(hios-input-i2c-dw-test PRIVATE -Wall -Wextra -Werror -Wpedantic)
  add_test(NAME hios-input-i2c-dw COMMAND hios-input-i2c-dw-test)

  add_executable(hios-input-i2c-hid-transport-test
    ../../tests/c/hios_input_i2c_hid_transport_test.c
    src/hios_input_i2c_hid_transport.c
    src/hios_input_i2c_hid.c
    src/hios_input_i2c_dw.c)
  target_include_directories(hios-input-i2c-hid-transport-test PRIVATE include)
  target_compile_options(hios-input-i2c-hid-transport-test PRIVATE -Wall -Wextra -Werror -Wpedantic)
  add_test(NAME hios-input-i2c-hid-transport COMMAND hios-input-i2c-hid-transport-test)

  add_executable(hios-input-i2c-hid-touch-test
    ../../tests/c/hios_input_i2c_hid_touch_test.c
    src/hios_input_i2c_hid_touch.c
    src/hios_input_i2c_hid.c
    src/hios_input.c)
  target_include_directories(hios-input-i2c-hid-touch-test PRIVATE include)
  target_compile_options(hios-input-i2c-hid-touch-test PRIVATE -Wall -Wextra -Werror -Wpedantic)
  add_test(NAME hios-input-i2c-hid-touch COMMAND hios-input-i2c-hid-touch-test)
endif()
