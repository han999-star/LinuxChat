#include <sys/time.h>
#include <stdio.h>
#include <stdlib.h>
#include <signal.h>
#include <unistd.h>
#include <errno.h>
#include <sys/wait.h>
#include <arpa/inet.h>

static void serve(int listener) {
    signal(SIGTERM,SIG_DFL);
    signal(SIGINT,SIG_IGN);
    for (;;) {
        int fd=accept(listener,NULL,NULL);
        if(fd<0) { if(errno==EINTR) continue; _exit(1); }
        struct timeval tv={10,0};
        setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&tv,sizeof tv);
        setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&tv,sizeof tv);
        char ch;
        int length=0;
        while(read(fd,&ch,1)==1) {
            if(++length>1024) break;
            if(ch!='\n') continue;
            if(dprintf(fd,"[prefork] received pid=%ld\n",(long)getpid())<0) break;
            length=0;
        }
        close(fd);
    }
}
int main(int argc,char **argv) {
    int port=argc>1?atoi(argv[1]):9999;
    if(port<1||port>65535) return 2;
    int s=socket(AF_INET,SOCK_STREAM,0),yes=1;
    setsockopt(s,SOL_SOCKET,SO_REUSEADDR,&yes,sizeof yes);
    struct sockaddr_in addr={.sin_family=AF_INET,.sin_addr.s_addr=htonl(INADDR_LOOPBACK),.sin_port=htons(port)};
    if(bind(s,(void*)&addr,sizeof addr)||listen(s,32)){perror("listen");return 1;}
    signal(SIGPIPE,SIG_IGN);
    sigset_t mask;
    sigemptyset(&mask);
    sigaddset(&mask,SIGINT); sigaddset(&mask,SIGTERM); sigaddset(&mask,SIGCHLD);
    sigprocmask(SIG_BLOCK,&mask,NULL);
    pid_t ids[3];
    int count=0,rc=1;
    for(;count<3;count++) {
        ids[count]=fork();
        if(ids[count]<0){perror("fork");break;}
        if(!ids[count]){
            signal(SIGTERM,SIG_DFL); signal(SIGINT,SIG_IGN);
            sigprocmask(SIG_UNBLOCK,&mask,NULL);
            serve(s); _exit(1);
        }
    }
    close(s);
    if(count==3){
        printf("prefork server port=%d workers=3 parent=%ld\n",port,(long)getpid());
        fflush(stdout);
        int sig;
        if(!sigwait(&mask,&sig)&&sig!=SIGCHLD) rc=0;
    }
    for(int i=0;i<count;i++) kill(ids[i],SIGTERM);
    for(int i=0;i<count;i++) while(waitpid(ids[i],NULL,0)<0&&errno==EINTR){}
    if(!rc) puts("prefork shutdown cleanly");
    return rc;
}
