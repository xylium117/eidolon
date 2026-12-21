#include "eidolon/core/thread_pool.h"

#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <pthread.h>
#include <unistd.h>
#endif

uint32_t eid_hardware_concurrency(void) {
    uint32_t n = 4U;
#if defined(_WIN32)
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    n = (uint32_t)si.dwNumberOfProcessors;
#else
    long res = sysconf(_SC_NPROCESSORS_ONLN);
    n = (res > 0) ? (uint32_t)res : 4U;
#endif
    if (n < 1U)
        n = 1U;
    if (n > 32U)
        n = 32U;
    return n;
}

struct eid_thread_pool {
    uint32_t num_threads;
    bool shutdown;

    /* Current parallel_for job */
    eid_range_fn job_fn;
    void* job_user;
    uint32_t job_count;
    uint32_t job_chunk;
    uint32_t job_next;
    uint32_t active_workers;
    uint64_t job_epoch;

#if defined(_WIN32)
    HANDLE* threads;
    CRITICAL_SECTION mutex;
    CONDITION_VARIABLE cv_work;
    CONDITION_VARIABLE cv_done;
#else
    pthread_t* threads;
    pthread_mutex_t mutex;
    pthread_cond_t cv_work;
    pthread_cond_t cv_done;
#endif
};

#if defined(_WIN32)
static DWORD WINAPI worker_main(LPVOID arg) {
#else
static void* worker_main(void* arg) {
#endif
    eid_thread_pool_t* p = (eid_thread_pool_t*)arg;
    uint64_t seen_epoch = 0;

    for (;;) {
#if defined(_WIN32)
        EnterCriticalSection(&p->mutex);
        while (!p->shutdown && p->job_epoch == seen_epoch) {
            SleepConditionVariableCS(&p->cv_work, &p->mutex, INFINITE);
        }
        if (p->shutdown) {
            LeaveCriticalSection(&p->mutex);
            break;
        }
        seen_epoch = p->job_epoch;
        p->active_workers += 1U;
        eid_range_fn fn = p->job_fn;
        void* user = p->job_user;
        uint32_t count = p->job_count;
        uint32_t chunk = p->job_chunk;
        LeaveCriticalSection(&p->mutex);
#else
        pthread_mutex_lock(&p->mutex);
        while (!p->shutdown && p->job_epoch == seen_epoch) {
            pthread_cond_wait(&p->cv_work, &p->mutex);
        }
        if (p->shutdown) {
            pthread_mutex_unlock(&p->mutex);
            break;
        }
        seen_epoch = p->job_epoch;
        p->active_workers += 1U;
        eid_range_fn fn = p->job_fn;
        void* user = p->job_user;
        uint32_t count = p->job_count;
        uint32_t chunk = p->job_chunk;
        pthread_mutex_unlock(&p->mutex);
#endif

        for (;;) {
            uint32_t start = 0;
            uint32_t end = 0;
#if defined(_WIN32)
            EnterCriticalSection(&p->mutex);
            if (p->job_next < count) {
                start = p->job_next;
                end = start + chunk;
                if (end > count)
                    end = count;
                p->job_next = end;
            }
            LeaveCriticalSection(&p->mutex);
#else
            pthread_mutex_lock(&p->mutex);
            if (p->job_next < count) {
                start = p->job_next;
                end = start + chunk;
                if (end > count)
                    end = count;
                p->job_next = end;
            }
            pthread_mutex_unlock(&p->mutex);
#endif
            if (start >= end) {
                break;
            }
            fn(start, end, user);
        }

#if defined(_WIN32)
        EnterCriticalSection(&p->mutex);
        p->active_workers -= 1U;
        if (p->active_workers == 0U) {
            WakeConditionVariable(&p->cv_done);
        }
        LeaveCriticalSection(&p->mutex);
#else
        pthread_mutex_lock(&p->mutex);
        p->active_workers -= 1U;
        if (p->active_workers == 0U) {
            pthread_cond_signal(&p->cv_done);
        }
        pthread_mutex_unlock(&p->mutex);
#endif
    }

#if defined(_WIN32)
    return 0;
#else
    return NULL;
#endif
}

eid_thread_pool_t* eid_thread_pool_create(uint32_t num_threads) {
    if (num_threads <= 1U) {
        return NULL;
    }
    if (num_threads > 32U) {
        num_threads = 32U;
    }

    eid_thread_pool_t* p = (eid_thread_pool_t*)calloc(1, sizeof(*p));
    if (!p) {
        return NULL;
    }
    p->num_threads = num_threads;

#if defined(_WIN32)
    InitializeCriticalSection(&p->mutex);
    InitializeConditionVariable(&p->cv_work);
    InitializeConditionVariable(&p->cv_done);
    p->threads = (HANDLE*)calloc(num_threads, sizeof(HANDLE));
    if (!p->threads) {
        DeleteCriticalSection(&p->mutex);
        free(p);
        return NULL;
    }
    for (uint32_t i = 0; i < num_threads; ++i) {
        p->threads[i] = CreateThread(NULL, 0, worker_main, p, 0, NULL);
    }
#else
    pthread_mutex_init(&p->mutex, NULL);
    pthread_cond_init(&p->cv_work, NULL);
    pthread_cond_init(&p->cv_done, NULL);
    p->threads = (pthread_t*)calloc(num_threads, sizeof(pthread_t));
    if (!p->threads) {
        pthread_mutex_destroy(&p->mutex);
        pthread_cond_destroy(&p->cv_work);
        pthread_cond_destroy(&p->cv_done);
        free(p);
        return NULL;
    }
    for (uint32_t i = 0; i < num_threads; ++i) {
        pthread_create(&p->threads[i], NULL, worker_main, p);
    }
#endif
    return p;
}

void eid_thread_pool_destroy(eid_thread_pool_t* pool) {
    if (!pool)
        return;

#if defined(_WIN32)
    EnterCriticalSection(&pool->mutex);
    pool->shutdown = true;
    WakeAllConditionVariable(&pool->cv_work);
    LeaveCriticalSection(&pool->mutex);
    for (uint32_t i = 0; i < pool->num_threads; ++i) {
        if (pool->threads[i]) {
            WaitForSingleObject(pool->threads[i], INFINITE);
            CloseHandle(pool->threads[i]);
        }
    }
    free(pool->threads);
    DeleteCriticalSection(&pool->mutex);
#else
    pthread_mutex_lock(&pool->mutex);
    pool->shutdown = true;
    pthread_cond_broadcast(&pool->cv_work);
    pthread_mutex_unlock(&pool->mutex);
    for (uint32_t i = 0; i < pool->num_threads; ++i) {
        pthread_join(pool->threads[i], NULL);
    }
    free(pool->threads);
    pthread_mutex_destroy(&pool->mutex);
    pthread_cond_destroy(&pool->cv_work);
    pthread_cond_destroy(&pool->cv_done);
#endif
    free(pool);
}

uint32_t eid_thread_pool_size(const eid_thread_pool_t* pool) {
    return pool ? pool->num_threads : 1U;
}

void eid_thread_pool_parallel_for(eid_thread_pool_t* pool, uint32_t count, uint32_t min_chunk,
                                  eid_range_fn fn, void* user_data) {
    if (!fn || count == 0U)
        return;
    if (min_chunk == 0U)
        min_chunk = 64U;
    if (!pool || count <= min_chunk) {
        fn(0U, count, user_data);
        return;
    }

    uint32_t chunk = count / (pool->num_threads * 2U);
    if (chunk < min_chunk)
        chunk = min_chunk;

#if defined(_WIN32)
    EnterCriticalSection(&pool->mutex);
    pool->job_fn = fn;
    pool->job_user = user_data;
    pool->job_count = count;
    pool->job_chunk = chunk;
    pool->job_next = 0U;
    pool->job_epoch += 1ULL;
    WakeAllConditionVariable(&pool->cv_work);
    LeaveCriticalSection(&pool->mutex);

    /* Calling thread also helps process chunks until empty. */
    for (;;) {
        uint32_t start = 0, end = 0;
        EnterCriticalSection(&pool->mutex);
        if (pool->job_next < count) {
            start = pool->job_next;
            end = start + chunk;
            if (end > count)
                end = count;
            pool->job_next = end;
        }
        LeaveCriticalSection(&pool->mutex);
        if (start >= end)
            break;
        fn(start, end, user_data);
    }

    EnterCriticalSection(&pool->mutex);
    while (pool->active_workers > 0U || pool->job_next < count) {
        SleepConditionVariableCS(&pool->cv_done, &pool->mutex, 1);
    }
    LeaveCriticalSection(&pool->mutex);
#else
    pthread_mutex_lock(&pool->mutex);
    pool->job_fn = fn;
    pool->job_user = user_data;
    pool->job_count = count;
    pool->job_chunk = chunk;
    pool->job_next = 0U;
    pool->job_epoch += 1ULL;
    pthread_cond_broadcast(&pool->cv_work);
    pthread_mutex_unlock(&pool->mutex);

    for (;;) {
        uint32_t start = 0, end = 0;
        pthread_mutex_lock(&pool->mutex);
        if (pool->job_next < count) {
            start = pool->job_next;
            end = start + chunk;
            if (end > count)
                end = count;
            pool->job_next = end;
        }
        pthread_mutex_unlock(&pool->mutex);
        if (start >= end)
            break;
        fn(start, end, user_data);
    }

    pthread_mutex_lock(&pool->mutex);
    while (pool->active_workers > 0U || pool->job_next < count) {
        pthread_cond_wait(&pool->cv_done, &pool->mutex);
    }
    pthread_mutex_unlock(&pool->mutex);
#endif
}
