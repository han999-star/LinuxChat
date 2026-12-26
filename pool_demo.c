#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <signal.h>
#include <pthread.h>
#include <string.h>
#include <arpa/inet.h>
#include <sys/time.h>

enum { SIZE=2, THREADS=6, ROUNDS=4 };
static int fd[SIZE],busy[SIZE],uses[SIZE],waits,success;
static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t available=PTHREAD_COND_INITIALIZER;

static int acquire(void) {
    pthread_mutex_lock(&lock);
    for(;;){
        for(int i=0;i<SIZE;i++) if(!busy[i]){
            busy[i]=1;
            uses[i]++;
            pthread_mutex_unlock(&lock);
            return i;
        }
        waits++;
        pthread_cond_wait(&available,&lock);
    }
}
static void release_slot(int i,int ok) {
    pthread_mutex_lock(&lock);
    success+=ok;
    busy[i]=0;
    pthread_cond_signal(&available);
    pthread_mutex_unlock(&lock);
}
static void *worker(void *arg){
    for(int k=0;k<ROUNDS;k++){
        int i=acquire();
        char reply[100]={0};
        int n=0;
        if(dprintf(fd[i],"request %d %d\n",*(int*)arg,k)>0){
            while(n<99&&read(fd[i],reply+n,1)==1)
                if(reply[n++]=='\n') break;
        }
        int ok=n>0&&reply[n-1]=='\n'&&!strncmp(reply,"[prefork] received pid=",23);
        printf("thread=%d slot=%d fd=%d %s",*(int*)arg,i,fd[i],ok?reply:"failed\n");
        usleep(50000);
        release_slot(i,ok);
        if(!ok) break;
    }
    return NULL;
}
int main(int argc,char **argv){
    signal(SIGPIPE,SIG_IGN);
    int port=argc>1?atoi(argv[1]):9999;
    if(port<1||port>65535) return 2;
    struct sockaddr_in a={.sin_family=AF_INET,.sin_addr.s_addr=htonl(INADDR_LOOPBACK),.sin_port=htons(port)};
    struct timeval tv={3,0};
    for(int i=0;i<SIZE;i++){
        fd[i]=socket(AF_INET,SOCK_STREAM,0);
        if(connect(fd[i],(void*)&a,sizeof a)){perror("connect");return 1;}
        setsockopt(fd[i],SOL_SOCKET,SO_RCVTIMEO,&tv,sizeof tv);
    }
    pthread_t threads[THREADS];
    int id[THREADS],n=0;
    for(;n<THREADS;n++){
        id[n]=n;
        if(pthread_create(&threads[n],NULL,worker,&id[n])) break;
    }
    for(int i=0;i<n;i++) pthread_join(threads[i],NULL);
    for(int i=0;i<SIZE;i++) close(fd[i]);
    printf("connections=2 uses=%d,%d waits=%d success=%d/24\n",uses[0],uses[1],waits,success);
    return success!=THREADS*ROUNDS;
}
