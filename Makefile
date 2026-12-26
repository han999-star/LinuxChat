CC=gcc
CFLAGS=-Wall -Wextra -O2 -pthread
all: server client mq_demo prefork_server pool_demo
server: server.c thread_pool.c thread_pool.h protocol.h
	$(CC) $(CFLAGS) -o $@ server.c thread_pool.c
client: client.c protocol.h
	$(CC) $(CFLAGS) -o $@ client.c
mq_demo: mq_demo.c
	$(CC) $(CFLAGS) -o $@ mq_demo.c
prefork_server: prefork_server.c
	$(CC) $(CFLAGS) -o $@ prefork_server.c
clean:
	rm -f server client mq_demo prefork_server pool_demo *.o

pool_demo: pool_demo.c
	$(CC) $(CFLAGS) -o $@ $<
.PHONY: all clean
