/* HIOS read/write Block Service client tests. SPDX-License-Identifier: MIT. */
#include "hios_block_service_rw_client.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define BS 512u
#define BC 8u
#define VID UINT64_C(0x1111222233334444)
#define RB UINT64_C(0xb701)
#define RO UINT64_C(0xb702)
typedef struct {uint8_t volatile_data[BS*BC],durable_data[BS*BC];uint32_t flushes;uint8_t fail_flush,short_write;} image_t;
static unsigned checks;
#define CHECK(x) do{++checks;if(!(x)){fprintf(stderr,"FAIL %s:%d: %s\n",__FILE__,__LINE__,#x);return 1;}}while(0)
static hios_block_provider_status_t rd(void *c,uint64_t l,uint32_t n,void *b,size_t z,size_t *d)
{image_t *i=c;if(!i||!b||!d||!n||l>=BC||(uint64_t)n>BC-l||z!=(size_t)n*BS)return HIOS_BLOCK_PROVIDER_IO_ERROR;memcpy(b,i->volatile_data+(size_t)l*BS,z);*d=z;return HIOS_BLOCK_PROVIDER_OK;}
static hios_block_provider_status_t wr(void *c,uint64_t l,uint32_t n,const void *b,size_t z,size_t *d)
{image_t *i=c;if(!i||!b||!d||!n||l>=BC||(uint64_t)n>BC-l||z!=(size_t)n*BS)return HIOS_BLOCK_PROVIDER_IO_ERROR;size_t done=z;if(i->short_write&&done>17u)done-=17u;memcpy(i->volatile_data+(size_t)l*BS,b,done);*d=done;return HIOS_BLOCK_PROVIDER_OK;}
static hios_block_provider_status_t fl(void *c)
{image_t *i=c;if(!i)return HIOS_BLOCK_PROVIDER_IO_ERROR;if(i->fail_flush)return HIOS_BLOCK_PROVIDER_IO_ERROR;memcpy(i->durable_data,i->volatile_data,sizeof(i->durable_data));++i->flushes;return HIOS_BLOCK_PROVIDER_OK;}
static hios_block_service_status_t direct(void *c,uint64_t b,const hios_block_service_request_t *q,hios_block_service_response_t *r,void *buf,size_t n)
{return hios_block_service_dispatch(c,b,q,r,buf,n);}
int main(void)
{
 image_t image;hios_block_provider_t p;hios_block_service_t svc;
 hios_block_service_rw_client_t client,ro_client;uint64_t rw=0,ro=0;
 uint8_t staging[BS*2u],source[BS*3u],readback[BS*3u];
 memset(&image,0,sizeof(image));for(size_t i=0;i<sizeof(source);++i)source[i]=(uint8_t)(i*13u+7u);
 memset(&p,0,sizeof(p));p.context=&image;p.context_bytes=sizeof(image);p.device_id=UINT64_C(0x48494f5352573031);
 p.block_count=BC;p.generation=3u;p.block_size=BS;p.max_transfer_blocks=4u;p.read=rd;p.write=wr;p.flush=fl;
 CHECK(hios_block_service_init(&svc,&p,9u)==HIOS_BLOCK_SERVICE_OK);
 CHECK(hios_block_service_grant(&svc,RB,VID,3u,0u,BC,HIOS_BLOCK_SERVICE_RIGHT_ALL,&rw)==HIOS_BLOCK_SERVICE_OK);
 CHECK(hios_block_service_grant(&svc,RO,VID,3u,0u,BC,HIOS_BLOCK_SERVICE_RIGHT_INFO|HIOS_BLOCK_SERVICE_RIGHT_READ,&ro)==HIOS_BLOCK_SERVICE_OK);
 CHECK(hios_block_service_rw_client_init(&ro_client,direct,&svc,RO,ro,VID,3u,staging,sizeof(staging))==-1);
 CHECK(ro_client.active==0u);
 CHECK(hios_block_service_rw_client_init(&client,direct,&svc,RB,rw,VID,3u,staging,sizeof(staging))==0);
 CHECK(client.active==1u&&client.next_sequence==2u&&client.max_transfer_blocks==2u);
 CHECK(hios_block_service_rw_client_write(&client,2u,3u,source,sizeof(source))==0);
 CHECK(client.write_epoch==2u&&client.durable_epoch==0u);
 CHECK(memcmp(image.volatile_data+2u*BS,source,sizeof(source))==0);
 CHECK(memcmp(image.durable_data+2u*BS,source,sizeof(source))!=0);
 memset(readback,0,sizeof(readback));
 CHECK(hios_block_service_rw_client_read(&client,2u,3u,readback,sizeof(readback))==0);
 CHECK(memcmp(readback,source,sizeof(source))==0);
 CHECK(hios_block_service_rw_client_flush(&client)==0);
 CHECK(client.durable_epoch==client.write_epoch&&image.flushes==1u);
 CHECK(memcmp(image.durable_data+2u*BS,source,sizeof(source))==0);
 image.short_write=1u;
 CHECK(hios_block_service_rw_client_write(&client,0u,1u,source,BS)==-1);
 CHECK(client.active==0u);
 printf("HIOS_BLOCK_SERVICE_RW_CLIENT_TEST_PASS checks=%u writes=%llu flushes=%u readonly_rejected=1\n",checks,(unsigned long long)svc.write_epoch,image.flushes);
 return 0;
}
