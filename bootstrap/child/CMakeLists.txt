# HIOS child payload uses a dedicated freestanding link rule.
#
# The tutorial's musllibc setup replaces CMAKE_C_LINK_EXECUTABLE globally and
# injects crt0.o/crti.o/crtn.o into every executable. That is correct for the
# root task but wrong for this independently entered ELF. Keep the override
# directory-local so the root task retains the normal seL4 runtime.
set(CMAKE_C_LINK_EXECUTABLE
    "<CMAKE_C_COMPILER> <FLAGS> <CMAKE_C_LINK_FLAGS> <LINK_FLAGS> <OBJECTS> -Wl,--start-group -lgcc -lgcc_eh <LINK_LIBRARIES> -Wl,--end-group -o <TARGET>")

add_executable(hios-child-payload payload.c hios_supervisor_state.c hios_vfs_service.c hios_vfs_service_sessions.c hios_fs_service.c hios_fs_service_proxy.c hios_block_service_tcb.c freestanding/string.c
    ../../services/vfs/src/hios_vfs_rpc_client.c
    ../../services/vfs/src/hios_vfs_rpc_sel4_transport.c
    ../../services/storage/src/hios_block_service.c
    ../../services/storage/src/hios_block.c
    ../../services/storage/src/hios_ext4.c
    ../../services/storage/src/hios_jbd2.c
    ../../services/storage/src/hios_ext4_write.c
    ../../services/vfs/src/hios_vfs_namespace.c
    ../../services/vfs/src/hios_vfs_rpc.c
    ../../services/vfs/src/hios_vfs_ext4_backend.c
    ../../services/vfs/src/hios_vfs_recovery_store.c
    ../../services/vfs/src/hios_vfs_recovery_capture.c
    ../../services/vfs/src/hios_vfs_recovery_replay.c)

# Keep the freestanding VFS child inside its fixed 27-page RX window. These
# two paths contain the new snapshot-store probe/API and may use size
# optimization even in the DEBUG profile; debug symbols and frame pointers
# remain enabled by the target profile.
set_source_files_properties(
    payload.c
    hios_supervisor_state.c
    hios_vfs_service.c
    hios_vfs_service_sessions.c
    ../../services/vfs/src/hios_vfs_rpc_client.c
    ../../services/vfs/src/hios_vfs_rpc_sel4_transport.c
    hios_fs_service.c
    hios_fs_service_proxy.c
    hios_block_service_tcb.c
    ../../services/storage/src/hios_block_service.c
    ../../services/storage/src/hios_block.c
    ../../services/storage/src/hios_block_cache.c
    ../../services/storage/src/hios_ext4.c
    ../../services/storage/src/hios_jbd2.c
    ../../services/vfs/src/hios_vfs_namespace.c
    ../../services/vfs/src/hios_vfs_rpc.c
    ../../services/vfs/src/hios_vfs_ext4_backend.c
    ../../services/vfs/src/hios_vfs_recovery_store.c
    ../../services/vfs/src/hios_vfs_recovery_capture.c
    ../../services/vfs/src/hios_vfs_recovery_replay.c
    PROPERTIES COMPILE_OPTIONS "-Oz")
# Keep the child payload inside its fixed 27-page RX window. Retain
# DWARF symbols in the DEBUG profile, but omit frame-chain/sibling-call
# restrictions for this large freestanding translation unit. This does not
# change the child's mapped pages, CSpace, stack or runtime authority.
set_property(SOURCE payload.c APPEND PROPERTY COMPILE_OPTIONS
    "-fomit-frame-pointer" "-foptimize-sibling-calls"
    "-fno-jump-tables" "-fno-unroll-loops"
    "-fno-align-functions" "-fno-align-labels"
    "-fno-align-loops" "-fno-align-jumps")
# The VFS RPC policy module is near the fixed child RX-window limit. Keep
# frame pointers in the rest of the DEBUG payload, but omit them in this
# bounded policy module so path confinement does not grow the RX image.
set_property(SOURCE ../../services/vfs/src/hios_vfs_rpc.c
    APPEND PROPERTY COMPILE_OPTIONS "-fomit-frame-pointer")
target_include_directories(hios-child-payload PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/freestanding
    ${CMAKE_CURRENT_SOURCE_DIR}/../include
    ${CMAKE_CURRENT_SOURCE_DIR}/../../services/vfs/include
    ${CMAKE_CURRENT_SOURCE_DIR}/../../services/storage/include
    ${CMAKE_CURRENT_SOURCE_DIR}/../../bootstrap/include)
