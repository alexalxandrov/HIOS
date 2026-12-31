/* HIOS bounded VFS RPC policy service. SPDX-License-Identifier: MIT. */
#ifndef HIOS_VFS_RPC_H
#define HIOS_VFS_RPC_H

#include <stddef.h>
#include <stdint.h>

#include "hios_vfs_namespace.h"

#define HIOS_VFS_RPC_MAGIC UINT64_C(0x48494f5356465352)
#define HIOS_VFS_RPC_VERSION 2u
#ifndef HIOS_VFS_RPC_MAX_CLIENTS
#define HIOS_VFS_RPC_MAX_CLIENTS 8u
#endif
#define HIOS_VFS_RPC_MAX_READ_BYTES 256u
#define HIOS_VFS_RPC_MAX_WRITE_BYTES 1024u
#define HIOS_VFS_RPC_CLIENT_MAX_HANDLES 4u
#define HIOS_VFS_RPC_MAX_SCOPE_PATH_BYTES 64u
#define HIOS_VFS_RPC_SCOPE_STORE_MAGIC UINT32_C(0x48565343)

#define HIOS_VFS_RPC_RIGHT_STAT     (UINT32_C(1) << 0)
#define HIOS_VFS_RPC_RIGHT_OPEN     (UINT32_C(1) << 1)
#define HIOS_VFS_RPC_RIGHT_READ     (UINT32_C(1) << 2)
#define HIOS_VFS_RPC_RIGHT_CLOSE    (UINT32_C(1) << 3)
#define HIOS_VFS_RPC_RIGHT_OPENDIR  (UINT32_C(1) << 4)
#define HIOS_VFS_RPC_RIGHT_READDIR  (UINT32_C(1) << 5)
#define HIOS_VFS_RPC_RIGHT_CLOSEDIR (UINT32_C(1) << 6)
#define HIOS_VFS_RPC_RIGHT_CREATE   (UINT32_C(1) << 7)
#define HIOS_VFS_RPC_RIGHT_MKDIR    (UINT32_C(1) << 8)
#define HIOS_VFS_RPC_RIGHT_WRITE    (UINT32_C(1) << 9)
#define HIOS_VFS_RPC_RIGHT_APPEND   (UINT32_C(1) << 10)
#define HIOS_VFS_RPC_RIGHT_TRUNCATE (UINT32_C(1) << 11)
#define HIOS_VFS_RPC_RIGHT_RENAME   (UINT32_C(1) << 12)
#define HIOS_VFS_RPC_RIGHT_UNLINK   (UINT32_C(1) << 13)
#define HIOS_VFS_RPC_RIGHT_RMDIR    (UINT32_C(1) << 14)
#define HIOS_VFS_RPC_RIGHT_SYNC     (UINT32_C(1) << 15)
#define HIOS_VFS_RPC_RIGHT_ALL      (HIOS_VFS_RPC_RIGHT_STAT | \
                                     HIOS_VFS_RPC_RIGHT_OPEN | \
                                     HIOS_VFS_RPC_RIGHT_READ | \
                                     HIOS_VFS_RPC_RIGHT_CLOSE | \
                                     HIOS_VFS_RPC_RIGHT_OPENDIR | \
                                     HIOS_VFS_RPC_RIGHT_READDIR | \
                                     HIOS_VFS_RPC_RIGHT_CLOSEDIR | \
                                     HIOS_VFS_RPC_RIGHT_CREATE | \
                                     HIOS_VFS_RPC_RIGHT_MKDIR | \
                                     HIOS_VFS_RPC_RIGHT_WRITE | \
                                     HIOS_VFS_RPC_RIGHT_APPEND | \
                                     HIOS_VFS_RPC_RIGHT_TRUNCATE | \
                                     HIOS_VFS_RPC_RIGHT_RENAME | \
                                     HIOS_VFS_RPC_RIGHT_UNLINK | \
                                     HIOS_VFS_RPC_RIGHT_RMDIR | \
                                     HIOS_VFS_RPC_RIGHT_SYNC)

typedef uint64_t hios_vfs_rpc_session_t;
typedef uint64_t hios_vfs_rpc_file_t;
typedef uint64_t hios_vfs_rpc_dir_t;

