cmake_minimum_required(VERSION 3.16)
project(hios_storage_core C)
set(HIOS_FATFS_SOURCE ../../third_party/fatfs-r0.16/ff.c)
set_source_files_properties(${HIOS_FATFS_SOURCE} PROPERTIES COMPILE_OPTIONS "-Wno-unused-parameter;-Wno-conversion;-Wno-sign-conversion;-Wno-overflow;-Wno-unused-variable")
add_library(hios-storage-core STATIC src/hios_block.c src/hios_block_cache.c src/hios_block_service.c src/hios_block_service_client.c src/hios_block_service_rw_client.c src/hios_gpt.c src/hios_ext2.c src/hios_ext4.c src/hios_jbd2.c src/hios_ext4_format.c src/hios_ext4_write.c src/hios_storage.c ../../services/vfs/src/hios_vfs.c ../../services/vfs/src/hios_vfs_namespace.c ../../services/vfs/src/hios_vfs_ext2_backend.c ../../services/vfs/src/hios_vfs_ext4_backend.c ../../services/vfs/src/hios_vfs_fatfs_backend.c ../../services/vfs/src/hios_vfs_rpc.c ../../services/vfs/src/hios_vfs_rpc_client.c ../../services/vfs/src/hios_vfs_file_manager.c src/hios_fatfs.c src/hios_fatfs_diskio.c ../../services/vfs/src/hios_vfs_recovery_capture.c ${HIOS_FATFS_SOURCE})
target_include_directories(hios-storage-core PUBLIC include ../../services/vfs/include ../../third_party/fatfs-r0.16)
target_compile_features(hios-storage-core PUBLIC c_std_11)
target_compile_options(hios-storage-core PRIVATE -Wall -Wextra -Werror -Wpedantic)
add_executable(hios-ext4-offline
  ../../tools/hios_ext4_offline.c
  src/hios_block.c src/hios_ext4.c src/hios_jbd2.c
  ../../services/vfs/src/hios_vfs_recovery_store.c
  ../../services/vfs/src/hios_vfs_recovery_capture.c
  ../../services/vfs/src/hios_vfs_recovery_replay.c)
target_include_directories(hios-ext4-offline PRIVATE
  include ../../services/vfs/include)
target_compile_options(hios-ext4-offline PRIVATE -Wall -Wextra -Werror -Wpedantic)

