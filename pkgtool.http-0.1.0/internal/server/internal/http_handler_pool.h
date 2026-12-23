/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http_handler_pool.h
 * @brief Defines one bounded asynchronous business-handler worker pool.
 * @note Queue jobs own retained exchanges and sessions until callback completion.
 */
#ifndef HTTP_HANDLER_POOL_H
#define HTTP_HANDLER_POOL_H

#include <pthread.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include <time.h>

#include "../config/pkgtool_http_server_config.h"
#include "http_handler_job.h"

struct http_server;

/**
 * @brief Reports that one queued job may execute.
 *
 * @param context Injected server context.
 * @param job Owned job; valid only for this callback.
 */
typedef void (*http_handler_pool_callback)(
    void *context, struct http_handler_job *job);

/**
 * @brief Reports one queued or active job whose request deadline expired.
 *
 * @param context Injected server context.
 * @param exchange Retained exchange; valid for this callback.
 */
typedef void (*http_handler_pool_timeout_callback)(
    void *context, struct http_exchange *exchange);

/**
 * @brief One FIFO worker pool with a fixed bounded worker count.
 */
struct http_handler_pool {
    struct http_server *server;
    pthread_t workers[CONFIG_PKGTOOL_HTTP_SERVER_HANDLER_WORKERS];
    pthread_mutex_t mutex;
    pthread_cond_t changed;
    pthread_cond_t timeout_changed;
    struct http_handler_job *head;
    struct http_handler_job *tail;
    struct http_handler_job *active_head;
    struct http_handler_job *job_storage;
    struct http_handler_job *free_jobs;
    http_handler_pool_callback callback;
    http_handler_pool_timeout_callback timeout_callback;
    void *callback_context;
    pthread_t timeout_thread;
    size_t queued_count;
    size_t active_count;
    size_t free_job_count;
    size_t job_capacity;
    size_t worker_count;
    bool started;
    bool stopping;
    bool timeout_thread_started;
    bool initialized;
};

/**
 * @brief Worker entry point.
 *
 * @param argument Handler pool.
 * @return NULL.
 */
static inline void *http_handler_pool_worker_callback(void *argument) {
    struct http_handler_pool *this = argument;
    for (;;) {
        struct http_handler_job *job;
        pthread_mutex_lock(&this->mutex);
        while (this->head == NULL && !this->stopping)
            pthread_cond_wait(&this->changed, &this->mutex);
        if (this->head == NULL && this->stopping) {
            pthread_mutex_unlock(&this->mutex);
            break;
        }
        job = this->head;
        this->head = job->next;
        if (this->head == NULL)
            this->tail = NULL;
        job->next = NULL;
        job->active_next = this->active_head;
        this->active_head = job;
        this->queued_count -= 1U;
        this->active_count += 1U;
        pthread_mutex_unlock(&this->mutex);
        this->callback(this->callback_context, job);
        pthread_mutex_lock(&this->mutex);
        {
            struct http_handler_job *cursor = this->active_head;
            struct http_handler_job *previous = NULL;
            while (cursor != NULL && cursor != job) {
                previous = cursor;
                cursor = cursor->active_next;
            }
            if (cursor != NULL) {
                if (previous == NULL)
                    this->active_head = cursor->active_next;
                else
                    previous->active_next = cursor->active_next;
                cursor->active_next = NULL;
            }
        }
        pthread_mutex_unlock(&this->mutex);
        (void)http_handler_job_release(job);
        pthread_mutex_lock(&this->mutex);
        job->next = this->free_jobs;
        this->free_jobs = job;
        this->free_job_count += 1U;
        this->active_count -= 1U;
        pthread_mutex_unlock(&this->mutex);
    }
    return NULL;
}

/**
 * @brief Monitors queued and active jobs for expired request deadlines.
 *
 * @param argument Handler pool.
 * @return NULL on normal stop.
 */
