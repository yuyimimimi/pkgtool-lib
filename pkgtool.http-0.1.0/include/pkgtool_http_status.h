/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file pkgtool_http_status.h
 * @brief Defines the framework-owned HTTP response status object.
 */
#ifndef PKGTOOL_HTTP_STATUS_H
#define PKGTOOL_HTTP_STATUS_H

#include <errno.h>
#include <string.h>

#include "http_request_control.h"

struct http_file;
struct http_file_pool;

/**
 * @brief Allocates one framework-pool file for the current handler.
 *
 * @param pool Borrowed request-scoped file pool.
 * @return Heap-owned file or NULL with errno set.
 */
typedef struct http_file *(*pkgtool_http_status_file_factory_callback)(
    struct http_file_pool *pool);

/**
 * @brief Stores one handler-selected HTTP response status.
 */
struct pkgtool_http_status {
    int code;
    int initialized;
    struct http_request_control *request_control;
    struct http_file_pool *file_pool;
    pkgtool_http_status_file_factory_callback file_factory;
};

/**
 * @brief Initializes one response status with HTTP 200.
 *
 * @param this Status object; must not be NULL.
 *
 * @return 0 success; -1 for invalid input.
 */
static inline int pkgtool_http_status_init(struct pkgtool_http_status *this) {
    if (this == NULL)
        return -1;
    memset(this, 0, sizeof(*this));
    this->code = 200;
    this->initialized = 1;
    return 0;
}

/**
 * @brief Releases one response status object.
 *
 * @param this Status object; NULL is accepted.
 *
 * @return 0 success; -1 for invalid input.
 */
static inline int pkgtool_http_status_release(struct pkgtool_http_status *this) {
    if (this == NULL)
        return -1;
    memset(this, 0, sizeof(*this));
    return 0;
}

/**
 * @brief Reads the selected HTTP status.
 *
 * @param this Status object.
 *
 * @return Status code or 0 for invalid input.
 */
static inline int pkgtool_http_status_get_code(
    const struct pkgtool_http_status *this) {
    return this == NULL ? 0 : this->code;
}

/**
 * @brief Sets one semantic HTTP response status.
 *
 * @param this Status object.
 * @param code HTTP status in 100..599.
 *
 * @return 0 success; -1 for invalid input or code.
 */
static inline int pkgtool_http_status_set_code(
    struct pkgtool_http_status *this, int code) {
    if (this == NULL || code < 100 || code > 599)
        return -1;
    this->code = code;
    return 0;
}

/**
 * @brief Reads the initialized lifecycle flag.
 *
 * @param this Status object.
 *
 * @return Non-zero when initialized.
 */
static inline int pkgtool_http_status_get_initialized(
    const struct pkgtool_http_status *this) {
    return this == NULL ? 0 : this->initialized;
}

/**
 * @brief Attaches the framework-owned request control.
 *
 * @param this Status object.
 * @param control Borrowed control; may be NULL.
 * @return 0 on success; -1 for NULL status.
 */
static inline int pkgtool_http_status_set_request_control(
    struct pkgtool_http_status *this,
    struct http_request_control *control) {
    if (this == NULL)
        return -1;
    this->request_control = control;
    return 0;
}

/**
 * @brief Reads the borrowed request control.
 *
 * @param this Status object.
 * @return Request control or NULL.
 */
static inline struct http_request_control *
pkgtool_http_status_get_request_control(
    struct pkgtool_http_status *this) {
    return this == NULL ? NULL : this->request_control;
}

/**
 * @brief Attaches the framework-owned response file factory.
 *
 * @param this Status object.
 * @param pool Borrowed request-scoped file pool; may be NULL.
 * @param factory File allocation callback; may be NULL.
 * @return 0 success; -1 for a NULL status.
 */
static inline int pkgtool_http_status_set_file_factory(
    struct pkgtool_http_status *this, struct http_file_pool *pool,
    pkgtool_http_status_file_factory_callback factory) {
    if (this == NULL)
        return -1;
    this->file_pool = pool;
    this->file_factory = factory;
    return 0;
}

/**
 * @brief Reports whether the current handler may allocate a temporary file.
 *
 * @param this Status object.
 * @return Non-zero when both pool and factory are attached.
 */
static inline int pkgtool_http_status_can_request_file(
    const struct pkgtool_http_status *this) {
    return this != NULL && this->file_pool != NULL &&
           this->file_factory != NULL;
}

/**
 * @brief Requests one temporary file owned by the framework server pool.
 *
 * The file must be returned to `http_file_get_owner(file)` after response
 * transfer through the registered end_handler.
 *
 * @param this Status object.
 * @return Heap-owned file or NULL with errno=ENOTSUP when unavailable.
 */
static inline struct http_file *pkgtool_http_status_request_file(
    struct pkgtool_http_status *this) {
    if (!pkgtool_http_status_can_request_file(this)) {
        errno = ENOTSUP;
        return NULL;
    }
    return this->file_factory(this->file_pool);
}

/**
 * @brief Reports cooperative cancellation for the current request.
 *
 * @param this Status object.
 * @return Non-zero when the request should stop doing further work.
 */
static inline int pkgtool_http_status_is_cancelled(
    struct pkgtool_http_status *this) {
    return http_request_control_is_cancelled(
        pkgtool_http_status_get_request_control(this));
}

/**
 * @brief Reads the first cancellation reason.
 *
 * @param this Status object.
 * @return Cancellation reason or HTTP_REQUEST_CANCEL_NONE.
 */
static inline enum http_request_cancel_reason
pkgtool_http_status_get_cancel_reason(
    struct pkgtool_http_status *this) {
    return http_request_control_get_reason(
        pkgtool_http_status_get_request_control(this));
}

#endif
