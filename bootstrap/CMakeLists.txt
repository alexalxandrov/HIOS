cmake_minimum_required(VERSION 3.10)
include(${SEL4_TUTORIALS_DIR}/settings.cmake)
sel4_tutorials_regenerate_tutorial(${CMAKE_CURRENT_SOURCE_DIR})

project(hios-bootstrap C ASM)

find_package(seL4 REQUIRED)
find_package(elfloader-tool REQUIRED)
find_package(musllibc REQUIRED)
find_package(util_libs REQUIRED)
find_package(seL4_libs REQUIRED)

sel4_import_kernel()
elfloader_import_project()
musllibc_setup_build_environment_with_sel4runtime()
sel4_import_libsel4()
util_libs_import_libraries()
sel4_libs_import_libraries()

add_executable(hios-bootstrap src/main.c)
target_compile_options(hios-bootstrap PRIVATE -Wall -Wextra -Werror)
target_link_libraries(hios-bootstrap
    sel4
    muslc utils
    sel4muslcsys sel4platsupport sel4utils sel4debug)

include(rootserver)
DeclareRootserver(hios-bootstrap)

include(simulation)
GenerateSimulateScript()

# Build the child payload as an independent freestanding ELF. It is not
# linked into the root task; the root task will later validate and load it.
add_executable(hios-child-payload child/payload.c)
target_link_libraries(hios-child-payload PRIVATE sel4 sel4_autoconf)
target_compile_options(hios-child-payload PRIVATE
    -Wall -Wextra -Werror
    -ffreestanding -fno-stack-protector -fno-pie -fno-pic
    -fno-asynchronous-unwind-tables -fno-unwind-tables
    -fno-builtin -fomit-frame-pointer -mno-red-zone)
target_link_options(hios-child-payload PRIVATE
    -nostdlib -static -no-pie
    -Wl,-T,${CMAKE_CURRENT_SOURCE_DIR}/child/child.ld
    -Wl,-e,hios_child_entry
    -Wl,--build-id=none
    -Wl,-z,noexecstack
    -Wl,--no-dynamic-linker
    -Wl,--fatal-warnings)
set_target_properties(hios-child-payload PROPERTIES SUFFIX ".elf")
