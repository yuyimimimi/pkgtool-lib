/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http_request_context.h
 * @brief Defines reusable per-request HTTP state within one connection.
 */
#ifndef HTTP_REQUEST_CONTEXT_H
#define HTTP_REQUEST_CONTEXT_H

#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "http_request_control.h"
#include "pkgtool_http_registration.h"
#include "../config/pkgtool_http_server_config.h"

struct http_file;

#define HTTP_REQUEST_CHUNK_SIZE_LINE 0
#define HTTP_REQUEST_CHUNK_DATA 1
#define HTTP_REQUEST_CHUNK_DATA_CRLF 2
#define HTTP_REQUEST_CHUNK_TRAILERS 3
#define HTTP_REQUEST_CHUNK_COMPLETE 4

/**
 * @brief All mutable state for one HTTP transaction.
 */
struct http_request_context {
    struct http_request_control control;
    unsigned char *request_data;
    size_t request_capacity;
    size_t request_size;
    size_t body_offset;
    size_t body_size;
    size_t body_received;
    size_t body_limit;
    struct http_file *request_file;
    int file_upload_mode;
    int transfer_chunked;
    int chunk_state;
    uint64_t chunk_remaining;
    size_t chunk_line_length;
    char chunk_line[1024];
    char method[16];
    char path[CONFIG_PKGTOOL_HTTP_SERVER_PATH_CAPACITY];
    char query[CONFIG_PKGTOOL_HTTP_SERVER_QUERY_CAPACITY];
    char cors_origin[CONFIG_PKGTOOL_HTTP_SERVER_CORS_ORIGIN_CAPACITY];
    char cors_request_method[CONFIG_PKGTOOL_HTTP_SERVER_CORS_METHOD_CAPACITY];
    char request_id[CONFIG_PKGTOOL_HTTP_SERVER_REQUEST_ID_CAPACITY];
    char request_version[16];
    int response_status;
    char response_content_type[CONFIG_PKGTOOL_HTTP_SERVER_CONTENT_TYPE_CAPACITY];
    unsigned char *response_body;
    size_t response_body_size;
    struct http_file *response_file;
    uint64_t response_file_offset;
    uint64_t response_file_size;
    char *response_headers;
    size_t response_headers_size;
    char *response_trailers;
    size_t response_trailers_size;
    void *deferred_response;
    pkgtool_http_end_handler deferred_end_handler;
    bool headers_complete;
    bool request_complete;
    bool responded;
    bool keep_alive;
};

/**
 * @brief Initializes empty request state.
 *
 * @param this Request context.
 * @return 0 on success; -1 for NULL input.
 */
static inline int http_request_context_init(
    struct http_request_context *this) {
    if (this == NULL)
        return -1;
    memset(this, 0, sizeof(*this));
    return http_request_control_init(&this->control);
}

/**
 * @brief Reads the embedded request deadline/cancellation state.
 *
 * @param this Request context.
 * @return Borrowed request control or NULL.
 */
static inline struct http_request_control *http_request_context_get_control(
    struct http_request_context *this) {
    return this == NULL ? NULL : &this->control;
}

/**
 * @brief Reserves lazy request storage for a header plus optional body prefix.
 *
 * @param this Request context.
 * @param required Required bytes including the terminating NUL slot.
 * @return 0 on success; -1 for invalid/oversized input or allocation failure.
 *
 * @note Capacity grows geometrically from 16 KiB to the configured header/body
 *       maximum. GET/HEAD requests that never receive body bytes retain a small
 *       reusable allocation instead of committing the full 2 MiB ceiling.
 */
static inline int http_request_context_reserve(
    struct http_request_context *this, size_t required) {
    size_t maximum =
        CONFIG_PKGTOOL_HTTP_SERVER_HEADER_CAPACITY +
        CONFIG_PKGTOOL_HTTP_SERVER_BODY_CAPACITY;
    size_t capacity;
    unsigned char *resized;
    if (this == NULL || required > maximum)
        return -1;
    if (required <= this->request_capacity)
        return 0;
    capacity = this->request_capacity;
    if (capacity == 0U)
        capacity = maximum < 16384U ? maximum : 16384U;
    while (capacity < required) {
        if (capacity > maximum / 2U) {
            capacity = maximum;
            break;
        }
        capacity *= 2U;
    }
    if (capacity < required)
        return -1;
    resized = (unsigned char *)realloc(this->request_data, capacity);
    if (resized == NULL)
        return -1;
    this->request_data = resized;
    this->request_capacity = capacity;
    return 0;
}

/**
 * @brief Clears owned request/response storage for another request.
 *
 * Pending framework files and deferred cleanup must be resolved by the owner
 * before reset.
 *
 * @param this Request context.
 * @return 0 on success; -1 when borrowed resources are still pending.
 */
static inline int http_request_context_reset(
    struct http_request_context *this) {
    unsigned char *request_data;
    size_t request_capacity;
    if (this == NULL)
        return -1;
    if (this->request_file != NULL || this->deferred_response != NULL) {
        errno = EBUSY;
        return -1;
    }
    if (http_request_control_reset(&this->control) != 0)
        return -1;
    free(this->response_body);
    free(this->response_headers);
    free(this->response_trailers);
    request_data = this->request_data;
    request_capacity = this->request_capacity;
    memset(
        (unsigned char *)this + sizeof(this->control), 0,
        sizeof(*this) - sizeof(this->control));
    this->request_data = request_data;
    this->request_capacity = request_capacity;
    return 0;
}

/**
 * @brief Releases request state after pending resources are resolved.
 *
 * @param this Request context.
 * @return 0 on success; -1 when resources are still pending.
 */
static inline int http_request_context_release(
    struct http_request_context *this) {
    int result;
    if (this == NULL)
        return -1;
    result = http_request_context_reset(this);
    {
        int control_result = http_request_control_release(&this->control);
        if (result == 0 && control_result != 0)
            result = control_result;
    }
    free(this->request_data);
    this->request_data = NULL;
    this->request_capacity = 0U;
    return result;
}

#endif
