# LinuxChat Makefile —— 姓名：罗锦旺  学号：924117720113  账号：c60
CC=gcc
CFLAGS=-Wall -Wextra -O2 -pthread
all: server client
server: server.c thread_pool.c thread_pool.h
	$(CC) $(CFLAGS) -o $@ server.c thread_pool.c
client: client.c
	$(CC) $(CFLAGS) -o $@ client.c
clean:
	rm -f server client *.o
