/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http_request_control.h
 * @brief Defines one framework-owned request deadline and cancellation handle.
 * @note Handlers may observe this object through pkgtool_http_status; its
 *       lifetime is always owned by the active HTTP request.
 */
#ifndef HTTP_REQUEST_CONTROL_H
#define HTTP_REQUEST_CONTROL_H

#include <errno.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <time.h>

/**
 * @brief Describes why one request stopped accepting normal work.
 */
enum http_request_cancel_reason {
    HTTP_REQUEST_CANCEL_NONE = 0,
    HTTP_REQUEST_CANCEL_TIMEOUT,
    HTTP_REQUEST_CANCEL_CLIENT_DISCONNECTED,
    HTTP_REQUEST_CANCEL_SERVER_STOPPING,
    HTTP_REQUEST_CANCEL_APPLICATION
};

/**
 * @brief One reusable request-scoped deadline and cancellation signal.
 *
 * @note Direct field access is intentionally not part of the user contract.
 *       All reads and writes go through the object operations below.
 */
struct http_request_control {
    pthread_mutex_t mutex;
    pthread_cond_t changed;
    _Atomic int reason;
    _Atomic uint64_t started_ns;
    _Atomic uint64_t deadline_ns;
    _Atomic uint32_t timeout_ms;
    int initialized;
};

/**
 * @brief Returns one monotonic timestamp in nanoseconds.
 *
 * @param this Request control providing the object receiver.
 * @return Timestamp, or 0 when the clock is unavailable.
 */
static inline uint64_t http_request_control_now_ns(
    struct http_request_control *this) {
    struct timespec value;
    (void)this;
    if (clock_gettime(CLOCK_MONOTONIC, &value) != 0)
        return 0U;
    return (uint64_t)value.tv_sec * UINT64_C(1000000000) +
        (uint64_t)value.tv_nsec;
}

/**
 * @brief Initializes one request control with no deadline or cancellation.
 *
 * @param this Caller-owned control storage.
 * @return 0 on success; -1 for invalid input or synchronization failure.
 */
static inline int http_request_control_init(
    struct http_request_control *this) {
    if (this == NULL)
        return -1;
    memset(this, 0, sizeof(*this));
    if (pthread_mutex_init(&this->mutex, NULL) != 0)
        return -1;
    if (pthread_cond_init(&this->changed, NULL) != 0) {
        (void)pthread_mutex_destroy(&this->mutex);
        return -1;
    }
    atomic_init(&this->reason, HTTP_REQUEST_CANCEL_NONE);
    this->initialized = 1;
    return 0;
}

/**
 * @brief Clears one request cycle while retaining synchronization objects.
 *
 * @param this Initialized request control.
 * @return 0 on success; -1 for invalid input.
 */
static inline int http_request_control_reset(
    struct http_request_control *this) {
    if (this == NULL || !this->initialized)
        return -1;
    pthread_mutex_lock(&this->mutex);
    atomic_store(&this->reason, HTTP_REQUEST_CANCEL_NONE);
    atomic_store(&this->started_ns, 0U);
    atomic_store(&this->deadline_ns, 0U);
    atomic_store(&this->timeout_ms, 0U);
    pthread_cond_broadcast(&this->changed);
    pthread_mutex_unlock(&this->mutex);
    return 0;
}

/**
 * @brief Starts one request deadline measured from the current monotonic time.
 *
 * @param this Initialized request control.
 * @param timeout_ms Positive timeout; zero disables the deadline.
 * @return 0 on success; -1 for invalid input.
 */
static inline int http_request_control_start(
    struct http_request_control *this, uint32_t timeout_ms) {
    uint64_t now;
    if (this == NULL || !this->initialized)
        return -1;
    now = http_request_control_now_ns(this);
    pthread_mutex_lock(&this->mutex);
    atomic_store(&this->reason, HTTP_REQUEST_CANCEL_NONE);
    atomic_store(&this->started_ns, now);
    atomic_store(&this->timeout_ms, timeout_ms);
    atomic_store(&this->deadline_ns, timeout_ms == 0U || now == 0U
        ? 0U : now + (uint64_t)timeout_ms * UINT64_C(1000000));
    if (atomic_load(&this->deadline_ns) < now)
        atomic_store(&this->deadline_ns, UINT64_MAX);
    pthread_cond_broadcast(&this->changed);
    pthread_mutex_unlock(&this->mutex);
    return 0;
}

/**
 * @brief Releases one initialized request control.
 *
 * @param this Request control; NULL is accepted.
 * @return 0 on success; -1 for invalid input.
 */
static inline int http_request_control_release(
    struct http_request_control *this) {
    if (this == NULL)
        return -1;
    if (!this->initialized)
        return 0;
    pthread_cond_destroy(&this->changed);
    pthread_mutex_destroy(&this->mutex);
    memset(this, 0, sizeof(*this));
    return 0;
}

