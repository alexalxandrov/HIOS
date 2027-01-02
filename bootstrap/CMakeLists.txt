cmake_minimum_required(VERSION 3.10)
include(${SEL4_TUTORIALS_DIR}/settings.cmake)
sel4_tutorials_regenerate_tutorial(${CMAKE_CURRENT_SOURCE_DIR})

project(hios-bootstrap C ASM)

set(HIOS_FAULT_INJECT_OPERATION "0" CACHE STRING "Optional one-shot seL4 operation fault point; 0 disables injection")
set(HIOS_FAULT_INJECT_OCCURRENCE "1" CACHE STRING "Matching operation occurrence to fail")
option(HIOS_FAULT_INJECT_STARTUP_ABORT "Force the resident Supervisor into rollback immediately after READY" OFF)
option(HIOS_FAULT_INJECT_SUPERVISOR_HANG_AFTER_READY "Keep the resident Supervisor from servicing requests after READY for timeout tests" OFF)
option(HIOS_FAULT_INJECT_DISPLAY_AFTER_READY "Abort Display startup after READY to test its rollback journal" OFF)
option(HIOS_FAULT_INJECT_DISPLAY_READY_TIMEOUT "Skip Display TCB resume to test bounded READY timeout rollback" OFF)
if(HIOS_FAULT_INJECT_DISPLAY_AFTER_READY AND HIOS_FAULT_INJECT_DISPLAY_READY_TIMEOUT)
    message(FATAL_ERROR "Select only one Display fault-injection scenario per build")
endif()
option(HIOS_ALLOW_NONINVARIANT_TSC_TEST_ONLY "Allow non-invariant TSC only in disposable single-vCPU emulator tests" OFF)
option(HIOS_CHILD_DEBUG_PROFILE "Build freestanding child with debug symbols and frame-pointer stack traces" ON)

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

# Generate the licensed Inter A8 glyph tables at build time. Pillow is a
# host-only build dependency; the freestanding image contains static coverage
# arrays and has no runtime font or allocation dependency.
find_program(HIOS_PYTHON3_EXECUTABLE python3)
if(NOT HIOS_PYTHON3_EXECUTABLE)
    message(FATAL_ERROR "python3 is required to generate the HIOS UI font tables")
endif()
set(HIOS_INTER_FONT_GENERATED
    ${CMAKE_CURRENT_BINARY_DIR}/hios_gfx_font_inter_generated.c)
add_custom_command(
    OUTPUT ${HIOS_INTER_FONT_GENERATED}
    COMMAND ${HIOS_PYTHON3_EXECUTABLE}
        ${CMAKE_CURRENT_SOURCE_DIR}/../tools/generate_hios_inter_font.py
        --font ${CMAKE_CURRENT_SOURCE_DIR}/../assets/fonts/InterVariable.ttf
        --output ${HIOS_INTER_FONT_GENERATED}
    DEPENDS
        ${CMAKE_CURRENT_SOURCE_DIR}/../tools/generate_hios_inter_font.py
        ${CMAKE_CURRENT_SOURCE_DIR}/../assets/fonts/InterVariable.ttf
    VERBATIM)

