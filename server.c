/*
 * LinuxChat 服务端
 * 姓名：罗锦旺    学号：924117720113    账号：c60
 *
 * 功能：epoll 管理连接 + 4 线程线程池处理消息
 *       支持 /who /ping /sendfile 路径 /quit，聊天的加入/离开广播与 chat.log 日志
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
    } else if (!strncmp(p->data, "/sendfile ", 10)) {
        /* 去掉客户端输入末尾的 \r\n，否则 open 会带上换行符导致失败 */
        char path[256];
        snprintf(path, sizeof path, "%.*s", p->n - 10, p->data + 10);
        path[strcspn(path, "\r\n")] = 0;

        int fd = open(path, O_RDONLY);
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

int main(int argc, char **argv)
{
    int port = argc > 1 ? atoi(argv[1]) : CHAT_PORT;
    logfp = fopen("chat.log", "a");

    int s = socket(AF_INET, SOCK_STREAM, 0);
    int yes = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes);
    struct sockaddr_in a = {
        .sin_family = AF_INET,
        .sin_addr.s_addr = htonl(INADDR_ANY),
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
                if (c >= MAX_CLIENTS) {
                    close(c);
                    continue;
                }
                char name[MAX_NAME];
                int r = recv(c, name, sizeof name - 1, 0);
                if (r <= 0) {
                    close(c);
                    continue;
                }
                name[r] = 0;
                name[strcspn(name, "\r\n")] = 0;

                pthread_mutex_lock(&users_lock);
                users[c].fd = c;
                users[c].last_seen = time(0);
                snprintf(users[c].name, sizeof users[c].name, "%s", name[0] ? name : "guest");
                char joined[64];
                snprintf(joined, sizeof joined, "[server] %s joined\n", users[c].name);
                pthread_mutex_unlock(&users_lock);

                e.events = EPOLLIN | EPOLLRDHUP;
                e.data.fd = c;
                epoll_ctl(ep, EPOLL_CTL_ADD, c, &e);

                const char *cmds = "commands: /who /ping /sendfile path /quit\n";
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
                b[r] = 0;
                struct task *p = calloc(1, sizeof *p);
                if (!p) continue;
                p->from = fd;
                p->n = r;
                memcpy(p->data, b, r);
                pool_submit(&pool, job, p);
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