/**
 * @brief Cancels one request with the first observed nonzero reason.
 *
 * @param this Initialized request control.
 * @param reason Nonzero cancellation reason.
 * @return 1 when this call published the reason; 0 when already cancelled;
 *         -1 for invalid input.
 */
static inline int http_request_control_cancel(
    struct http_request_control *this,
    enum http_request_cancel_reason reason) {
    int result;
    if (this == NULL || !this->initialized ||
        reason == HTTP_REQUEST_CANCEL_NONE ||
        reason > HTTP_REQUEST_CANCEL_APPLICATION)
        return -1;
    pthread_mutex_lock(&this->mutex);
    if (!atomic_load(&this->reason)) {
        atomic_store(&this->reason, (int)reason);
        result = 1;
    } else {
        result = 0;
    }
    pthread_cond_broadcast(&this->changed);
    pthread_mutex_unlock(&this->mutex);
    return result;
}

/**
 * @brief Reports whether the request has been cancelled.
 *
 * @param this Request control.
 * @return Non-zero after cancellation.
 */
static inline int http_request_control_is_cancelled(
    const struct http_request_control *this) {
    return this != NULL &&
        atomic_load(&((struct http_request_control *)this)->reason) !=
            HTTP_REQUEST_CANCEL_NONE;
}

/**
 * @brief Returns the first cancellation reason.
 *
 * @param this Request control.
 * @return Cancellation reason or HTTP_REQUEST_CANCEL_NONE.
 */
static inline enum http_request_cancel_reason
http_request_control_get_reason(
    const struct http_request_control *this) {
    return this == NULL ? HTTP_REQUEST_CANCEL_NONE :
        (enum http_request_cancel_reason)atomic_load(
            &((struct http_request_control *)this)->reason);
}

/**
 * @brief Reads the configured request timeout.
 *
 * @param this Request control.
 * @return Timeout milliseconds; zero means disabled.
 */
static inline uint32_t http_request_control_get_timeout_ms(
    const struct http_request_control *this) {
    return this == NULL ? 0U : atomic_load(
        &((struct http_request_control *)this)->timeout_ms);
}

/**
 * @brief Reads the absolute monotonic deadline.
 *
 * @param this Request control.
 * @return Deadline nanoseconds; zero means disabled.
 */
static inline uint64_t http_request_control_get_deadline_ns(
    const struct http_request_control *this) {
    return this == NULL ? 0U : atomic_load(
        &((struct http_request_control *)this)->deadline_ns);
}

/**
 * @brief Returns the remaining deadline rounded up to milliseconds.
 *
 * @param this Request control.
 * @return Remaining milliseconds; UINT32_MAX when no deadline; zero when due.
 */
static inline uint32_t http_request_control_get_remaining_ms(
    struct http_request_control *this) {
    uint64_t now;
    uint64_t remaining;
    if (this == NULL || atomic_load(&this->deadline_ns) == 0U)
        return UINT32_MAX;
    now = http_request_control_now_ns(this);
    if (now == 0U || now >= atomic_load(&this->deadline_ns))
        return 0U;
    remaining = (atomic_load(&this->deadline_ns) - now + UINT64_C(999999)) /
        UINT64_C(1000000);
    return remaining > UINT32_MAX ? UINT32_MAX : (uint32_t)remaining;
}

/**
 * @brief Waits for cancellation or a caller-selected observation interval.
 *
 * @param this Initialized request control.
 * @param wait_ms Maximum observation interval; zero checks immediately.
 * @return 1 when cancelled, 0 on observation timeout, -1 on failure.
 */
static inline int http_request_control_wait(
    struct http_request_control *this, uint32_t wait_ms) {
    struct timespec limit;
    uint64_t limit_ns;
    int result = 0;
    if (this == NULL || !this->initialized)
        return -1;
    if (http_request_control_is_cancelled(this))
        return 1;
    if (wait_ms == 0U)
        return 0;
    if (clock_gettime(CLOCK_REALTIME, &limit) != 0)
        return -1;
    limit_ns = (uint64_t)limit.tv_sec * UINT64_C(1000000000) +
        (uint64_t)limit.tv_nsec +
        (uint64_t)wait_ms * UINT64_C(1000000);
    limit.tv_sec = (time_t)(limit_ns / UINT64_C(1000000000));
    limit.tv_nsec = (long)(limit_ns % UINT64_C(1000000000));
    pthread_mutex_lock(&this->mutex);
    while (!atomic_load(&this->reason)) {
        int wait_result = pthread_cond_timedwait(
            &this->changed, &this->mutex, &limit);
        if (wait_result == ETIMEDOUT) {
            result = atomic_load(&this->reason) ? 1 : 0;
            break;
        }
        if (wait_result != 0) {
            result = -1;
            break;
        }
    }
    if (atomic_load(&this->reason))
        result = 1;
    pthread_mutex_unlock(&this->mutex);
    return result;
}

#endif