add_executable(hios-bootstrap
    src/main.c
    src/hios_elf.c
    src/hios_sha256.c
    src/hios_process_manager.c
    src/hios_pm_vfs_binding.c
    src/hios_rollback.c
    src/hios_supervisor_ipc.c
    src/hios_fault_injection.c
    src/hios_framebuffer.c
    src/hios_desktop_boot.c
    ../services/input/src/hios_input.c
    ../services/input/src/hios_input_ps2.c
    ../services/input/src/hios_input_i8042.c
    ../services/graphics/src/hios_graphics.c
    ../services/graphics/src/hios_glass.c
    ../services/graphics/src/hios_gfx_damage.c
    ../services/graphics/src/hios_gfx_scene.c
    ../services/graphics/src/hios_gfx_window_chrome.c
    ../services/graphics/src/hios_gfx_icon.c
    ../services/graphics/src/hios_gfx_dock.c
    ../services/graphics/src/hios_gfx_menubar.c
    ../services/graphics/src/hios_gfx_control_center.c
    ../services/graphics/src/hios_gfx_menu_popover.c
    ../services/graphics/src/hios_gfx_menu_controller.c
    ../services/graphics/src/hios_gfx_desktop_shell.c
    ../services/graphics/src/hios_gfx_wallpaper.c
    ../services/graphics/src/hios_gfx_launcher.c
    ../services/graphics/src/hios_display_service.c
    ../services/vfs/src/hios_vfs_namespace.c
    ../services/vfs/src/hios_vfs_rpc.c
    ../services/storage/src/hios_block.c
    ../services/storage/src/hios_block_service.c
    ../services/storage/src/hios_block_service_client.c
    child/hios_resource_accounting.c
    child/hios_deadline_queue.c
    child/hios_tsc_frequency.c
    child/hios_time_manager.c
    child/hios_clock_source.c
    child/hios_tsc_clock.c
    child/hios_guardian_policy.c
    child/hios_supervisor_wire.c
)
target_sources(hios-bootstrap PRIVATE ${HIOS_INTER_FONT_GENERATED})
target_include_directories(hios-bootstrap PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/../services/vfs/include
    ${CMAKE_CURRENT_SOURCE_DIR}/../services/storage/include
    ${CMAKE_CURRENT_SOURCE_DIR}/../services/graphics/include
    ${CMAKE_CURRENT_SOURCE_DIR}/../services/input/include)
target_compile_definitions(hios-bootstrap PRIVATE
    HIOS_FAULT_INJECT_OPERATION=${HIOS_FAULT_INJECT_OPERATION}
    HIOS_FAULT_INJECT_OCCURRENCE=${HIOS_FAULT_INJECT_OCCURRENCE}
    HIOS_FAULT_INJECT_STARTUP_ABORT=$<BOOL:${HIOS_FAULT_INJECT_STARTUP_ABORT}>
    HIOS_FAULT_INJECT_DISPLAY_AFTER_READY=$<BOOL:${HIOS_FAULT_INJECT_DISPLAY_AFTER_READY}>
    HIOS_FAULT_INJECT_DISPLAY_READY_TIMEOUT=$<BOOL:${HIOS_FAULT_INJECT_DISPLAY_READY_TIMEOUT}>
    HIOS_ALLOW_NONINVARIANT_TSC_TEST_ONLY=$<BOOL:${HIOS_ALLOW_NONINVARIANT_TSC_TEST_ONLY}>)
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

# Embed the independently linked child ELF as read-only data in the root task.
# The root task will parse the ELF program headers and later load its PT_LOAD
# segments into a separately constructed child VSpace.
set(HIOS_CHILD_BLOB_ASM ${CMAKE_CURRENT_BINARY_DIR}/hios_child_payload_blob.S)
set(HIOS_CHILD_BLOB_IMAGE ${CMAKE_CURRENT_BINARY_DIR}/hios_child_payload_blob.bin)
set(HIOS_CHILD_IDENTITY_HEADER ${CMAKE_CURRENT_BINARY_DIR}/hios_child_payload_identity.h)
add_custom_command(
    OUTPUT ${HIOS_CHILD_BLOB_ASM} ${HIOS_CHILD_BLOB_IMAGE} ${HIOS_CHILD_IDENTITY_HEADER}
    COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/../tools/verify_hios_child_elf.py
            $<TARGET_FILE:hios-child-payload>
    COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/embed_binary_asm.py
            $<TARGET_FILE:hios-child-payload> ${HIOS_CHILD_BLOB_ASM}
            ${HIOS_CHILD_IDENTITY_HEADER}
    DEPENDS hios-child-payload
            ${CMAKE_CURRENT_SOURCE_DIR}/embed_binary_asm.py
            ${CMAKE_CURRENT_SOURCE_DIR}/../tools/verify_hios_child_elf.py
    VERBATIM)
target_include_directories(hios-bootstrap PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
target_sources(hios-bootstrap PRIVATE
    ${HIOS_CHILD_BLOB_ASM}
    ${HIOS_CHILD_IDENTITY_HEADER})
add_dependencies(hios-bootstrap hios-child-payload)
