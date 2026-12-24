/*
 * LinuxChat 客户端
 * 姓名：罗锦旺    学号：924117720113    账号：c60
 *
 * 用法：./client <服务器IP> <端口>，先输入昵称，再输入聊天内容或命令：
 *   /who  /ping  /sendfile 路径  /quit
 */
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <time.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <arpa/inet.h>
#include "protocol.h"

int main(int argc, char **argv)
{
    if (argc < 3) {
        fprintf(stderr, "usage: %s host port\n", argv[0]);
        return 1;
    }

    int s = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in a = {0};
    a.sin_family = AF_INET;
    a.sin_port = htons(atoi(argv[2]));
    inet_pton(AF_INET, argv[1], &a.sin_addr);
    if (connect(s, (void *)&a, sizeof a)) {
        perror("connect");
        return 1;
    }

    char b[MAX_TEXT], name[MAX_NAME];
    printf("nickname: ");
    fflush(stdout);
    if (!fgets(name, sizeof name, stdin))
        return 1;
    send(s, name, strlen(name), 0);

    time_t last = time(NULL);
    int quitting = 0;

    for (;;) {
        fd_set f;
        FD_ZERO(&f);
        if (!quitting) FD_SET(0, &f);
        FD_SET(s, &f);
        struct timeval tv = {5, 0};
        select(s + 1, &f, 0, 0, &tv);

        /* 每隔 HEARTBEAT_SEC 秒自动发一次心跳 */
        if (!quitting && time(NULL) - last >= HEARTBEAT_SEC) {
            send(s, "/ping\n", 6, 0);
            last = time(NULL);
        }

        if (!quitting && FD_ISSET(0, &f)) {
            int n = read(0, b, sizeof b - 1);
            if (n <= 0)
                break;
            b[n] = 0;
            send(s, b, n, 0);
            if (!strncmp(b, "/quit", 5))
                quitting = 1;   /* 发完 /quit 不马上退出，等服务器回 bye、关闭连接后再走 */
        }

        if (FD_ISSET(s, &f)) {
            int n = read(s, b, sizeof b - 1);
            if (n <= 0)
                break;
            b[n] = 0;
            if (write(1, b, n) < 0)
                break;
        }
    }

    close(s);
    return 0;
}