include(CTest)
if(BUILD_TESTING)
  add_executable(hios-block-cache-test
    ../../tests/c/hios_block_cache_test.c
    src/hios_block.c src/hios_block_cache.c)
  target_include_directories(hios-block-cache-test PRIVATE include)
  target_compile_options(hios-block-cache-test PRIVATE -Wall -Wextra -Werror -Wpedantic)
  add_test(NAME hios-block-cache COMMAND hios-block-cache-test)

  add_executable(hios-block-cache-compact-test
    ../../tests/c/hios_block_cache_compact_test.c
    src/hios_block.c src/hios_block_cache_compact.c)
  target_include_directories(hios-block-cache-compact-test PRIVATE include)
  target_compile_options(hios-block-cache-compact-test PRIVATE -Wall -Wextra -Werror -Wpedantic)
  add_test(NAME hios-block-cache-compact COMMAND hios-block-cache-compact-test)

  add_executable(hios-block-cache-bench
    ../../tests/c/hios_block_cache_bench.c
    src/hios_block.c src/hios_block_cache.c
    src/hios_block_service.c src/hios_block_service_client.c)
  target_include_directories(hios-block-cache-bench PRIVATE include)
  target_compile_options(hios-block-cache-bench PRIVATE -Wall -Wextra -Werror -Wpedantic)
  add_test(NAME hios-block-cache-benchmark COMMAND hios-block-cache-bench)

  add_executable(hios-block-service-test ../../tests/c/hios_block_service_test.c src/hios_block_service.c)
  target_include_directories(hios-block-service-test PRIVATE include)
  target_compile_options(hios-block-service-test PRIVATE -Wall -Wextra -Werror -Wpedantic)
  add_test(NAME hios-block-service-policy COMMAND hios-block-service-test)

  add_executable(hios-block-service-client-test
    ../../tests/c/hios_block_service_client_test.c
    src/hios_block.c src/hios_block_service.c src/hios_block_service_client.c)
  target_include_directories(hios-block-service-client-test PRIVATE include)
  target_compile_options(hios-block-service-client-test PRIVATE -Wall -Wextra -Werror -Wpedantic)
  add_test(NAME hios-block-service-client COMMAND hios-block-service-client-test)
  add_executable(hios-block-service-rw-client-test
    ../../tests/c/hios_block_service_rw_client_test.c
    src/hios_block_service.c src/hios_block_service_rw_client.c)
  target_include_directories(hios-block-service-rw-client-test PRIVATE include)
  target_compile_options(hios-block-service-rw-client-test PRIVATE -Wall -Wextra -Werror -Wpedantic)
  add_test(NAME hios-block-service-rw-client COMMAND hios-block-service-rw-client-test)

  add_executable(hios-block-file-image-test
    ../../tests/c/hios_block_image_file_test.c src/hios_block_service.c)
  target_include_directories(hios-block-file-image-test PRIVATE include)
  target_compile_options(hios-block-file-image-test PRIVATE -Wall -Wextra -Werror -Wpedantic)
  add_test(NAME hios-block-service-file-image COMMAND hios-block-file-image-test)

  add_executable(hios-storage-gpt-test ../../tests/c/hios_storage_test.c src/hios_block.c src/hios_gpt.c)
  target_include_directories(hios-storage-gpt-test PRIVATE include)
  target_compile_options(hios-storage-gpt-test PRIVATE -Wall -Wextra -Werror -Wpedantic)
  add_test(NAME hios-storage-gpt COMMAND hios-storage-gpt-test)

  add_executable(hios-storage-fatfs-test ../../tests/c/hios_fatfs_test.c
    src/hios_block.c src/hios_gpt.c src/hios_fatfs.c src/hios_fatfs_diskio.c ../../services/vfs/src/hios_vfs_namespace.c ../../services/vfs/src/hios_vfs_fatfs_backend.c
    ${HIOS_FATFS_SOURCE})
  target_include_directories(hios-storage-fatfs-test PRIVATE
    include ../../services/vfs/include ../../third_party/fatfs-r0.16)
  target_compile_options(hios-storage-fatfs-test PRIVATE -Wall -Wextra -Werror -Wpedantic)
  add_test(NAME hios-storage-fat32-readonly COMMAND hios-storage-fatfs-test)
  add_executable(hios-storage-ext2-test ../../tests/c/hios_ext2_test.c src/hios_block.c src/hios_ext2.c)
  target_include_directories(hios-storage-ext2-test PRIVATE include)
  target_compile_options(hios-storage-ext2-test PRIVATE -Wall -Wextra -Werror -Wpedantic)
  add_test(NAME hios-storage-ext2 COMMAND hios-storage-ext2-test)

  add_executable(hios-jbd2-superblock-test ../../tests/c/hios_jbd2_test.c src/hios_jbd2.c)
  target_include_directories(hios-jbd2-superblock-test PRIVATE include)
  target_compile_options(hios-jbd2-superblock-test PRIVATE -Wall -Wextra -Werror -Wpedantic)
  add_test(NAME hios-jbd2-superblock COMMAND hios-jbd2-superblock-test)

  add_executable(hios-storage-ext4-profile-test
    ../../tests/c/hios_ext4_profile_test.c src/hios_block.c src/hios_ext4.c src/hios_jbd2.c)
  target_include_directories(hios-storage-ext4-profile-test PRIVATE include)
  target_compile_options(hios-storage-ext4-profile-test PRIVATE -Wall -Wextra -Werror -Wpedantic)
  add_test(NAME hios-storage-ext4-profile COMMAND hios-storage-ext4-profile-test)
  add_executable(hios-storage-ext4-format-test
    ../../tests/c/hios_ext4_format_test.c
    src/hios_block.c src/hios_ext4.c src/hios_jbd2.c src/hios_ext4_format.c)
  target_include_directories(hios-storage-ext4-format-test PRIVATE include)
  target_compile_definitions(hios-storage-ext4-format-test PRIVATE
    HIOS_EXT4_TEST_IMAGE_DIR="${CMAKE_CURRENT_BINARY_DIR}/hios-ext4-test-images")
  target_compile_options(hios-storage-ext4-format-test PRIVATE -Wall -Wextra -Werror -Wpedantic)
  add_test(NAME hios-storage-ext4-format COMMAND hios-storage-ext4-format-test)
  add_executable(hios-storage-ext4-write-test
    ../../tests/c/hios_ext4_write_test.c
    src/hios_block.c src/hios_ext4.c src/hios_jbd2.c
    src/hios_ext4_format.c src/hios_ext4_write.c
    ../../services/vfs/src/hios_vfs_recovery_store.c
    ../../services/vfs/src/hios_vfs_recovery_capture.c
    ../../services/vfs/src/hios_vfs_recovery_replay.c
    ../../services/vfs/src/hios_vfs_namespace.c
    ../../services/vfs/src/hios_vfs_rpc.c
    ../../services/vfs/src/hios_vfs_ext4_backend.c)
  file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/hios-ext4-test-images")
  target_include_directories(hios-storage-ext4-write-test PRIVATE
    include ../../services/vfs/include)
  target_compile_definitions(hios-storage-ext4-write-test PRIVATE
    HIOS_EXT4_TEST_IMAGE_DIR="${CMAKE_CURRENT_BINARY_DIR}/hios-ext4-test-images")
  target_compile_options(hios-storage-ext4-write-test PRIVATE -Wall -Wextra -Werror -Wpedantic)
  add_test(NAME hios-storage-ext4-write COMMAND hios-storage-ext4-write-test)

  add_test(NAME hios-ext4-offline-recover
    COMMAND hios-ext4-offline recover
      "${CMAKE_CURRENT_BINARY_DIR}/hios-ext4-test-images/hios-ext4-recovery-needed.img")
  set_tests_properties(hios-ext4-offline-recover PROPERTIES
    DEPENDS hios-storage-ext4-write)
  add_test(NAME hios-ext4-offline-check
    COMMAND hios-ext4-offline check "${CMAKE_CURRENT_BINARY_DIR}/hios-ext4-test-images/hios-ext4-recovery-needed.img")
  set_tests_properties(hios-ext4-offline-check PROPERTIES
    DEPENDS hios-ext4-offline-recover)

  add_test(NAME hios-ext4-offline-directory-created-check
    COMMAND hios-ext4-offline check "${CMAKE_CURRENT_BINARY_DIR}/hios-ext4-test-images/hios-ext4-directory-created.img")
  add_test(NAME hios-ext4-offline-directory-removed-check
    COMMAND hios-ext4-offline check "${CMAKE_CURRENT_BINARY_DIR}/hios-ext4-test-images/hios-ext4-directory-removed.img")
  add_test(NAME hios-ext4-offline-directory-rename-check
    COMMAND hios-ext4-offline check "${CMAKE_CURRENT_BINARY_DIR}/hios-ext4-test-images/hios-ext4-directory-rename.img")
  set_tests_properties(
    hios-ext4-offline-directory-created-check
    hios-ext4-offline-directory-removed-check
    hios-ext4-offline-directory-rename-check
    PROPERTIES DEPENDS hios-storage-ext4-write)

  add_executable(hios-storage-ext4-readonly-test
    ../../tests/c/hios_ext4_readonly_test.c
    src/hios_block.c src/hios_block_service.c src/hios_block_service_client.c
    src/hios_ext4.c src/hios_jbd2.c src/hios_ext4_write.c
    ../../services/vfs/src/hios_vfs_recovery_store.c
    ../../services/vfs/src/hios_vfs_recovery_capture.c
    ../../services/vfs/src/hios_vfs_recovery_replay.c
    ../../services/vfs/src/hios_vfs_ext4_backend.c)
  target_include_directories(hios-storage-ext4-readonly-test PRIVATE
    include ../../services/vfs/include)
  target_compile_options(hios-storage-ext4-readonly-test PRIVATE -Wall -Wextra -Werror -Wpedantic)
  add_test(NAME hios-storage-ext4-readonly COMMAND hios-storage-ext4-readonly-test)

  add_executable(hios-vfs-ext4-backend-test ../../tests/c/hios_vfs_ext4_backend_test.c
    src/hios_block.c src/hios_block_cache.c src/hios_ext4.c src/hios_jbd2.c src/hios_ext4_write.c
    ../../services/vfs/src/hios_vfs_namespace.c
    ../../services/vfs/src/hios_vfs_ext4_backend.c)
  target_include_directories(hios-vfs-ext4-backend-test PRIVATE
    include ../../services/vfs/include)
  target_compile_options(hios-vfs-ext4-backend-test PRIVATE -Wall -Wextra -Werror -Wpedantic)
  add_test(NAME hios-vfs-ext4-backend COMMAND hios-vfs-ext4-backend-test)

  add_executable(hios-storage-mount-test ../../tests/c/hios_storage_mount_test.c
    src/hios_block.c src/hios_gpt.c src/hios_ext2.c src/hios_storage.c)
  target_include_directories(hios-storage-mount-test PRIVATE include)
  target_compile_options(hios-storage-mount-test PRIVATE -Wall -Wextra -Werror -Wpedantic)
  add_test(NAME hios-storage-gpt-ext2-mount COMMAND hios-storage-mount-test)

  add_executable(hios-vfs-path-test ../../tests/c/hios_vfs_test.c
    src/hios_block.c src/hios_ext2.c ../../services/vfs/src/hios_vfs.c ../../services/vfs/src/hios_vfs_namespace.c ../../services/vfs/src/hios_vfs_ext2_backend.c)
  target_include_directories(hios-vfs-path-test PRIVATE include ../../services/vfs/include)
  target_compile_options(hios-vfs-path-test PRIVATE -Wall -Wextra -Werror -Wpedantic)
  add_test(NAME hios-vfs-readonly-paths COMMAND hios-vfs-path-test)

  add_executable(hios-vfs-rpc-test ../../tests/c/hios_vfs_rpc_test.c
    ../../services/vfs/src/hios_vfs_namespace.c
    ../../services/vfs/src/hios_vfs_rpc.c)
  target_include_directories(hios-vfs-rpc-test PRIVATE include ../../services/storage/include ../../services/vfs/include)
  target_compile_options(hios-vfs-rpc-test PRIVATE -Wall -Wextra -Werror -Wpedantic)
  add_test(NAME hios-vfs-rpc-policy COMMAND hios-vfs-rpc-test)
  add_executable(hios-vfs-rpc-client-test
    ../../tests/c/hios_vfs_rpc_client_test.c
    ../../services/vfs/src/hios_vfs_namespace.c
    ../../services/vfs/src/hios_vfs_rpc.c
    ../../services/vfs/src/hios_vfs_rpc_client.c)
  target_include_directories(hios-vfs-rpc-client-test PRIVATE
    include ../../services/storage/include ../../services/vfs/include)
  target_compile_options(hios-vfs-rpc-client-test PRIVATE -Wall -Wextra -Werror -Wpedantic)
  add_test(NAME hios-vfs-rpc-client COMMAND hios-vfs-rpc-client-test)

  add_executable(hios-vfs-rpc-sel4-transport-test
    ../../tests/c/hios_vfs_rpc_sel4_transport_test.c
    ../../services/vfs/src/hios_vfs_namespace.c
    ../../services/vfs/src/hios_vfs_rpc.c
    ../../services/vfs/src/hios_vfs_rpc_client.c
    ../../services/vfs/src/hios_vfs_rpc_sel4_transport.c)
  target_include_directories(hios-vfs-rpc-sel4-transport-test PRIVATE
    ../../tests/stubs include ../../services/vfs/include ../../bootstrap/include)
  target_compile_options(hios-vfs-rpc-sel4-transport-test PRIVATE
    -Wall -Wextra -Werror -Wpedantic)
  add_test(NAME hios-vfs-rpc-sel4-transport COMMAND hios-vfs-rpc-sel4-transport-test)

  add_executable(hios-vfs-file-manager-test
    ../../tests/c/hios_vfs_file_manager_test.c
    ../../services/vfs/src/hios_vfs_namespace.c
    ../../services/vfs/src/hios_vfs_rpc.c
    ../../services/vfs/src/hios_vfs_rpc_client.c
    ../../services/vfs/src/hios_vfs_file_manager.c)
  target_include_directories(hios-vfs-file-manager-test PRIVATE
    include ../../services/vfs/include)
  target_compile_options(hios-vfs-file-manager-test PRIVATE -Wall -Wextra -Werror -Wpedantic)
  add_test(NAME hios-vfs-file-manager COMMAND hios-vfs-file-manager-test)

  add_executable(hios-vfs-rw-rpc-test
    ../../tests/c/hios_vfs_rw_rpc_test.c
    ../../services/vfs/src/hios_vfs_namespace.c
    ../../services/vfs/src/hios_vfs_rpc.c)
  target_include_directories(hios-vfs-rw-rpc-test PRIVATE
    include ../../services/storage/include ../../services/vfs/include)
  target_compile_options(hios-vfs-rw-rpc-test PRIVATE -Wall -Wextra -Werror -Wpedantic)
  add_test(NAME hios-vfs-writable-rpc COMMAND hios-vfs-rw-rpc-test)

  add_executable(hios-vfs-recovery-store-test
    ../../tests/c/hios_vfs_recovery_store_test.c
    ../../services/vfs/src/hios_vfs_recovery_store.c)
  target_include_directories(hios-vfs-recovery-store-test PRIVATE
    include ../../services/storage/include ../../services/vfs/include)
  target_compile_options(hios-vfs-recovery-store-test PRIVATE -Wall -Wextra -Werror -Wpedantic)
  add_test(NAME hios-vfs-recovery-store COMMAND hios-vfs-recovery-store-test)
endif()
