/* HIOS capability-bound read/write Block Service client. SPDX-License-Identifier: MIT. */
#include "hios_block_service_rw_client.h"
#include <stdint.h>
#include <string.h>

static int overlap(const void *a,size_t an,const void *b,size_t bn)
{
    const uintptr_t x=(uintptr_t)a,y=(uintptr_t)b;
    if(an>UINTPTR_MAX-x||bn>UINTPTR_MAX-y)return 1;
    return x<y+bn&&y<x+an;
}
static int exchange(hios_block_service_rw_client_t *c,uint32_t opcode,
                    uint64_t lba,uint32_t blocks,void *buffer,size_t bytes)
{
    if(c==NULL||c->active==0u||c->call==NULL||c->next_sequence==0u||
       c->next_sequence==UINT64_MAX) {
        if (c != NULL) { c->active = 0u; }
        return -1;
    }
    memset(&c->request,0,sizeof(c->request));
    memset(&c->response,0,sizeof(c->response));
    c->request.magic=HIOS_BLOCK_SERVICE_MAGIC;
    c->request.version=HIOS_BLOCK_SERVICE_VERSION;
    c->request.opcode=opcode;
    c->request.sequence=c->next_sequence;
    c->request.session=c->session;
    c->request.relative_lba=lba;
    c->request.block_count=blocks;
    c->request.data_bytes=(uint32_t)bytes;
    const hios_block_service_status_t status=c->call(
        c->transport_context,c->caller_badge,&c->request,&c->response,
        buffer,bytes);
    if(c->response.magic!=HIOS_BLOCK_SERVICE_MAGIC||
       c->response.version!=HIOS_BLOCK_SERVICE_VERSION||
       c->response.sequence!=c->request.sequence||
       c->response.status!=(int32_t)status||
       status!=HIOS_BLOCK_SERVICE_OK||
       c->response.write_epoch<c->write_epoch||
       c->response.durable_epoch<c->durable_epoch){
        c->active = 0u;
        return -1;
    }
    ++c->next_sequence;
    c->write_epoch=c->response.write_epoch;
    c->durable_epoch=c->response.durable_epoch;
    return 0;
}
int hios_block_service_rw_client_init(
    hios_block_service_rw_client_t *c,
    hios_block_service_client_call_fn call,void *context,
    uint64_t badge,uint64_t session,uint64_t expected_id,
    uint32_t expected_generation,void *staging,size_t staging_bytes)
{
    if(c==NULL||call==NULL||context==NULL||badge==0u||session==0u||
       expected_id==0u||expected_generation==0u||staging==NULL||
       overlap(c,sizeof(*c),staging,staging_bytes))return -1;
    memset(c,0,sizeof(*c));
    c->call=call;c->transport_context=context;c->caller_badge=badge;
    c->session=session;c->next_sequence=1u;c->staging_buffer=staging;
    c->staging_bytes=staging_bytes;c->active=1u;
    if(exchange(c,HIOS_BLOCK_SERVICE_OP_INFO,0u,0u,NULL,0u)!=0||
       c->response.volume_id!=expected_id||
       c->response.volume_generation!=expected_generation||
       c->response.volume_block_count==0u||
       (c->response.block_size!=HIOS_BLOCK_MIN_SIZE&&
        c->response.block_size!=HIOS_BLOCK_MAX_SIZE)||
       c->response.max_transfer_blocks==0u||
       c->response.max_transfer_blocks>HIOS_BLOCK_MAX_TRANSFER_BLOCKS||
       (c->response.supported_rights&HIOS_BLOCK_SERVICE_RIGHT_ALL)!=
           HIOS_BLOCK_SERVICE_RIGHT_ALL||
       staging_bytes<c->response.block_size){c->active = 0u;
        return -1;}
    c->volume_id=c->response.volume_id;
    c->volume_generation=c->response.volume_generation;
    c->volume_block_count=c->response.volume_block_count;
    c->block_size=c->response.block_size;
    c->rights=c->response.supported_rights;
    c->max_transfer_blocks=c->response.max_transfer_blocks;
    const size_t staging_blocks=staging_bytes/c->block_size;
    if((size_t)c->max_transfer_blocks>staging_blocks)
        c->max_transfer_blocks=(uint32_t)staging_blocks;
    if (c->max_transfer_blocks == 0u) {
        c->active = 0u;
        return -1;
    }
    return 0;
}
static int transfer(hios_block_service_rw_client_t *c,uint64_t lba,
                    uint32_t blocks,void *buffer,size_t bytes,uint32_t opcode)
{
    if(c==NULL||c->active==0u||buffer==NULL||blocks==0u||
       (opcode!=HIOS_BLOCK_SERVICE_OP_READ&&opcode!=HIOS_BLOCK_SERVICE_OP_WRITE)||
       (opcode==HIOS_BLOCK_SERVICE_OP_READ&&
        (c->rights&HIOS_BLOCK_SERVICE_RIGHT_READ)==0u)||
       (opcode==HIOS_BLOCK_SERVICE_OP_WRITE&&
        (c->rights&(HIOS_BLOCK_SERVICE_RIGHT_WRITE|HIOS_BLOCK_SERVICE_RIGHT_FLUSH))!=
         (HIOS_BLOCK_SERVICE_RIGHT_WRITE|HIOS_BLOCK_SERVICE_RIGHT_FLUSH))||
       c->block_size==0u||c->volume_block_count==0u||c->max_transfer_blocks==0u||
       lba>=c->volume_block_count||(uint64_t)blocks>c->volume_block_count-lba||
       (size_t)blocks>SIZE_MAX/c->block_size||
       bytes!=(size_t)blocks*c->block_size||
       overlap(c,sizeof(*c),buffer,bytes)||
       overlap(c->staging_buffer,c->staging_bytes,buffer,bytes)){
        if (c != NULL) { c->active = 0u; }
        return -1;
    }
    uint32_t done=0u;
    while(done<blocks){
        uint32_t n=blocks-done;if(n>c->max_transfer_blocks)n=c->max_transfer_blocks;
        const size_t chunk=(size_t)n*c->block_size;
        uint8_t *staging=c->staging_buffer;
        uint8_t *user=(uint8_t *)buffer+(size_t)done*c->block_size;
        if(opcode==HIOS_BLOCK_SERVICE_OP_WRITE)memcpy(staging,user,chunk);
        if(exchange(c,opcode,lba+done,n,staging,chunk)!=0||
           c->response.bytes_transferred!=chunk||
           (opcode==HIOS_BLOCK_SERVICE_OP_WRITE&&c->response.durable!=0u)){
            c->active = 0u;
        return -1;
        }
        if(opcode==HIOS_BLOCK_SERVICE_OP_READ)memcpy(user,staging,chunk);
        done+=n;
    }
    return 0;
}
int hios_block_service_rw_client_read(
    hios_block_service_rw_client_t *c,uint64_t lba,uint32_t blocks,
    void *dst,size_t bytes)
{return transfer(c,lba,blocks,dst,bytes,HIOS_BLOCK_SERVICE_OP_READ);}
int hios_block_service_rw_client_write(
    hios_block_service_rw_client_t *c,uint64_t lba,uint32_t blocks,
    const void *src,size_t bytes)
{return transfer(c,lba,blocks,(void *)src,bytes,HIOS_BLOCK_SERVICE_OP_WRITE);}
int hios_block_service_rw_client_flush(hios_block_service_rw_client_t *c)
{
    if(c==NULL||c->active==0u||
       (c->rights&(HIOS_BLOCK_SERVICE_RIGHT_WRITE|HIOS_BLOCK_SERVICE_RIGHT_FLUSH))!=
        (HIOS_BLOCK_SERVICE_RIGHT_WRITE|HIOS_BLOCK_SERVICE_RIGHT_FLUSH)){
        if (c != NULL) { c->active = 0u; }
        return -1;
    }
    if(exchange(c,HIOS_BLOCK_SERVICE_OP_FLUSH,0u,0u,NULL,0u)!=0||
       c->response.durable!=1u||
       c->response.durable_epoch!=c->response.write_epoch||
       c->response.durable_epoch<c->write_epoch){
        c->active = 0u;
        return -1;
    }
    return 0;
}
