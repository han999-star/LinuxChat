/* 线程池接口 —— 姓名：罗锦旺  学号：924117720113  账号：c60 */
#ifndef THREAD_POOL_H
#define THREAD_POOL_H
#include <pthread.h>
typedef void (*job_fn)(void *);
typedef struct job { job_fn fn; void *arg; struct job *next; } job_t;
typedef struct { pthread_t *threads; int n; job_t *head,*tail; pthread_mutex_t mutex; pthread_cond_t has_jobs; int stopping; } thread_pool_t;
int pool_init(thread_pool_t *p,int n); int pool_submit(thread_pool_t *p,job_fn fn,void *arg); void pool_destroy(thread_pool_t *p);
#endif
