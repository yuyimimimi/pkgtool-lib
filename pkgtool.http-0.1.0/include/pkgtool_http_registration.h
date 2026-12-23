/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file pkgtool_http_registration.h
 * @brief Defines one complete HTTP route registration and handler ABI.
 * @note This header is a public support contract included by pkgtool_http_port.
 *
 * @section registration_contract Handler contract
 *
 * - For one input record, argc equals the request-field count.
 * - A JSON top-level object array is flattened record-by-record, so
 *   argc = request-field count * record count.
 * - argv repeats the request_fields order for each flattened record.
 * - argv and every referenced value are owned by the HTTP framework.
 * - The handler must treat argv as read-only and must not free it.
 * - The handler returns a malloc-compatible structure or contiguous structure
 *   array.
 * - response_count tells whether the return is empty, singular or an array.
 * - The handler may select a semantic HTTP status through the framework-owned
 *   status object; the default is 200.
 * - end_handler receives the original returned pointer exactly once when it is
 *   non-NULL, after serialization/network transfer succeeds or fails.
 */
#ifndef PKGTOOL_HTTP_REGISTRATION_H
#define PKGTOOL_HTTP_REGISTRATION_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "pkgtool_http_argument.h"
#include "pkgtool_http_field_rule.h"
#include "pkgtool_http_status.h"

/**
 * @brief Registration ABI version accepted by the current runtime.
 */
#define PKGTOOL_HTTP_REGISTRATION_ABI_VERSION 3U

/**
 * @brief Route path interpretation selected at registration time.
 */
enum pkgtool_http_path_mode {
    PKGTOOL_HTTP_PATH_AUTO = 0,
    PKGTOOL_HTTP_PATH_EXACT,
    PKGTOOL_HTTP_PATH_TEMPLATE,
    PKGTOOL_HTTP_PATH_WILDCARD,
    PKGTOOL_HTTP_PATH_REGEX
};

/**
 * @brief User HTTP request handler.
 *
 * @param argc Number of flattened ordered request arguments.
 * @param argv Framework-owned read-only argument array.
 * @param response_count Output count:
 *        - negative: invalid response
 *        - 0: return NULL and serialize []
 *        - 1: one structure and serialize {}
 *        - greater than 1: contiguous structure array and serialize [{...}]
 * @param status Framework-owned status initialized to HTTP 200. The handler
 *        may call pkgtool_http_status_set_code before returning.
 *
 * @return malloc-compatible response pointer. The framework never calls free
 *         directly; it calls the registered end_handler instead.
 *
 * @note Scalar arguments store the value bits in data. Arrays, char[] and
 *       char* store a framework-owned pointer in data and a count/byte length
 *       in length. An http_file argument stores a framework-owned read-only
 *       file pointer and its logical size. A cookie argument stores a
 *       framework-owned key/value collection and its pair count.
 */
typedef void *(*pkgtool_http_handler)(
    int argc, struct pkgtool_http_argument argv[], int *response_count,
    struct pkgtool_http_status *status);

/**
 * @brief Releases the pointer returned by a route handler.
 *
 * @param response Original pointer returned by the handler. Never NULL when
 *        this callback is invoked.
 *
 * @return 0 on successful cleanup. A nonzero value is reported as a cleanup
 *         failure, but the callback is still considered to have run exactly once.
 *
 * @note Free nested allocations here when the response structure owns them.
 *       For http_file responses this callback runs after network transmission;
 *       user-requested files remain user-owned and may be released or retained.
 */
typedef int (*pkgtool_http_end_handler)(void *response);

/**
 * @brief Complete description copied by http_server_register.
 */
struct pkgtool_http_registration {
    /**
     * @brief Must equal PKGTOOL_HTTP_REGISTRATION_ABI_VERSION.
     */
    uint32_t abi_version;

    /**
     * @brief Reserved for future compatible flags. Must be 0.
     */
    uint32_t reserved;