static inline void *http_handler_pool_timeout_worker_callback(
    void *argument) {
    struct http_handler_pool *this = argument;
    struct http_exchange *due[
        CONFIG_PKGTOOL_HTTP_SERVER_HANDLER_WORKERS +
        CONFIG_PKGTOOL_HTTP_SERVER_HANDLER_QUEUE_CAPACITY];
    for (;;) {
        struct timespec limit;
        size_t due_count = 0U;
        struct http_handler_job *job;
        uint64_t now;
        struct http_request_control *control;
        pthread_mutex_lock(&this->mutex);
        if (this->stopping) {
            pthread_mutex_unlock(&this->mutex);
            break;
        }
        if (clock_gettime(CLOCK_REALTIME, &limit) == 0) {
            limit.tv_nsec +=
                (long)CONFIG_PKGTOOL_HTTP_SERVER_REQUEST_TIMEOUT_POLL_MS *
                1000000L;
            while (limit.tv_nsec >= 1000000000L) {
                ++limit.tv_sec;
                limit.tv_nsec -= 1000000000L;
            }
            (void)pthread_cond_timedwait(
                &this->timeout_changed, &this->mutex, &limit);
        }
        for (job = this->head; job != NULL; job = job->next) {
            control = http_exchange_get_request_control(job->exchange);
            if (http_exchange_get_completion_claimed(job->exchange) ||
                control == NULL ||
                http_request_control_is_cancelled(control))
                continue;
            now = http_request_control_now_ns(control);
            if (now != 0U &&
                http_request_control_get_deadline_ns(control) != 0U &&
                now >= http_request_control_get_deadline_ns(control) &&
                due_count < sizeof(due) / sizeof(due[0]))
                due[due_count++] = http_exchange_retain(job->exchange);
        }
        for (job = this->active_head; job != NULL;
             job = job->active_next) {
            control = http_exchange_get_request_control(job->exchange);
            if (http_exchange_get_completion_claimed(job->exchange) ||
                control == NULL ||
                http_request_control_is_cancelled(control))
                continue;
            now = http_request_control_now_ns(control);
            if (now != 0U &&
                http_request_control_get_deadline_ns(control) != 0U &&
                now >= http_request_control_get_deadline_ns(control) &&
                due_count < sizeof(due) / sizeof(due[0]))
                due[due_count++] = http_exchange_retain(job->exchange);
        }
        pthread_mutex_unlock(&this->mutex);
        {
            size_t index;
            for (index = 0U; index < due_count; ++index) {
                if (due[index] != NULL) {
                    this->timeout_callback(
                        this->callback_context, due[index]);
                    (void)http_exchange_unretain(due[index]);
                }
            }
        }
    }
    return NULL;
}

/**
 * @brief Initializes one caller-owned handler pool.
 *
 * @param this Pool.
 * @param server Owning server.
 * @return 0 on success; -1 on invalid input or sync failure.
 */
static inline int http_handler_pool_init(
    struct http_handler_pool *this, struct http_server *server) {
    if (this == NULL || server == NULL)
        return -1;
    memset(this, 0, sizeof(*this));
    if (pthread_mutex_init(&this->mutex, NULL) != 0)
        return -1;
    if (pthread_cond_init(&this->changed, NULL) != 0) {
        (void)pthread_mutex_destroy(&this->mutex);
        return -1;
    }
    if (pthread_cond_init(&this->timeout_changed, NULL) != 0) {
        (void)pthread_cond_destroy(&this->changed);
        (void)pthread_mutex_destroy(&this->mutex);
        return -1;
    }
    this->job_capacity =
        CONFIG_PKGTOOL_HTTP_SERVER_HANDLER_WORKERS +
        CONFIG_PKGTOOL_HTTP_SERVER_HANDLER_QUEUE_CAPACITY;
    this->job_storage = calloc(
        this->job_capacity, sizeof(*this->job_storage));
    if (this->job_storage == NULL) {
        (void)pthread_cond_destroy(&this->timeout_changed);
        (void)pthread_cond_destroy(&this->changed);
        (void)pthread_mutex_destroy(&this->mutex);
        return -1;
    }
    {
        size_t index = this->job_capacity;
        while (index != 0U) {
            --index;
            this->job_storage[index].next = this->free_jobs;
            this->free_jobs = &this->job_storage[index];
            this->free_job_count += 1U;
        }
    }
    this->server = server;
    this->initialized = true;
    return 0;
}

/**
 * @brief Starts all configured worker threads.
 *
 * @param this Pool.
 * @param callback Required execution callback.
 * @param callback_context Callback context.
 * @return 0 on success; -1 if already started or thread creation fails.
 */
static inline int http_handler_pool_start(
    struct http_handler_pool *this, http_handler_pool_callback callback,
    void *callback_context,
    http_handler_pool_timeout_callback timeout_callback) {
    size_t index;
    if (this == NULL || !this->initialized || this->started ||
        callback == NULL)
        return -1;
    this->callback = callback;
    this->timeout_callback = timeout_callback;
    this->callback_context = callback_context;
    this->stopping = false;
    this->worker_count = CONFIG_PKGTOOL_HTTP_SERVER_HANDLER_WORKERS;
    this->started = true;
    for (index = 0U; index < this->worker_count; ++index) {
        if (pthread_create(
                &this->workers[index], NULL,
                http_handler_pool_worker_callback, this) != 0) {
            pthread_mutex_lock(&this->mutex);
            this->stopping = true;
            pthread_cond_broadcast(&this->changed);
            pthread_cond_broadcast(&this->timeout_changed);
            pthread_mutex_unlock(&this->mutex);
            while (index != 0U) {
                --index;
                (void)pthread_join(this->workers[index], NULL);
            }
            this->started = false;
            return -1;
        }
    }
    if (this->timeout_callback != NULL) {
        if (pthread_create(
                &this->timeout_thread, NULL,
                http_handler_pool_timeout_worker_callback, this) != 0) {
            pthread_mutex_lock(&this->mutex);
            this->stopping = true;
            pthread_cond_broadcast(&this->changed);
            pthread_cond_broadcast(&this->timeout_changed);
            pthread_mutex_unlock(&this->mutex);
            while (index != 0U) {
                --index;
                (void)pthread_join(this->workers[index], NULL);
            }
            this->started = false;
            return -1;
        }
        this->timeout_thread_started = true;
    }
    return 0;
}

