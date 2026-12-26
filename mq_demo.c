#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ipc.h>
#include <sys/msg.h>
#include <unistd.h>
struct message { long type; char text[512]; };
int main(void){key_t key=ftok(".", 'C');if(key==-1){perror("ftok");return 1;}int q=msgget(key,IPC_CREAT|IPC_EXCL|0600);if(q==-1){perror("msgget");return 1;}struct message m;m.type=1;snprintf(m.text,sizeof m.text,"LinuxChat message queue ready, pid=%ld",(long)getpid());if(msgsnd(q,&m,strlen(m.text)+1,0)==-1){perror("msgsnd");return 1;}printf("sent: %s\n",m.text);if(msgrcv(q,&m,sizeof m.text,1,0)==-1){perror("msgrcv");return 1;}printf("received: %s\n",m.text);if(msgctl(q,IPC_RMID,0)==-1){perror("msgctl");return 1;}puts("queue removed");return 0;}
