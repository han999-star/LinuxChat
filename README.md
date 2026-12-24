# LinuxChat

Linux 程序设计课程综合项目：基于 TCP 的多人聊天室。

- 姓名：罗锦旺
- 学号：924117720113
- 服务器账号：c60
- 运行环境：Linux（Ubuntu 20.04+），gcc，pthread

## 项目结构

```text
LinuxChat/
├── server.c        服务端：epoll 事件循环 + 线程池派发消息
├── client.c        客户端：select 同时监听键盘和服务器消息
├── thread_pool.c   线程池实现：互斥锁 + 条件变量
├── thread_pool.h   线程池接口
├── protocol.h      公共宏：端口 8888、昵称长度、心跳与超时时间
├── Makefile
├── README.md
└── .gitignore
```

## 已实现

- TCP 服务端和客户端
- `epoll` 多连接事件循环
- 4 线程线程池（`thread_pool.c`：互斥锁 + 条件变量）
- 互斥锁保护在线用户表、日志文件；`send_all` 广播
- 用户昵称、加入和离开广播
- `/who` 在线列表
- `/ping` → `/pong` 心跳，客户端每 30 秒自动发送
- 120 秒无活动连接清理
- `/sendfile 文件名` 使用 `sendfile` 零拷贝发送文件（路径相对服务器启动目录）
- `chat.log` 运行日志
- `/quit` 主动退出，服务器回复 `bye` 并广播离开

## 编译运行

```bash
make
./server 8888
./client 127.0.0.1 8888
```

客户端先输入昵称。聊天命令：

```text
/who
/ping
/sendfile README.md
/quit
```

## 使用说明

- 自己发的普通消息不会回显给自己，只有其他在线用户能看到；用两个客户端互测。
- `/sendfile README.md` 里的路径是相对**服务器进程的工作目录**（启动 server 时所在的 `~/LinuxChat`）。
- 客户端每 30 秒自动发一次 `/ping`，所以终端里会周期性多出一行 `/pong`，属正常现象。
- 直接关闭客户端窗口，服务器会广播 `[server] 昵称 left`；服务器本身继续运行。

## 演示建议

打开三个终端：第一个跑 `./server 8888`，后两个跑 `./client 127.0.0.1 8888`，依次展示两个客户端互聊、`/who`、`/ping`、`/sendfile README.md`、`/quit`、`chat.log` 和进程清理。

## 仍未实现

数据库连接池、TLS 加密、System V 消息队列、`prefork`。这些功能可以作为加分扩展，但不能把“未实现”填成“达成”。