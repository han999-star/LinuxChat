#include <sys/time.h>
/*
 * LinuxChat 服务端
 *
 * 功能：epoll 管理连接 + 4 线程线程池处理消息
 *       支持 /who /stats /ping /sendfile 路径 /quit，聊天的加入/离开广播与 chat.log 日志
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <time.h>
#include <fcntl.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/epoll.h>
#include <sys/sendfile.h>
#include <signal.h>
#include <sys/stat.h>
#include "thread_pool.h"
#include "protocol.h"

#define MAX_EVENTS  64
#define MAX_CLIENTS 65536

struct user {
    int fd;
    char name[MAX_NAME];
    time_t last_seen;
};

static struct user users[MAX_CLIENTS];
static pthread_mutex_t users_lock = PTHREAD_MUTEX_INITIALIZER;
static FILE *logfp;
static pthread_mutex_t log_lock = PTHREAD_MUTEX_INITIALIZER;
static time_t started_at;
static long msgs_total;
static pthread_mutex_t stats_lock = PTHREAD_MUTEX_INITIALIZER;

/* 线程安全地写一行日志到 chat.log（每行开头是 unix 时间戳） */
static void logline(const char *s)
{
    pthread_mutex_lock(&log_lock);
    if (logfp) {
        fprintf(logfp, "%ld %s", (long)time(NULL), s);
        fflush(logfp);
    }
    pthread_mutex_unlock(&log_lock);
}

/* 群发给除 except 以外的所有在线用户 */
static void send_all(const char *s, int except)
{
    pthread_mutex_lock(&users_lock);
    for (int i = 0; i < MAX_CLIENTS; i++)
        if (users[i].fd > 0 && users[i].fd != except)
            send(users[i].fd, s, strlen(s), MSG_NOSIGNAL);
    pthread_mutex_unlock(&users_lock);
}

/* 在事件循环中按完整行路由，不把私信交给广播任务。 */
static void direct_message(int from,char *line)
{
    char output[MAX_TEXT+2*MAX_NAME+32];
    const char *err="DM-ERROR unavailable\n";
    char *target=line+5;
    char *body=strchr(target,' ');
    if(body) *body++=0;
    pthread_mutex_lock(&users_lock);
    users[from].last_seen=time(NULL);
    int delivered=0;
    if(body && *body && *target && users[from].fd){
        for(int i=0;i<MAX_CLIENTS;i++){
            if(!users[i].fd || i==from || strcmp(users[i].name,target)) continue;
            int n=snprintf(output,sizeof output,"DM-FROM %s %s\n",users[from].name,body);
            if(send(i,output,n,MSG_NOSIGNAL)==n){
                n=snprintf(output,sizeof output,"DM-OK %s %s\n",target,body);
                send(from,output,n,MSG_NOSIGNAL);
                delivered=1;
            }
            break;
        }
    }
    if(!delivered) send(from,err,strlen(err),MSG_NOSIGNAL);
    pthread_mutex_unlock(&users_lock);
}

/* 线程池里执行的任务：分发命令或广播聊天 */
struct task {
    int from;
    int n;
    char data[MAX_TEXT];
};

