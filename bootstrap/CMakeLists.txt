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
# The initial task uses a writable stack; it must not request an executable one.
target_link_options(hios-bootstrap PRIVATE -Wl,-z,noexecstack)
target_link_libraries(hios-bootstrap
    sel4
    muslc utils
    sel4muslcsys sel4platsupport sel4utils sel4debug)

include(rootserver)
DeclareRootserver(hios-bootstrap)

include(simulation)
GenerateSimulateScript()

# Build the child payload as an independent freestanding ELF. Its subdirectory
# uses an isolated C linker rule so the tutorial's root-task CRT is not injected.
# The root task will later validate and load this image.
add_subdirectory(child)