    /**
     * @brief Exact HTTP method: GET, HEAD, POST, PUT, PATCH, DELETE or OPTIONS.
     *
     * Method matching is case-sensitive.
     */
    const char *method;

    /**
     * @brief Request path pattern.
     *
     * Query parameters must not be embedded here. They are selected by request
     * field rules. AUTO paths recognize exact, `{name}`, `*` and `**` forms.
     * REGEX paths are POSIX ERE text. The string and all rule strings are
     * copied during register.
     */
    const char *path;

    /**
     * @brief Request rules in handler-argument order.
     *
     * NULL means this route has no request fields. A non-NULL array must
     * terminate with one all-zero struct pkgtool_http_field_rule.
     */
    const struct pkgtool_http_field_rule *request_fields;

    /**
     * @brief Response memory-layout rules in serialization order.
     *
     * NULL means this route has no response fields. A non-NULL array must
     * terminate with one all-zero struct pkgtool_http_field_rule.
     */
    const struct pkgtool_http_field_rule *response_fields;

    /**
     * @brief Size in bytes of one handler-returned response structure.
     *
     * Top-level response arrays use this value as their element stride. It may
     * be 0 when response_fields is NULL or contains only its terminator; any
     * effective response rule must fit within this size. No alignment
     * restriction applies.
     */
    size_t response_struct_size;

    /**
     * @brief AUTO/EXACT/TEMPLATE/WILDCARD/REGEX path interpretation.
     *
     * AUTO recognizes `*`/`**` wildcard segments and `{name}` template
     * segments. REGEX is explicit and uses a POSIX extended expression matched
     * against the complete request path.
     */
    enum pkgtool_http_path_mode path_mode;

    /**
     * @brief Per-route request deadline in milliseconds.
     *
     * 0 inherits http_server_set_request_timeout_ms, which defaults to 0
     * (disabled). The deadline starts when request headers and the matching
     * route are known.
     */
    uint32_t request_timeout_ms;

    /**
     * @brief Per-route request-body byte limit.
     *
     * 0 inherits the global 2 MiB memory-body limit or the global file-upload
     * limit when the route consumes `http_file`/`http_part` bodies. A nonzero
     * route limit is intersected with the selected server ceiling.
     */
    size_t request_body_limit;

    /**
     * @brief Reserved route flags. Must be 0.
     */
    uint32_t flags;

    /**
     * @brief Second reserved value. Must be 0.
     */
    uint32_t reserved2;

    /**
     * @brief Required request handler.
     */
    pkgtool_http_handler handler;

    /**
     * @brief Required allocation cleanup callback.
     */
    pkgtool_http_end_handler end_handler;
};