static void job(void *arg)
{
    struct task *p = arg;
    char out[MAX_TEXT + MAX_NAME + 32];

    pthread_mutex_lock(&users_lock);
    if (p->from < 0 || p->from >= MAX_CLIENTS || !users[p->from].fd) {
        pthread_mutex_unlock(&users_lock);
        free(p);
        return;
    }
    users[p->from].last_seen = time(0);
    char name[MAX_NAME];
    snprintf(name, sizeof name, "%s", users[p->from].name);
    pthread_mutex_unlock(&users_lock);

    if (!strncmp(p->data, "/ping", 5)) {
        send(p->from, "/pong\n", strlen("/pong\n"), 0);
    } else if (!strncmp(p->data, "/who", 4)) {
        char list[MAX_TEXT] = "online: ";
        pthread_mutex_lock(&users_lock);
        for (int i = 0; i < MAX_CLIENTS; i++)
            if (users[i].fd > 0) {
                strncat(list, users[i].name, sizeof(list) - strlen(list) - 1);
                strncat(list, " ", sizeof(list) - strlen(list) - 1);
            }
        pthread_mutex_unlock(&users_lock);
        strncat(list, "\n", sizeof(list) - strlen(list) - 1);
        send(p->from, list, strlen(list), 0);
    } else if (!strncmp(p->data, "/stats", 6)) {
        int online = 0;
        pthread_mutex_lock(&users_lock);
        for (int i = 0; i < MAX_CLIENTS; i++)
            if (users[i].fd > 0) online++;
        pthread_mutex_unlock(&users_lock);
        pthread_mutex_lock(&stats_lock);
        long msgs = msgs_total;
        pthread_mutex_unlock(&stats_lock);
        char line[128];
        snprintf(line, sizeof line, "stats: online=%d messages=%ld uptime=%lds\n",
                 online, msgs, (long)(time(0) - started_at));
        send(p->from, line, strlen(line), 0);
    } else if (!strncmp(p->data, "/sendfile ", 10)) {
        /* 去掉客户端输入末尾的 \r\n，否则 open 会带上换行符导致失败 */
        char path[256];
        snprintf(path, sizeof path, "%.*s", p->n - 10, p->data + 10);
        path[strcspn(path, "\r\n")] = 0;

        int fd = strcmp(path, "README.md") ? -1 : open("README.md", O_RDONLY | O_NOFOLLOW);
        if (fd < 0) {
            send(p->from, "file open failed\n", strlen("file open failed\n"), 0);
        } else {
            struct stat st;
            if (fstat(fd, &st) == 0) {
                char h[320];
                snprintf(h, sizeof h, "FILE %s %lld\n", path, (long long)st.st_size);
                send(p->from, h, strlen(h), 0);
                sendfile(p->from, fd, 0, st.st_size);   /* 零拷贝发送文件内容 */
            }
            close(fd);
        }
    } else if (!strncmp(p->data, "/quit", 5)) {
        send(p->from, "bye\n", strlen("bye\n"), 0);
        shutdown(p->from, SHUT_WR);                     /* 让客户端读到 bye 和 EOF 后退出 */
    } else {
        snprintf(out, sizeof out, "[%s] %.*s", name, p->n, p->data);
        send_all(out, p->from);
        logline(out);
        pthread_mutex_lock(&stats_lock);
        msgs_total++;
        pthread_mutex_unlock(&stats_lock);
    }
    free(p);
}

/* 客户端断开：清空用户表并广播离开消息 */
static void remove_user(int fd)
{
    char n[MAX_NAME] = "user";
    pthread_mutex_lock(&users_lock);
    if (fd >= 0 && fd < MAX_CLIENTS) {
        snprintf(n, sizeof n, "%s", users[fd].name);
        users[fd].fd = 0;
    }
    pthread_mutex_unlock(&users_lock);
    char m[64];
    snprintf(m, sizeof m, "[server] %s left\n", n);
    send_all(m, fd);
    logline(m);
}

static char partial[MAX_CLIENTS][MAX_TEXT];
static int used[MAX_CLIENTS];

