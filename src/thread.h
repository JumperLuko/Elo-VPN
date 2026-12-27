/* Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* thread.h: the little that tunnel.c needs of threads. */
#ifndef ELO_THREAD_H
#define ELO_THREAD_H
#ifdef _WIN32
typedef SRWLOCK mutex;
#define MUTEX SRWLOCK_INIT
#define mutex_lock(m) AcquireSRWLockExclusive(m)
#define mutex_unlock(m) ReleaseSRWLockExclusive(m)
typedef HANDLE thread;
#define THREAD(name) static DWORD WINAPI name(void *arg)
#define thread_start(t, f) ((*(t) = CreateThread(0, 262144, f, 0, STACK_SIZE_PARAM_IS_A_RESERVATION, 0)) ? SetThreadPriority(*(t), THREAD_PRIORITY_HIGHEST), 0 : -1)
#define thread_join(t) (WaitForSingleObject(t, INFINITE), CloseHandle(t))
#else
#include <pthread.h>
typedef pthread_mutex_t mutex;
#define MUTEX PTHREAD_MUTEX_INITIALIZER
#define mutex_lock(m) pthread_mutex_lock(m)
#define mutex_unlock(m) pthread_mutex_unlock(m)
typedef pthread_t thread;
#define THREAD(name) static void *name(void *arg)
#define thread_start(t, f) pthread_create(t, 0, f, 0)
#define thread_join(t) pthread_join(t, 0)
#endif
#endif