/**
 * @brief Enqueues one heap-owned job.
 *
 * @param this Pool.
 * @param exchange Complete request exchange.
 * @return 0 on success; -1 when stopped, full, or invalid.
 *
 * @note On failure ownership remains with the caller.
 */
static inline int http_handler_pool_enqueue(
    struct http_handler_pool *this, struct http_exchange *exchange) {
    struct http_handler_job *job;
    if (this == NULL || exchange == NULL || !this->initialized)
        return -1;
    pthread_mutex_lock(&this->mutex);
    if (!this->started || this->stopping ||
        this->queued_count >=
            CONFIG_PKGTOOL_HTTP_SERVER_HANDLER_QUEUE_CAPACITY ||
        this->free_jobs == NULL) {
        pthread_mutex_unlock(&this->mutex);
        return -1;
    }
    job = this->free_jobs;
    this->free_jobs = job->next;
    this->free_job_count -= 1U;
    if (http_handler_job_init(job, this->server, exchange) != 0) {
        job->next = this->free_jobs;
        this->free_jobs = job;
        this->free_job_count += 1U;
        pthread_mutex_unlock(&this->mutex);
        return -1;
    }
    job->next = NULL;
    if (this->tail == NULL)
        this->head = job;
    else
        this->tail->next = job;
    this->tail = job;
    this->queued_count += 1U;
    pthread_cond_signal(&this->changed);
    pthread_mutex_unlock(&this->mutex);
    return 0;
}

/**
 * @brief Drains queued work, joins workers and stops the pool.
 *
 * @param this Pool.
 * @return 0 on success; -1 for invalid input.
 */
static inline int http_handler_pool_stop(struct http_handler_pool *this) {
    size_t index;
    if (this == NULL || !this->initialized)
        return -1;
    if (!this->started)
        return 0;
    pthread_mutex_lock(&this->mutex);
    this->stopping = true;
    pthread_cond_broadcast(&this->changed);
    pthread_cond_broadcast(&this->timeout_changed);
    pthread_mutex_unlock(&this->mutex);
    for (index = 0U; index < this->worker_count; ++index)
        (void)pthread_join(this->workers[index], NULL);
    if (this->timeout_thread_started) {
        (void)pthread_join(this->timeout_thread, NULL);
        this->timeout_thread_started = false;
    }
    pthread_mutex_lock(&this->mutex);
    this->started = false;
    this->stopping = false;
    this->worker_count = 0U;
    pthread_mutex_unlock(&this->mutex);
    return 0;
}

/**
 * @brief Releases one stopped caller-owned pool.
 *
 * @param this Pool.
 * @return 0 on success; -1 if invalid or still running.
 */
static inline int http_handler_pool_release(
    struct http_handler_pool *this) {
    if (this == NULL || !this->initialized || this->started)
        return -1;
    (void)pthread_cond_destroy(&this->timeout_changed);
    (void)pthread_cond_destroy(&this->changed);
    (void)pthread_mutex_destroy(&this->mutex);
    free(this->job_storage);
    memset(this, 0, sizeof(*this));
    return 0;
}

/**
 * @brief Reads queued job count.
 *
 * @param this Pool.
 * @return Queued count.
 */
static inline size_t http_handler_pool_get_queued_count(
    struct http_handler_pool *this) {
    size_t count;
    if (this == NULL || !this->initialized)
        return 0U;
    pthread_mutex_lock(&this->mutex);
    count = this->queued_count;
    pthread_mutex_unlock(&this->mutex);
    return count;
}

/**
 * @brief Reads active job count.
 *
 * @param this Pool.
 * @return Active count.
 */
static inline size_t http_handler_pool_get_active_count(
    struct http_handler_pool *this) {
    size_t count;
    if (this == NULL || !this->initialized)
        return 0U;
    pthread_mutex_lock(&this->mutex);
    count = this->active_count;
    pthread_mutex_unlock(&this->mutex);
    return count;
}

/**
 * @brief Reads the number of reusable unleased job slots.
 *
 * @param this Pool.
 * @return Free job count, or zero for an invalid pool.
 */
static inline size_t http_handler_pool_get_free_job_count(
    struct http_handler_pool *this) {
    size_t count;
    if (this == NULL || !this->initialized)
        return 0U;
    pthread_mutex_lock(&this->mutex);
    count = this->free_job_count;
    pthread_mutex_unlock(&this->mutex);
    return count;
}

#endif
