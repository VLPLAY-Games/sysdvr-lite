#define _GNU_SOURCE
#include "dock_notify.h"
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

void dock_notify_progress(double now) {
    static double next;
    static int fd=-2;
    static struct sockaddr_un address;
    static socklen_t length;
    if(fd==-2) {
        fd=-1;
        const char *path=getenv("NOTIFY_SOCKET");
        if(!path || !*path || strlen(path)>=sizeof address.sun_path)return;
        address.sun_family=AF_UNIX;
        strcpy(address.sun_path,path);
        length=(socklen_t)(offsetof(struct sockaddr_un,sun_path)+strlen(path)+1);
        if(path[0]=='@'){address.sun_path[0]=0;length--;}
        fd=socket(AF_UNIX,SOCK_DGRAM|SOCK_CLOEXEC|SOCK_NONBLOCK,0);
    }
    if(fd<0 || now<next)return;
    next=now+1;
    static const char message[]="WATCHDOG=1";
    (void)sendto(fd,message,sizeof message-1,MSG_NOSIGNAL,(struct sockaddr *)&address,length);
}

void dock_notify_ready(void) {
    static int notified;
    if(notified)return;
    const char *path=getenv("NOTIFY_SOCKET");
    if(!path || !*path || strlen(path)>=sizeof(((struct sockaddr_un *)0)->sun_path))return;
    struct sockaddr_un address={.sun_family=AF_UNIX};
    strcpy(address.sun_path,path);
    socklen_t length=(socklen_t)(offsetof(struct sockaddr_un,sun_path)+strlen(path)+1);
    if(path[0]=='@'){address.sun_path[0]=0;length--;}
    int fd=socket(AF_UNIX,SOCK_DGRAM|SOCK_CLOEXEC|SOCK_NONBLOCK,0);
    if(fd<0)return;
    static const char message[]="READY=1";
    if(sendto(fd,message,sizeof message-1,MSG_NOSIGNAL,(struct sockaddr *)&address,length)==sizeof message-1)notified=1;
    close(fd);
}