int main(int argc, char **argv)
{
    int port = argc > 1 ? atoi(argv[1]) : CHAT_PORT;
    started_at = time(0);
    signal(SIGPIPE, SIG_IGN);
    logfp = fopen("chat.log", "a");

    int s = socket(AF_INET, SOCK_STREAM, 0);
    int yes = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes);
    struct sockaddr_in a = {
        .sin_family = AF_INET,
        .sin_addr.s_addr = htonl(INADDR_LOOPBACK),
        .sin_port = htons(port)
    };
    if (bind(s, (void *)&a, sizeof a) || listen(s, 32)) {
        perror("bind/listen");
        return 1;
    }

    int ep = epoll_create1(0);
    struct epoll_event e = {.events = EPOLLIN, .data.fd = s};
    epoll_ctl(ep, EPOLL_CTL_ADD, s, &e);

    thread_pool_t pool;
    if (pool_init(&pool, 4)) {
        perror("thread pool");
        return 1;
    }
    struct epoll_event ev[MAX_EVENTS];
    printf("chat server listening on %d workers=4\n", port);
    fflush(stdout);

    for (;;) {
        int n = epoll_wait(ep, ev, MAX_EVENTS, 1000);
        for (int i = 0; i < n; i++) {
            int fd = ev[i].data.fd;
            if (fd == s) {
                int c = accept(s, 0, 0);
                if(c<0) continue;
                if (c >= MAX_CLIENTS) {
                    close(c);
                    continue;
                }
                char name[MAX_NAME];
                struct timeval timeout={5,0};
                setsockopt(c,SOL_SOCKET,SO_RCVTIMEO,&timeout,sizeof timeout);
                setsockopt(c,SOL_SOCKET,SO_SNDTIMEO,&timeout,sizeof timeout);
                int len=0;
                char ch=0;
                while(len<MAX_NAME-1 && recv(c,&ch,1,0)==1 && ch!='\n'){
                    if(ch=='\r') continue;
                    if((unsigned char)ch<=32) break;
                    name[len++]=ch;
                }
                name[len]=0;
                if(!len || ch!='\n' || !strcmp(name,"server")){
                    close(c); continue;
                }
                pthread_mutex_lock(&users_lock);
                int duplicate=0;
                for(int k=0;k<MAX_CLIENTS;k++)
                    if(users[k].fd && !strcmp(users[k].name,name)){duplicate=1;break;}
                if(duplicate){
                    pthread_mutex_unlock(&users_lock);
                    dprintf(c,"Nickname already in use\n");
                    close(c); continue;
                }
                used[c]=0;
                users[c].fd = c;
                users[c].last_seen = time(0);
                snprintf(users[c].name, sizeof users[c].name, "%s", name[0] ? name : "guest");
                char joined[64];
                snprintf(joined, sizeof joined, "[server] %s joined\n", users[c].name);
                pthread_mutex_unlock(&users_lock);

                e.events = EPOLLIN | EPOLLRDHUP;
                e.data.fd = c;
                epoll_ctl(ep, EPOLL_CTL_ADD, c, &e);

                const char *cmds = "commands: /who /msg /stats /ping /sendfile path /quit\n";
                send(c, cmds, strlen(cmds), 0);
                send_all(joined, c);
                logline(joined);
            } else {
                char b[MAX_TEXT];
                int r = recv(fd, b, sizeof b - 1, 0);
                if (r <= 0) {
                    epoll_ctl(ep, EPOLL_CTL_DEL, fd, 0);
                    remove_user(fd);
                    close(fd);
                    continue;
                }
                for(int k=0;k<r;k++){
                    if(!b[k] || used[fd]>=MAX_TEXT-2){
                        shutdown(fd,SHUT_RDWR); break;
                    }
                    if(b[k]=='\r') continue;
                    if(b[k]!='\n'){partial[fd][used[fd]++]=b[k];continue;}
                    int len=used[fd];
                    used[fd]=0;
                    char *line=partial[fd];
                    line[len]=0;
                    if(!len) continue;
                    if(!strncmp(line,"/msg ",5)){direct_message(fd,line);continue;}
                    if(!strncmp(line,"/msg",4)){dprintf(fd,"DM-ERROR syntax\n");continue;}
                    struct task *p=calloc(1,sizeof *p);
                    if(!p) continue;
                    p->from=fd;
                    p->n=len+1;
                    memcpy(p->data,line,len);
                    p->data[len]='\n';
                    if(pool_submit(&pool,job,p)) free(p);
                }

            }
        }

        /* 120 秒没有任何活动的连接，服务端主动断开 */
        time_t now = time(0);
        pthread_mutex_lock(&users_lock);
        for (int fd = 0; fd < MAX_CLIENTS; fd++)
            if (users[fd].fd > 0 && now - users[fd].last_seen > IDLE_TIMEOUT) {
                shutdown(fd, SHUT_RDWR);
                users[fd].fd = 0;
            }
        pthread_mutex_unlock(&users_lock);
    }
    return 0;
}