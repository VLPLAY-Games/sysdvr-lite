#include "../src/decoder_cedrus.c"
#include <assert.h>
#include <stdarg.h>
static int poll_result=1,revents=POLLPRI,dq_error,reinit_error,bad_index,bad_buffer;
static unsigned dequeues,reinits;
int __wrap_poll(struct pollfd *fds,nfds_t count,int timeout){assert(count==1 && timeout==500 && fds[0].events==POLLPRI);fds[0].revents=(short)revents;return poll_result;}
int __wrap_ioctl(int fd,unsigned long request,...){
    (void)fd;va_list ap;va_start(ap,request);void *arg=va_arg(ap,void *);va_end(ap);
    if(request==VIDIOC_DQBUF){dequeues++;struct v4l2_buffer *b=arg;b->index=bad_index?2:1;b->flags=bad_buffer?V4L2_BUF_FLAG_ERROR:0;return dq_error;}
    assert(request==MEDIA_REQUEST_IOC_REINIT);reinits++;return reinit_error;
}
int main(void){v4l2d d={.vfd=3,.req={4,5,6}};
poll_result=0;assert(complete_request(&d,1));assert(!dequeues && !reinits);
poll_result=-1;assert(complete_request(&d,1));assert(!dequeues && !reinits);
poll_result=1;revents=POLLERR;assert(complete_request(&d,1));assert(!dequeues && !reinits);
revents=POLLPRI|POLLHUP;assert(complete_request(&d,1));assert(!dequeues && !reinits);
revents=POLLPRI;dq_error=-1;assert(complete_request(&d,1));assert(dequeues==1 && !reinits);
dq_error=0;bad_index=1;assert(complete_request(&d,1));assert(dequeues==2 && !reinits);
bad_index=0;bad_buffer=1;assert(complete_request(&d,1));assert(dequeues==3 && !reinits);
bad_buffer=0;reinit_error=-1;assert(complete_request(&d,1));assert(dequeues==4 && reinits==1);
reinit_error=0;assert(!complete_request(&d,1));assert(dequeues==5 && reinits==2);
return 0;}
