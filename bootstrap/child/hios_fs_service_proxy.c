#include <sel4/sel4.h>
#include <string.h>
#include <stdint.h>
#include "hios_fs_service.h"
#define HIOS_FS_PROXY_MAX_SEQUENCE (UINT64_MAX-1u)
static hios_vfs_status_t fs_call(hios_fs_service_proxy_t *p,uint32_t op){
 if(!p||!p->shared||p->endpoint_slot==0u||p->next_sequence==0u||p->next_sequence>HIOS_FS_PROXY_MAX_SEQUENCE)return HIOS_VFS_IO_ERROR;
 hios_fs_rpc_shared_page_t *s=p->shared;s->magic=HIOS_FS_RPC_MAGIC;s->version=HIOS_FS_RPC_VERSION;s->opcode=op;s->sequence=p->next_sequence;s->status=HIOS_VFS_IO_ERROR;
 __asm__ volatile("mfence" ::: "memory");
 seL4_Word mr=(seL4_Word)p->next_sequence;
 seL4_DebugPutChar('z');
 seL4_MessageInfo_t r=seL4_CallWithMRs(p->endpoint_slot,seL4_MessageInfo_new(HIOS_FS_RPC_REQUEST_LABEL,0u,0u,1u),&mr,NULL,NULL,NULL);
 __asm__ volatile("mfence" ::: "memory");
 if(seL4_MessageInfo_get_label(r)!=HIOS_FS_RPC_REPLY_LABEL||seL4_MessageInfo_get_length(r)!=1u||seL4_MessageInfo_get_extraCaps(r)!=0u||
    (int32_t)(intptr_t)mr!=s->status||s->magic!=HIOS_FS_RPC_MAGIC||s->version!=HIOS_FS_RPC_VERSION||
    s->sequence!=p->next_sequence||s->ready_marker!=HIOS_FS_RPC_READY_MARKER)return HIOS_VFS_IO_ERROR;
 ++p->next_sequence;return (hios_vfs_status_t)s->status;
}
int hios_fs_service_proxy_init(hios_fs_service_proxy_t *p,seL4_CPtr ep,uintptr_t va){
 if(!p||!ep||!va) return -1;
 hios_fs_rpc_shared_page_t *s=(void *)va;
 __asm__ volatile("mfence" ::: "memory");
 if(s->magic!=HIOS_FS_RPC_MAGIC||s->version!=HIOS_FS_RPC_VERSION||s->ready_marker!=HIOS_FS_RPC_READY_MARKER||s->status!=HIOS_VFS_OK)return -1;
 p->shared=s;p->endpoint_slot=ep;p->next_sequence=1u;return 0;
}
static int path_set(hios_fs_service_proxy_t *p,const char *s,size_t n){
 if(!p||!p->shared||!s||n==0u||n>HIOS_FS_RPC_MAX_PATH_BYTES)return -1;
 memset(p->shared->path,0,sizeof(p->shared->path));memcpy(p->shared->path,s,n);p->shared->path_length=(uint32_t)n;return 0;
}
static hios_vfs_status_t stat_cb(void *c,const char *p,size_t n,hios_vfs_node_t *r){
 hios_fs_service_proxy_t *x=c;if(!r||path_set(x,p,n))return HIOS_VFS_BAD_ARGUMENT;
 hios_vfs_status_t s=fs_call(x,HIOS_FS_RPC_OP_STAT);if(s==HIOS_VFS_OK)*r=x->shared->node;return s;
}
static hios_vfs_status_t read_cb(void *c,const char *p,size_t n,uint64_t off,void *d,size_t cap,size_t *got){
 hios_fs_service_proxy_t *x=c;if(!got||(d==NULL&&cap)||cap>HIOS_FS_RPC_MAX_DATA_BYTES||path_set(x,p,n))return HIOS_VFS_BAD_ARGUMENT;
 x->shared->offset=off;x->shared->capacity=(uint32_t)cap;x->shared->bytes_read=0;
 hios_vfs_status_t s=fs_call(x,HIOS_FS_RPC_OP_READ);if(s==HIOS_VFS_OK){if(x->shared->bytes_read>cap)return HIOS_VFS_IO_ERROR;if(x->shared->bytes_read)memcpy(d,x->shared->data,x->shared->bytes_read);*got=x->shared->bytes_read;}return s;
}
static hios_vfs_status_t opendir_cb(void*c,const char*p,size_t n,void*st,size_t z){
 hios_fs_service_proxy_t*x=c;if(!st||z!=HIOS_FS_RPC_STATE_BYTES||path_set(x,p,n))return HIOS_VFS_BAD_ARGUMENT;
 memcpy(x->shared->state,st,z);x->shared->state_bytes=(uint32_t)z;hios_vfs_status_t s=fs_call(x,HIOS_FS_RPC_OP_OPENDIR);if(s==HIOS_VFS_OK)memcpy(st,x->shared->state,z);return s;
}
static hios_vfs_status_t readdir_cb(void*c,const char*p,size_t n,void*st,hios_vfs_dirent_t*r){
 hios_fs_service_proxy_t*x=c;if(!st||!r||path_set(x,p,n))return HIOS_VFS_BAD_ARGUMENT;
 memcpy(x->shared->state,st,HIOS_FS_RPC_STATE_BYTES);x->shared->state_bytes=HIOS_FS_RPC_STATE_BYTES;
 hios_vfs_status_t s=fs_call(x,HIOS_FS_RPC_OP_READDIR);if(s==HIOS_VFS_OK){memcpy(st,x->shared->state,HIOS_FS_RPC_STATE_BYTES);*r=x->shared->dirent;}return s;
}
static hios_vfs_status_t closedir_cb(void*c,void*st,size_t z){
 hios_fs_service_proxy_t*x=c;if(!x||!st||z!=HIOS_FS_RPC_STATE_BYTES)return HIOS_VFS_BAD_ARGUMENT;
 memcpy(x->shared->state,st,z);x->shared->state_bytes=(uint32_t)z;hios_vfs_status_t s=fs_call(x,HIOS_FS_RPC_OP_CLOSEDIR);if(s==HIOS_VFS_OK)memcpy(st,x->shared->state,z);return s;
}
static hios_vfs_status_t data_op(hios_fs_service_proxy_t*x,uint32_t op,const char*p,size_t n,const void*d,size_t z){
 if(z>HIOS_FS_RPC_MAX_DATA_BYTES||(d==NULL&&z)||path_set(x,p,n))return HIOS_VFS_BAD_ARGUMENT;
 if(z) memcpy(x->shared->data,d,z);
 x->shared->data_length=(uint32_t)z;
 return fs_call(x,op);
}
static hios_vfs_status_t create_cb(void*c,const char*p,size_t n,const void*d,size_t z){return data_op(c,HIOS_FS_RPC_OP_CREATE,p,n,d,z);}
static hios_vfs_status_t write_cb(void*c,const char*p,size_t n,const void*d,size_t z){return data_op(c,HIOS_FS_RPC_OP_WRITE,p,n,d,z);}
static hios_vfs_status_t append_cb(void*c,const char*p,size_t n,const void*d,size_t z){return data_op(c,HIOS_FS_RPC_OP_APPEND,p,n,d,z);}
static hios_vfs_status_t simple_path(void*c,uint32_t op,const char*p,size_t n){hios_fs_service_proxy_t*x=c;if(path_set(x,p,n))return HIOS_VFS_BAD_ARGUMENT;return fs_call(x,op);}
static hios_vfs_status_t mkdir_cb(void*c,const char*p,size_t n){return simple_path(c,HIOS_FS_RPC_OP_MKDIR,p,n);}
static hios_vfs_status_t unlink_cb(void*c,const char*p,size_t n){return simple_path(c,HIOS_FS_RPC_OP_UNLINK,p,n);}
static hios_vfs_status_t rmdir_cb(void*c,const char*p,size_t n){return simple_path(c,HIOS_FS_RPC_OP_RMDIR,p,n);}
static hios_vfs_status_t truncate_cb(void*c,const char*p,size_t n,uint64_t z){hios_fs_service_proxy_t*x=c;if(path_set(x,p,n))return HIOS_VFS_BAD_ARGUMENT;x->shared->size=z;return fs_call(x,HIOS_FS_RPC_OP_TRUNCATE);}
static hios_vfs_status_t rename_cb(void*c,const char*a,size_t an,const char*b,size_t bn){
 hios_fs_service_proxy_t*x=c;if(path_set(x,a,an)||!b||bn==0u||bn>HIOS_FS_RPC_MAX_PATH_BYTES)return HIOS_VFS_BAD_ARGUMENT;
 memset(x->shared->path2,0,sizeof(x->shared->path2));memcpy(x->shared->path2,b,bn);x->shared->path2_length=(uint32_t)bn;return fs_call(x,HIOS_FS_RPC_OP_RENAME);
}
static hios_vfs_status_t sync_cb(void*c){hios_fs_service_proxy_t*x=c;if(!x||!x->shared)return HIOS_VFS_BAD_ARGUMENT;x->shared->path_length=0u;x->shared->path2_length=0u;x->shared->data_length=0u;x->shared->capacity=0u;x->shared->state_bytes=0u;memset(x->shared->path,0,sizeof(x->shared->path));memset(x->shared->path2,0,sizeof(x->shared->path2));return fs_call(x,HIOS_FS_RPC_OP_SYNC);}
static const hios_vfs_backend_ops_t proxy_ops={
 .stat=stat_cb,.read=read_cb,.opendir=opendir_cb,.readdir=readdir_cb,.closedir=closedir_cb,
 .create=create_cb,.mkdir=mkdir_cb,.write=write_cb,.append=append_cb,.truncate=truncate_cb,
 .rename=rename_cb,.unlink=unlink_cb,.rmdir=rmdir_cb,.sync=sync_cb
};
const hios_vfs_backend_ops_t *hios_fs_service_proxy_backend(void){return &proxy_ops;}
static const hios_vfs_backend_ops_t proxy_core_ops = {
    .stat = stat_cb,
    .read = read_cb,
    .create = create_cb,
    .write = write_cb,
    .sync = sync_cb
};
const hios_vfs_backend_ops_t *hios_fs_service_proxy_backend_core(void)
{
    return &proxy_core_ops;
}