/** @brief Reads ABI version. @param this Registration. @return ABI version. */
static inline uint32_t pkgtool_http_registration_get_abi_version(
    const struct pkgtool_http_registration *this) {
    return this->abi_version;
}
/** @brief Sets ABI version. @param this Registration. @param value Version. @return 0. */
static inline int pkgtool_http_registration_set_abi_version(
    struct pkgtool_http_registration *this, uint32_t value) {
    this->abi_version = value;
    return 0;
}
/** @brief Reads reserved bits. @param this Registration. @return Reserved bits. */
static inline uint32_t pkgtool_http_registration_get_reserved(
    const struct pkgtool_http_registration *this) {
    return this->reserved;
}
/** @brief Sets reserved bits. @param this Registration. @param value Reserved. @return 0. */
static inline int pkgtool_http_registration_set_reserved(
    struct pkgtool_http_registration *this, uint32_t value) {
    this->reserved = value;
    return 0;
}
/** @brief Reads method. @param this Registration. @return Borrowed method. */
static inline const char *pkgtool_http_registration_get_method(
    const struct pkgtool_http_registration *this) {
    return this->method;
}
/** @brief Sets method. @param this Registration. @param value Method. @return 0. */
static inline int pkgtool_http_registration_set_method(
    struct pkgtool_http_registration *this, const char *value) {
    this->method = value;
    return 0;
}
/** @brief Reads path. @param this Registration. @return Borrowed path. */
static inline const char *pkgtool_http_registration_get_path(
    const struct pkgtool_http_registration *this) {
    return this->path;
}
/** @brief Sets path. @param this Registration. @param value Path. @return 0. */
static inline int pkgtool_http_registration_set_path(
    struct pkgtool_http_registration *this, const char *value) {
    this->path = value;
    return 0;
}
/** @brief Reads request fields. @param this Registration. @return Borrowed rules. */
static inline const struct pkgtool_http_field_rule *
pkgtool_http_registration_get_request_fields(
    const struct pkgtool_http_registration *this) {
    return this->request_fields;
}
/** @brief Sets request fields. @param this Registration. @param value Rules. @return 0. */
static inline int pkgtool_http_registration_set_request_fields(
    struct pkgtool_http_registration *this,
    const struct pkgtool_http_field_rule *value) {
    this->request_fields = value;
    return 0;
}
/** @brief Reads response fields. @param this Registration. @return Borrowed rules. */
static inline const struct pkgtool_http_field_rule *
pkgtool_http_registration_get_response_fields(
    const struct pkgtool_http_registration *this) {
    return this->response_fields;
}
/** @brief Sets response fields. @param this Registration. @param value Rules. @return 0. */
static inline int pkgtool_http_registration_set_response_fields(
    struct pkgtool_http_registration *this,
    const struct pkgtool_http_field_rule *value) {
    this->response_fields = value;
    return 0;
}
/** @brief Reads response structure size. @param this Registration. @return Size. */
static inline size_t pkgtool_http_registration_get_response_struct_size(
    const struct pkgtool_http_registration *this) {
    return this->response_struct_size;
}
/** @brief Sets response structure size. @param this Registration. @param value Size. @return 0. */
static inline int pkgtool_http_registration_set_response_struct_size(
    struct pkgtool_http_registration *this, size_t value) {
    this->response_struct_size = value;
    return 0;
}
/** @brief Reads path mode. @param this Registration. @return Mode. */
static inline enum pkgtool_http_path_mode
pkgtool_http_registration_get_path_mode(
    const struct pkgtool_http_registration *this) {
    return this->path_mode;
}
/** @brief Sets path mode. @param this Registration. @param value Mode. @return 0/-1. */
static inline int pkgtool_http_registration_set_path_mode(
    struct pkgtool_http_registration *this,
    enum pkgtool_http_path_mode value) {
    if (this == NULL || value < PKGTOOL_HTTP_PATH_AUTO ||
        value > PKGTOOL_HTTP_PATH_REGEX)
        return -1;
    this->path_mode = value;
    return 0;
}
/** @brief Reads route timeout. @param this Registration. @return Milliseconds. */
static inline uint32_t pkgtool_http_registration_get_request_timeout_ms(
    const struct pkgtool_http_registration *this) {
    return this->request_timeout_ms;
}
/** @brief Sets route timeout. @param this Registration. @param value Milliseconds. @return 0/-1. */
static inline int pkgtool_http_registration_set_request_timeout_ms(
    struct pkgtool_http_registration *this, uint32_t value) {
    if (this == NULL)
        return -1;
    this->request_timeout_ms = value;
    return 0;
}
/** @brief Reads route body limit. @param this Registration. @return Bytes. */
static inline size_t pkgtool_http_registration_get_request_body_limit(
    const struct pkgtool_http_registration *this) {
    return this->request_body_limit;
}
/** @brief Sets route body limit. @param this Registration. @param value Bytes. @return 0/-1. */
static inline int pkgtool_http_registration_set_request_body_limit(
    struct pkgtool_http_registration *this, size_t value) {
    if (this == NULL)
        return -1;
    this->request_body_limit = value;
    return 0;
}
/** @brief Reads route flags. @param this Registration. @return Flags. */
static inline uint32_t pkgtool_http_registration_get_flags(
    const struct pkgtool_http_registration *this) {
    return this->flags;
}
/** @brief Sets route flags. @param this Registration. @param value Flags. @return 0/-1. */
static inline int pkgtool_http_registration_set_flags(
    struct pkgtool_http_registration *this, uint32_t value) {
    if (this == NULL)
        return -1;
    this->flags = value;
    return 0;
}
/** @brief Reads second reserved value. @param this Registration. @return Reserved. */
static inline uint32_t pkgtool_http_registration_get_reserved2(
    const struct pkgtool_http_registration *this) {
    return this->reserved2;
}
/** @brief Sets second reserved value. @param this Registration. @param value Reserved. @return 0/-1. */
static inline int pkgtool_http_registration_set_reserved2(
    struct pkgtool_http_registration *this, uint32_t value) {
    if (this == NULL)
        return -1;
    this->reserved2 = value;
    return 0;
}
/** @brief Reads handler. @param this Registration. @return Handler. */
static inline pkgtool_http_handler pkgtool_http_registration_get_handler(
    const struct pkgtool_http_registration *this) {
    return this->handler;
}
/** @brief Sets handler. @param this Registration. @param value Handler. @return 0. */
static inline int pkgtool_http_registration_set_handler(
    struct pkgtool_http_registration *this, pkgtool_http_handler value) {
    this->handler = value;
    return 0;
}
/** @brief Reads cleanup handler. @param this Registration. @return Cleanup handler. */
static inline pkgtool_http_end_handler
pkgtool_http_registration_get_end_handler(
    const struct pkgtool_http_registration *this) {
    return this->end_handler;
}
/** @brief Sets cleanup handler. @param this Registration. @param value Cleanup handler. @return 0. */
static inline int pkgtool_http_registration_set_end_handler(
    struct pkgtool_http_registration *this, pkgtool_http_end_handler value) {
    this->end_handler = value;
    return 0;
}
/** @brief Releases one borrowed registration description. @param this Registration. @return 0. */
static inline int pkgtool_http_registration_release(
    struct pkgtool_http_registration *this) {
    if (this == NULL)
        return -1;
    memset(this, 0, sizeof(*this));
    return 0;
}