typedef enum {
    HIOS_VFS_RPC_OP_STAT = 1,
    HIOS_VFS_RPC_OP_OPEN = 2,
    HIOS_VFS_RPC_OP_READ = 3,
    HIOS_VFS_RPC_OP_CLOSE = 4,
    HIOS_VFS_RPC_OP_OPENDIR = 5,
    HIOS_VFS_RPC_OP_READDIR = 6,
    HIOS_VFS_RPC_OP_CLOSEDIR = 7,
    HIOS_VFS_RPC_OP_CREATE = 8,
    HIOS_VFS_RPC_OP_MKDIR = 9,
    HIOS_VFS_RPC_OP_WRITE = 10,
    HIOS_VFS_RPC_OP_APPEND = 11,
    HIOS_VFS_RPC_OP_TRUNCATE = 12,
    HIOS_VFS_RPC_OP_RENAME = 13,
    HIOS_VFS_RPC_OP_UNLINK = 14,
    HIOS_VFS_RPC_OP_RMDIR = 15,
    HIOS_VFS_RPC_OP_SYNC = 16
} hios_vfs_rpc_opcode_t;

/*
 * Fixed-width wire packet. The endpoint transport supplies caller_badge
 * separately from this untrusted packet; never trust a badge copied in a
 * request. path bytes are meaningful only for STAT/OPEN and are not NUL
 * terminated on the wire.
 */
typedef struct {
    uint64_t magic;
    uint32_t version;
    uint32_t opcode;
    uint64_t sequence;
    uint64_t session;
    uint64_t file;
    uint64_t offset;
    uint32_t path_length;
    uint32_t path2_length;
    uint32_t data_length;
    uint32_t open_mode;
    uint32_t reserved;
    uint8_t path[HIOS_VFS_MAX_PATH_BYTES];
    uint8_t path2[HIOS_VFS_MAX_PATH_BYTES];
    uint8_t data[HIOS_VFS_RPC_MAX_WRITE_BYTES];
} hios_vfs_rpc_request_t;

typedef struct {
    uint64_t magic;
    uint32_t version;
    int32_t status;
    uint64_t sequence;
    uint64_t file;
    uint64_t size;
    uint32_t node_type;
    uint32_t flags; /* opaque backend flags; not portable POSIX permissions */
    uint32_t data_length;
    uint32_t reserved;
    uint8_t data[HIOS_VFS_RPC_MAX_READ_BYTES];
} hios_vfs_rpc_response_t;

typedef enum {
    HIOS_VFS_RPC_OK = 0,
    HIOS_VFS_RPC_BAD_ARGUMENT = -1,
    HIOS_VFS_RPC_BAD_ENVELOPE = -2,
    HIOS_VFS_RPC_UNAUTHORIZED = -3,
    HIOS_VFS_RPC_REPLAY = -4,
    HIOS_VFS_RPC_SEQUENCE_EXHAUSTED = -5,
    HIOS_VFS_RPC_STALE_FILE = -6,
    HIOS_VFS_RPC_NOT_OWNER = -7,
    HIOS_VFS_RPC_STALE_DIRECTORY = -8
} hios_vfs_rpc_status_t;

typedef struct {
    uint64_t badge;
    uint64_t last_sequence;
    uint32_t generation;
    uint32_t rights;
    uint8_t active;
    uint8_t retired;
    uint8_t scope_path_length;
    uint8_t reserved;
    uint64_t scope_mount_id;
} hios_vfs_rpc_client_slot_t;

typedef struct {
    uint32_t magic;
    uint32_t reserved;
    char paths[HIOS_VFS_RPC_MAX_CLIENTS][HIOS_VFS_RPC_MAX_SCOPE_PATH_BYTES];
} hios_vfs_rpc_scope_store_t;

typedef struct {
    hios_vfs_file_t namespace_file;
    uint32_t generation;
    uint32_t owner_generation;
    uint8_t owner_slot;
    uint8_t active;
    uint8_t retired;
    uint32_t open_mode;
    uint64_t size;
    uint64_t scope_mount_id;
} hios_vfs_rpc_file_slot_t;

