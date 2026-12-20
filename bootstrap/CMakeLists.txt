cmake_minimum_required(VERSION 3.10)
include(${SEL4_TUTORIALS_DIR}/settings.cmake)
sel4_tutorials_regenerate_tutorial(${CMAKE_CURRENT_SOURCE_DIR})

project(hios-bootstrap C ASM)

sel4_tutorials_setup_roottask_tutorial_environment()

add_executable(hios-bootstrap src/main.c)
target_compile_options(hios-bootstrap PRIVATE -Wall -Wextra -Werror)
target_link_libraries(hios-bootstrap
    sel4
    muslc utils sel4tutorials
    sel4runtime sel4muslcsys sel4platsupport sel4utils sel4debug)

include(rootserver)
DeclareRootserver(hios-bootstrap)
