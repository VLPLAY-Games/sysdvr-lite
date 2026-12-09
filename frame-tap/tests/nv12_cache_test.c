#include "../src/sink_nv12.c"
#include <assert.h>
#include <errno.h>
static unsigned imports,adds,removes,leases,commits;
static int reject;
int __wrap_drmPrimeFDToHandle(int fd,int prime,uint32_t *handle){(void)fd;(void)prime;imports++;*handle=123;return 0;}
int __wrap_drmModeAddFB2(int fd,uint32_t w,uint32_t h,uint32_t format,const uint32_t handles[4],const uint32_t pitches[4],const uint32_t offsets[4],uint32_t *fb,uint32_t flags){(void)fd;(void)w;(void)h;(void)format;(void)handles;(void)pitches;(void)offsets;(void)flags;*fb=++adds;return 0;}
int __wrap_drmIoctl(int fd,unsigned long request,void *arg){(void)fd;(void)request;(void)arg;return 0;}
int __wrap_drmModeRmFB(int fd,uint32_t fb){(void)fd;(void)fb;removes++;return 0;}
int __wrap_drmModeAtomicCommit(int fd,const drmModeAtomicReq *req,uint32_t flags,void *data){(void)fd;(void)req;(void)flags;(void)data;commits++;return reject?-1:0;}
int __wrap_drmCrtcGetSequence(int fd,uint32_t crtc,uint64_t *seq,uint64_t *ns){(void)fd;(void)crtc;*seq=1;*ns=42;return 0;}
static void retain(void *owner,int id){(void)owner;(void)id;leases++;}
static void release(void *owner,int id){(void)owner;(void)id;assert(leases);leases--;}
static int allocation(void){char path[]="/tmp/sft-cache-XXXXXX";int fd=mkstemp(path);assert(fd>=0);unlink(path);return fd;}
int main(void){
 nv12_scanout p={.w=1920,.h=1080};
 frame f={.fmt=PIX_NV12,.width=1920,.height=1088,.stride={1920,1920},.dmabuf_fd=allocation(),.retain=retain,.release=release};
 assert(!nv12_scanout_test(&p,&f));assert(adds==1 && leases==0);
 uint64_t tick=0;assert(!nv12_scanout_show(&p,&f,&tick));assert(tick==42 && leases==1);
 assert(!nv12_scanout_show(&p,&f,&tick));assert(imports==1 && adds==1 && removes==0 && leases==1);
 uint32_t first=p.fb;
 /* Same descriptor number, different allocation: must not hit stale cache. */
 int newer=allocation();assert(dup2(newer,f.dmabuf_fd)==f.dmabuf_fd);close(newer);
 assert(!nv12_scanout_show(&p,&f,&tick));assert(adds==2 && p.fb!=first && leases==1);
 first=p.fb;
 /* Geometry change also invalidates a cache key; failed commit keeps front. */
 f.stride[0]=f.stride[1]=2048;reject=1;
 assert(nv12_scanout_show(&p,&f,&tick));assert(p.fb==first && leases==1 && adds==3);
 unsigned before=removes;assert(nv12_scanout_clear(&p));assert(removes==before && leases==1 && p.fb==first);
 reject=0;assert(!nv12_scanout_clear(&p));assert(leases==0 && removes==3 && !p.fb);
 /* Reset invalidates imports even if owner/index/fd/layout are identical. */
 assert(!nv12_scanout_show(&p,&f,&tick));assert(adds==4 && leases==1);
 first=p.fb;
 for(int i=0;i<CACHE_SIZE+3;i++){
  newer=allocation();assert(dup2(newer,f.dmabuf_fd)==f.dmabuf_fd);close(newer);
  assert(!nv12_scanout_test(&p,&f));assert(p.fb==first && leases==1);
 }
 unsigned occupied=0;int pins[CACHE_SIZE];
 for(int i=0;i<CACHE_SIZE;i++)if(p.cache[i].fb)pins[occupied++]=p.cache[i].fd;
 assert(occupied==CACHE_SIZE);
 assert(!nv12_scanout_clear(&p));assert(!leases && removes==adds);
 for(unsigned i=0;i<occupied;i++){errno=0;assert(fcntl(pins[i],F_GETFD)==-1 && errno==EBADF);}
 assert(!nv12_scanout_clear(&p));close(f.dmabuf_fd);
 return 0;
}
