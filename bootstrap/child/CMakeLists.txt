# HIOS child payload uses a dedicated freestanding link rule.
#
# The tutorial's musllibc setup replaces CMAKE_C_LINK_EXECUTABLE globally and
# injects crt0.o/crti.o/crtn.o into every executable. That is correct for the
# root task but wrong for this independently entered ELF. Keep the override
# directory-local so the root task retains the normal seL4 runtime.
set(CMAKE_C_LINK_EXECUTABLE
    "<CMAKE_C_COMPILER> <FLAGS> <CMAKE_C_LINK_FLAGS> <LINK_FLAGS> <OBJECTS> -Wl,--start-group -lgcc -lgcc_eh <LINK_LIBRARIES> -Wl,--end-group -o <TARGET>")

add_executable(hios-child-payload payload.c hios_supervisor_state.c)
target_include_directories(hios-child-payload PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../include)
target_link_libraries(hios-child-payload PRIVATE sel4 sel4_autoconf)
target_compile_options(hios-child-payload PRIVATE
    -Wall -Wextra -Werror
    # Debug-first freestanding profile: retain assertions, full debug metadata
    # and frame chains. Runtime unwind tables/stack protector remain explicit
    # freestanding exceptions until HIOS has a trusted unwinder and canary seed.
    -Og -g3
    -ffreestanding -fno-stack-protector -fno-pie -fno-pic
    -fno-asynchronous-unwind-tables -fno-unwind-tables
    -fno-builtin -fno-omit-frame-pointer -fno-optimize-sibling-calls -mno-red-zone)
target_link_options(hios-child-payload PRIVATE
    -nostdlib -static -no-pie
    -Wl,-T,${CMAKE_CURRENT_SOURCE_DIR}/child.ld
    -Wl,-e,hios_child_entry
    -Wl,--build-id=none
    -Wl,-z,noexecstack
    -Wl,--no-dynamic-linker
    -Wl,--no-undefined
    -Wl,--fatal-warnings)
set_target_properties(hios-child-payload PROPERTIES
    SUFFIX ".elf"
    LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/child.ld")