/**
 * @brief Initializes one route registration with current ABI defaults.
 *
 * @param this Registration to initialize.
 * @param method Exact supported HTTP method.
 * @param path Request path pattern.
 * @param request_fields Request-rule array ending in {0}, or NULL for none.
 * @param response_fields Response-rule array ending in {0}, or NULL for none.
 * @param response_struct_size Size/stride of one returned structure.
 * @param handler Response handler.
 * @param end_handler Response cleanup callback.
 *
 * @return 0 success; -1 for NULL required pointer.
 *
 * @note This helper performs only syntactic initialization. Full schema,
 *       method, path, termination and offset validation occurs in
 *       http_server_register.
 */
static inline int pkgtool_http_registration_init(
    struct pkgtool_http_registration *this, const char *method,
    const char *path, const struct pkgtool_http_field_rule *request_fields,
    const struct pkgtool_http_field_rule *response_fields,
    size_t response_struct_size, pkgtool_http_handler handler,
    pkgtool_http_end_handler end_handler) {
    if (this == NULL || method == NULL || path == NULL ||
        handler == NULL || end_handler == NULL)
        return -1;
    memset(this, 0, sizeof(*this));
    this->abi_version = PKGTOOL_HTTP_REGISTRATION_ABI_VERSION;
    this->method = method;
    this->path = path;
    this->request_fields = request_fields;
    this->response_fields = response_fields;
    this->response_struct_size = response_struct_size;
    this->path_mode = PKGTOOL_HTTP_PATH_AUTO;
    this->handler = handler;
    this->end_handler = end_handler;
    return 0;
}

#endif