target_link_libraries(hios-child-payload PRIVATE sel4 sel4_autoconf)
target_compile_definitions(hios-child-payload PRIVATE
    HIOS_FAULT_INJECT_SUPERVISOR_HANG_AFTER_READY=$<BOOL:${HIOS_FAULT_INJECT_SUPERVISOR_HANG_AFTER_READY}>
    HIOS_FILE_MANAGER_TEST_NO_RESPONSE=$<BOOL:${HIOS_FILE_MANAGER_TEST_NO_RESPONSE}>
    HIOS_FAULT_INJECT_VFS_CRASH_AFTER_QUIESCED=$<BOOL:${HIOS_FAULT_INJECT_VFS_CRASH_AFTER_QUIESCED}>
    HIOS_VFS_MAX_PATH_BYTES=512u
    HIOS_VFS_NS_MAX_MOUNTS=1u
    HIOS_VFS_NS_MAX_HANDLES=2u
    HIOS_VFS_NS_MAX_MOUNT_PATH=64u
    HIOS_VFS_BACKEND_DIR_STATE_BYTES=64u
    HIOS_VFS_RPC_MAX_CLIENTS=8u
    HIOS_VFS_FILE_MANAGER_MAX_ENTRIES=8u)
target_compile_options(hios-child-payload PRIVATE
    -Wall -Wextra -Werror
    -flto
    -ffreestanding -fno-stack-protector -fno-pie -fno-pic
    -fno-asynchronous-unwind-tables -fno-unwind-tables
    -ffunction-sections -fdata-sections
    -fno-builtin -mno-red-zone)
if(HIOS_CHILD_DEBUG_PROFILE)
    target_compile_options(hios-child-payload PRIVATE
        -Og -g3 -fno-omit-frame-pointer -fno-optimize-sibling-calls)
    message(STATUS "HIOS child profile: DEBUG (-Og -g3, frame pointers retained)")
else()
    target_compile_definitions(hios-child-payload PRIVATE NDEBUG)
    target_compile_options(hios-child-payload PRIVATE
        -Oz -fomit-frame-pointer)
    message(STATUS "HIOS child profile: RELEASE (-Oz, assertions disabled)")
endif()
# Keep the VFS child in its fixed 27-page RX window even in DEBUG builds.
# Only the bounded, isolated VFS/RPC service path and its freestanding client
# payload trade frame-chain detail for size; Bootstrap itself retains DEBUG.
set_property(SOURCE
    payload.c
    hios_vfs_service.c
    hios_vfs_service_sessions.c
    ../../services/vfs/src/hios_vfs_rpc_client.c
    ../../services/vfs/src/hios_vfs_rpc_sel4_transport.c
    hios_fs_service.c
    hios_fs_service_proxy.c
    hios_block_service_tcb.c
    ../../services/storage/src/hios_block_service.c
    ../../services/storage/src/hios_block.c
    ../../services/storage/src/hios_block_cache.c
    ../../services/storage/src/hios_ext4.c
    ../../services/storage/src/hios_jbd2.c
    ../../services/vfs/src/hios_vfs_namespace.c
    ../../services/vfs/src/hios_vfs_rpc.c
    ../../services/vfs/src/hios_vfs_ext4_backend.c
    ../../services/vfs/src/hios_vfs_recovery_store.c
    ../../services/vfs/src/hios_vfs_recovery_capture.c
    ../../services/vfs/src/hios_vfs_recovery_replay.c
    APPEND PROPERTY COMPILE_OPTIONS "-Oz" "-fomit-frame-pointer")
# This is appended after the target DEBUG profile flags so sibling-call
# optimization is not cancelled by -fno-optimize-sibling-calls from -Og.
set_property(SOURCE payload.c APPEND PROPERTY COMPILE_OPTIONS
    "-foptimize-sibling-calls"
    "-fno-ipa-cp-clone" "-fno-partial-inlining"
    "-fno-reorder-blocks-and-partition")
target_link_options(hios-child-payload PRIVATE
    -flto -Oz
    -nostdlib -static -no-pie
    -Wl,-T,${CMAKE_CURRENT_SOURCE_DIR}/child.ld
    -Wl,-e,hios_child_entry
    -Wl,--build-id=none
    -Wl,-z,noexecstack
    -Wl,--no-dynamic-linker
    -Wl,--gc-sections
    -Wl,--no-undefined
    -Wl,--fatal-warnings)
set_target_properties(hios-child-payload PROPERTIES
    SUFFIX ".elf"
    LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/child.ld")
