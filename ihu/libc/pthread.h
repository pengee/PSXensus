#pragma once
/* lightning.h includes <pthread.h> unconditionally, and lightning's fallback-instruction pool
 * (jit_fallback.c) guards its emitter arena with one mutex - which emitted JIT code locks too
 * (fallback_calli takes the function address). The app is single-threaded, so libc.c answers the
 * lock with an uncontended InterlockedExchange spin: honest, and never held across anything. */
typedef int pthread_mutex_t;
#define PTHREAD_MUTEX_INITIALIZER 0
int pthread_mutex_lock(pthread_mutex_t *m);
int pthread_mutex_unlock(pthread_mutex_t *m);
