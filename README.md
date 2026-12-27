# LinuxChat 3.0.2

LinuxChat 使用 C 编写 Linux 服务端和终端客户端，使用 Qt Widgets 编写桌面客户端。用户可以群聊、私聊、查询在线成员、查看统计、搜索及导出本次会话，并下载项目说明。

## 模块分工

| 文件 | 职责 |
|---|---|
| server.c、protocol.h | TCP 连接、epoll 事件、私聊路由、心跳和 sendfile |
| thread_pool.c、thread_pool.h | 四个工作线程，通过互斥锁和条件变量调度任务 |
| client.c | Linux 终端收发 |
| qt_client.cpp、qt_client.pro | Qt 6 异步通信和图形界面 |
| prefork_server.c、pool_demo.c | 独立的预派生进程池与同步 TCP 连接池实验 |
| mq_demo.c | 独立的 System V 消息队列收发与清理 |
| Makefile、test.sh | Linux 编译和集成测试 |

## 快速开始

在 Linux 项目根目录运行，依赖 GCC、Make、Bash、timeout 和 /proc。

~~~bash
bash test.sh
./server 8888
~~~

测试会重新编译，在临时目录启动服务。看到 ALL TESTS PASSED 后再开始演示。另开终端，在同一目录运行以下命令并输入昵称。

~~~bash
./client 127.0.0.1 8888
~~~

服务仅监听本机。Windows 用户可以在有访问权限的环境下使用 SSH 转发，将本地 18888 转到远端 127.0.0.1:8888。在 Qt Creator 中打开 qt_client.pro，选用 Qt 6 MinGW 64-bit，运行后连接 127.0.0.1:18888。详见 [Qt 使用说明](QT客户端说明.md)。

| 操作 | 效果 |
|---|---|
| /who、/stats、/ping | 查询成员、服务统计、心跳 |
| /msg Bob 你好 | 只向 Bob 发送这一条消息 |
| /sendfile README.md | 请求服务启动目录中的 README.md |
| /quit | 离开聊天室 |

### Windows Qt 连接与统计刷新

先在 Linux 启动 `./server 8888`。如果尚未配置 SSH 本地转发，在 PowerShell 中将以下示例的用户名、主机和 SSH 端口替换为实际值。

```powershell
ssh -N -o ExitOnForwardFailure=yes -o ServerAliveInterval=30 -L 127.0.0.1:18888:127.0.0.1:8888 -p 22 user@host
```

保持转发会话在线。Qt 连接 `127.0.0.1:18888`，登录后发送 `/ping`，收到 `/pong` 即可确认服务响应。若一直显示“连接中”，用 `Get-NetTCPConnection -LocalPort 18888 -State Listen` 检查本地监听，再核对 Linux 服务是否仍在运行。

Qt 登录后每秒尝试刷新侧栏统计，下载文件或有待发送数据时跳过本次刷新，断开连接后停止计时。聊天区中的 `/stats` 回复保留查询当时的数值，因此运行时间可能与侧栏不同。

## 同步 TCP 连接池
窗口一运行 ./prefork_server 9999，窗口二运行 ./pool_demo 9999。
观察同一 fd 多次使用，两个槽位合计 24 次，success=24/24。waits 统计等待次数，受调度影响。
窗口一按 Ctrl+C，检查 prefork shutdown cleanly。工作进程阻塞读或 accept 时由父进程用 SIGTERM 终止并回收。
该模块与聊天室独立，连接池复用测试服务的 TCP 连接，不缓存聊天用户。mq_demo 也是独立演示。

## 自查证据
4 同步 connect/read；5 Qt readyRead 信号槽；6 两条持久 TCP 连接；11 Qt Widgets；
13 acquire 条件等待及 release_slot 唤醒；14 互斥锁保护 busy 和计数；3、10、17 查看预派生的三个子进程。
录制实际输出后填写时间点。未提供 TLS、通用文件下载。适用于课程小规模演示。

## 私聊与检索
服务端和 Qt 一起更新。双击右栏成员，在 /msg Bob 后输入正文，回车只私聊一次。下一条普通消息仍发到公共频道。
DM-OK 表示服务器已写入对方套接字，不代表已读。昵称区分大小写，不能重复，没有身份认证或端到端加密。私聊不写入 chat.log。
搜索框按回车逐条匹配当前会话。手动重新登录清空窗口。旧版服务端不支持私聊，终端客户端请勿向旧版发送 /msg。
在新目录执行 sh test.sh 验证分段私聊、第三方隔离及日志排除。脚本需要 Bash、timeout 和 Linux /proc。

Qt 3.0 增加成员头像、会话导出和中文统计。沿用 2.2.1 Linux 端与 Bash 测试脚本。
