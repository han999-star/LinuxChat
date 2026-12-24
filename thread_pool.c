/* 线程池实现：互斥锁 + 条件变量 —— 姓名：罗锦旺  学号：924117720113  账号：c60 */
#include "thread_pool.h"
#include <stdlib.h>
static void *worker(void *v){thread_pool_t *p=v;for(;;){pthread_mutex_lock(&p->mutex);while(!p->head&&!p->stopping)pthread_cond_wait(&p->has_jobs,&p->mutex);if(p->stopping&&!p->head){pthread_mutex_unlock(&p->mutex);return 0;}job_t *j=p->head;p->head=j->next;if(!p->head)p->tail=0;pthread_mutex_unlock(&p->mutex);j->fn(j->arg);free(j);}}
int pool_init(thread_pool_t *p,int n){p->n=n;p->head=p->tail=0;p->stopping=0;p->threads=calloc(n,sizeof(pthread_t));if(!p->threads)return -1;pthread_mutex_init(&p->mutex,0);pthread_cond_init(&p->has_jobs,0);for(int i=0;i<n;i++)pthread_create(&p->threads[i],0,worker,p);return 0;}
int pool_submit(thread_pool_t *p,job_fn fn,void *arg){job_t *j=malloc(sizeof *j);if(!j)return -1;j->fn=fn;j->arg=arg;j->next=0;pthread_mutex_lock(&p->mutex);if(p->stopping){pthread_mutex_unlock(&p->mutex);free(j);return -1;}if(p->tail)p->tail->next=j;else p->head=j;p->tail=j;pthread_cond_signal(&p->has_jobs);pthread_mutex_unlock(&p->mutex);return 0;}
void pool_destroy(thread_pool_t *p){pthread_mutex_lock(&p->mutex);p->stopping=1;pthread_cond_broadcast(&p->has_jobs);pthread_mutex_unlock(&p->mutex);for(int i=0;i<p->n;i++)pthread_join(p->threads[i],0);free(p->threads);pthread_mutex_destroy(&p->mutex);pthread_cond_destroy(&p->has_jobs);}