typedef struct {
    hios_vfs_dir_t namespace_directory;
    uint32_t generation;
    uint32_t owner_generation;
    uint8_t owner_slot;
    uint8_t active;
    uint8_t retired;
    uint64_t scope_mount_id;
} hios_vfs_rpc_dir_slot_t;

typedef struct {
    uint32_t magic;
    hios_vfs_namespace_t *namespace_ref; /* borrowed */
    hios_vfs_rpc_scope_store_t *scope_store; /* borrowed, trusted VFS-TCB memory */
    hios_vfs_rpc_client_slot_t clients[HIOS_VFS_RPC_MAX_CLIENTS];
    hios_vfs_rpc_file_slot_t files[HIOS_VFS_NS_MAX_HANDLES];
    hios_vfs_rpc_dir_slot_t directories[HIOS_VFS_NS_MAX_HANDLES];
} hios_vfs_rpc_server_t;

/*
 * All calls are serialized by the service owner. grant/revoke are trusted
 * control-plane operations and must not be exposed as client RPCs.
 *
 * A session is bound to a nonzero badge supplied by the IPC receive path.
 * The badge must be derived from the received seL4 capability, not packet
 * data. This host-testable policy core does not itself create or validate
 * kernel capabilities or endpoints.
 */
/* server and namespace_ref storage must be disjoint; overlap is rejected. */
hios_vfs_rpc_status_t hios_vfs_rpc_server_init(
    hios_vfs_rpc_server_t *server, hios_vfs_namespace_t *namespace_ref,
    hios_vfs_rpc_scope_store_t *scope_store);

/*
 * Initialize a fresh service incarnation. The root-owned incarnation is
 * mixed into every newly issued session token so a client token from a
 * previous VFS service instance cannot become valid after restart.
 * Incarnations must be nonzero and must not be reused while old clients may
 * still hold endpoint capabilities or shared-page mappings.
 */
hios_vfs_rpc_status_t hios_vfs_rpc_server_init_incarnation(
    hios_vfs_rpc_server_t *server, hios_vfs_namespace_t *namespace_ref,
    hios_vfs_rpc_scope_store_t *scope_store, uint32_t incarnation);

hios_vfs_status_t hios_vfs_rpc_grant_client(
    hios_vfs_rpc_server_t *server, uint64_t trusted_badge,
    uint32_t rights, hios_vfs_rpc_session_t *session_out);

/* Bind the session to one mounted namespace root; path operations cannot
 * cross this mount generation even if the client has the corresponding
 * operation right. This is trusted control-plane state. */
hios_vfs_status_t hios_vfs_rpc_grant_client_scoped(
    hios_vfs_rpc_server_t *server, uint64_t trusted_badge,
    uint32_t rights, hios_vfs_mount_id_t scope_mount_id,
    hios_vfs_rpc_session_t *session_out);

/* Bind a session to one canonical path prefix within a mounted namespace.
 * Requests (including both sides of RENAME) must remain below this directory
 * boundary. The trusted control-plane input must not alias server state
 * or session_out; the path is copied into the selected client slot. */
hios_vfs_status_t hios_vfs_rpc_grant_client_path_scoped(
    hios_vfs_rpc_server_t *server, uint64_t trusted_badge,
    uint32_t rights, hios_vfs_mount_id_t scope_mount_id,
    const char *scope_path, size_t scope_path_length,
    hios_vfs_rpc_session_t *session_out);

/* session_out must be disjoint from server/namespace storage. */
/* Revocation closes every RPC-owned namespace handle before retiring session. */
hios_vfs_status_t hios_vfs_rpc_revoke_client(
    hios_vfs_rpc_server_t *server, hios_vfs_rpc_session_t session);

/*
 * One request/response at a time. caller_badge is out-of-band transport
 * metadata. Dispatch checks that request and response buffers are disjoint
 * from each other and from server/namespace storage, returning BAD_ARGUMENT
 * on overlap. A valid authenticated request consumes its sequence even when
 * the operation is denied or fails in the VFS namespace.
 */
hios_vfs_rpc_status_t hios_vfs_rpc_dispatch(
    hios_vfs_rpc_server_t *server, uint64_t caller_badge,
    const hios_vfs_rpc_request_t *request,
    hios_vfs_rpc_response_t *response);

#endif
