/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http_exchange.h
 * @brief Defines one accepted HTTP connection, its parser and response state.
 * @note Each connection is driven by its owning network receive worker.
 */
#ifndef _HTTP_EXCHANGE_H_
#define _HTTP_EXCHANGE_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>

#include "http_file.h"
#include "http_header.h"
#include "pkgtool_http_message_request.h"
#include "pkgtool_network_port_0.1.0.h"

#include "../config/pkgtool_http_server_config.h"
#include "http_request_context.h"
#include "http_session.h"
#include "http_tls_session.h"

struct http_server;

enum http_exchange_state {
    HTTP_EXCHANGE_READING = 0,
    HTTP_EXCHANGE_DISPATCHED,
    HTTP_EXCHANGE_RESPONDED,
    HTTP_EXCHANGE_CLOSED
};

struct http_exchange {
    struct http_server *server;
    struct http_exchange *next;
    struct http_exchange *previous;
    struct http_session *session;
    struct connection_record *network_connection;
    uint32_t stream_id;
    enum http_exchange_state state;
    struct http_request_context request;
    struct pkgtool_http_message_request structured_request;
    size_t h2_body_limit;
    char connect_protocol[CONFIG_PKGTOOL_HTTP_SERVER_EXTENDED_PROTOCOL_CAPACITY];
    char push_path[CONFIG_PKGTOOL_HTTP_SERVER_PATH_CAPACITY];
    _Atomic size_t reference_count;
    _Atomic bool handler_active;
    _Atomic bool completion_claimed;
    _Atomic bool handler_cleanup_complete;
    _Atomic bool response_frozen;
    _Atomic bool detached;
    bool extended_connect;
    bool extended_connect_accepted;
    bool extended_connect_send_closed;
    bool push_requested;
    bool structured_request_initialized;
    bool server_listed;
};

_Static_assert(
    sizeof(struct http_request_context) <= 16384U,
    "request context must keep body storage lazy");
_Static_assert(
    sizeof(struct http_exchange) <= 262144U,
    "exchange must remain small enough for bounded stream concurrency");

static inline int http_exchange_copy_text(
    struct http_exchange *this, char *target, size_t capacity,
    const char *value);

/**
 * @brief Reads the owner listener.
 *
 * @param this Target connection; must not be NULL.
 *
 * @return Returns the owning listener.
 *
 * @note Read-only accessor.
 */
static inline struct http_server *http_exchange_get_server(struct http_exchange *this) {
    return this->server;
}

/**
 * @brief Sets the owner listener.
 *
 * @param this Target connection; must not be NULL.
 * @param listener Owning listener.
 *
 * @return Always returns 0.
 *
 * @note Write-only field accessor.
 */
static inline int http_exchange_set_server(struct http_exchange *this,
                                           struct http_server *listener) {
    this->server = listener;
    return 0;
}

/**
 * @brief Reads the next accepted connection.
 *
 * @param this Target connection; must not be NULL.
 *
 * @return Returns the next connection or NULL.
 *
 * @note Read-only accessor.
 */
static inline struct http_exchange *http_exchange_get_next(struct http_exchange *this) {
    return this->next;
}

/**
 * @brief Sets the next accepted connection.
 *
 * @param this Target connection; must not be NULL.
 * @param next Next connection or NULL.
 *
 * @return Always returns 0.
 *
 * @note Write-only field accessor.
 */
static inline int http_exchange_set_next(struct http_exchange *this, struct http_exchange *next) {
    this->next = next;
    return 0;
}

/**
 * @brief Reads the previous exchange in the server intrusive list.
 *
 * @param this Exchange.
 * @return Previous exchange or NULL.
 */
static inline struct http_exchange *http_exchange_get_previous(
    struct http_exchange *this) {
    return this == NULL ? NULL : this->previous;
}

/**
 * @brief Sets the previous exchange in the server intrusive list.
 *
 * @param this Exchange.
 * @param previous Previous exchange or NULL.
 * @return 0 on success; -1 for NULL input.
 */
static inline int http_exchange_set_previous(
    struct http_exchange *this, struct http_exchange *previous) {
    if (this == NULL)
        return -1;
    this->previous = previous;
    return 0;
}

/**
 * @brief Marks whether the exchange is linked into its server list.
 *
 * @param this Exchange.
 * @param value Non-zero while linked.
 * @return 0 on success; -1 for NULL input.
 */
static inline int http_exchange_set_server_listed(
    struct http_exchange *this, int value) {
    if (this == NULL)
        return -1;
    this->server_listed = value != 0;
    return 0;
}

/**
 * @brief Reports whether the exchange is linked into its server list.
 *
 * @param this Exchange.
 * @return Non-zero while linked.
 */
static inline int http_exchange_get_server_listed(
    struct http_exchange *this) {
    return this != NULL && this->server_listed;
}

/**
 * @brief Reads the owning transport session.
 *
 * @param this Exchange; must not be NULL.
 * @return Session or NULL.
 */
static inline struct http_session *http_exchange_get_session(
    struct http_exchange *this) {
    return this->session;
}

/**
 * @brief Sets the owning transport session.
 *
 * @param this Exchange; must not be NULL.
 * @param session Borrowed session.
 * @return 0 on success; -1 for invalid input.
 */
static inline int http_exchange_set_session(
    struct http_exchange *this, struct http_session *session) {
    if (this == NULL || session == NULL)
        return -1;
    this->session = session;
    this->network_connection =
        http_session_get_network_connection(session);
    return 0;
}

/** @brief Reads HTTP stream identifier. @param this Exchange. @return Stream id. */
static inline uint32_t http_exchange_get_stream_id(
    const struct http_exchange *this) {
    return this == NULL ? 0U : this->stream_id;
}

/** @brief Sets HTTP stream identifier. @param this Exchange. @param value Stream id. @return 0/-1. */
static inline int http_exchange_set_stream_id(
    struct http_exchange *this, uint32_t value) {
    if (this == NULL)
        return -1;
    this->stream_id = value;
    return 0;
}

/**
 * @brief Reads the underlying network connection handle.
 *
 * @param this Target connection; must not be NULL.
 *
 * @return Returns the network connection handle.
 *
 * @note Read-only accessor.
 */
static inline struct connection_record *
http_exchange_get_network_connection(struct http_exchange *this) {
    return this->network_connection;
}

/**
 * @brief Sets the underlying network connection handle.
 *
 * @param this Target connection; must not be NULL.
 * @param connection Network connection handle.
 *
 * @return Always returns 0.
 *
 * @note Write-only field accessor.
 */
static inline int http_exchange_set_network_connection(struct http_exchange *this,
                                                       struct connection_record *connection) {
    this->network_connection = connection;
    return 0;
}

/**
 * @brief Reads the optional accepted TLS session.
 *
 * @param this Exchange; may be NULL.
 *
 * @return Returns the TLS session or NULL for plain HTTP.
 *
 * @note Read-only accessor.
 */
static inline struct http_tls_session *http_exchange_get_tls_session(struct http_exchange *this) {
    return this == NULL ? NULL :
        http_session_get_tls_session(this->session);
}

/**
 * @brief Sets the optional accepted TLS session.
 *
 * @param this Exchange; must not be NULL.
 * @param tls_session TLS session or NULL for plain HTTP.
 *
 * @return Always returns 0.
 *
 * @note The TLS session is owned by the transport session.
 */
static inline int http_exchange_set_tls_session(struct http_exchange *this,
                                                struct http_tls_session *tls_session) {
    return this == NULL ? -1 :
        http_session_set_tls_session(this->session, tls_session);
}

/**
 * @brief Reads the connection parser state.
 *
 * @param this Target connection; must not be NULL.
 *
 * @return Returns the current state.
 *
 * @note Read-only accessor.
 */
static inline enum http_exchange_state http_exchange_get_state(struct http_exchange *this) {
    return this->state;
}

/**
 * @brief Sets the connection parser state.
 *
 * @param this Target connection; must not be NULL.
 * @param state New parser state.
 *
 * @return Always returns 0.
 *
 * @note Write-only field accessor.
 */
static inline int http_exchange_set_state(struct http_exchange *this,
                                          enum http_exchange_state state) {
    this->state = state;
    return 0;
}

/**
 * @brief Reads whether request parsing has reached a terminal result.
 *
 * @param this Exchange; must not be NULL.
 *
 * @return Non-zero when parsing is complete or invalid.
 */
static inline int http_exchange_get_request_complete(struct http_exchange *this) {
    return this->request.request_complete;
}

/**
 * @brief Reads whether the HTTP header delimiter was parsed.
 *
 * @param this Exchange.
 * @return Non-zero after headers are complete.
 */
static inline int http_exchange_get_headers_complete(
    struct http_exchange *this) {
    return this == NULL ? 0 : this->request.headers_complete;
}

/** @brief Reads current request HTTP version. @param this Exchange. @return Version. */
static inline const char *http_exchange_get_request_version(
    struct http_exchange *this) {
    return this == NULL ? "" : this->request.request_version;
}

/** @brief Reads negotiated keep-alive flag. @param this Exchange. @return Flag. */
static inline int http_exchange_get_keep_alive(struct http_exchange *this) {
    return this == NULL ? 0 : this->request.keep_alive;
}

/** @brief Sets negotiated keep-alive flag. @param this Exchange. @param value Flag. @return 0/-1. */
static inline int http_exchange_set_keep_alive(
    struct http_exchange *this, int value) {
    if (this == NULL)
        return -1;
    this->request.keep_alive = value != 0;
    return 0;
}

/** @brief Reads completed request count. @param this Exchange. @return Count. */
static inline size_t http_exchange_get_completed_request_count(
    struct http_exchange *this) {
    return this == NULL ? 0U :
        http_session_get_completed_request_count(this->session);
}

/** @brief Increments completed request count. @param this Exchange. @return New count. */
static inline size_t http_exchange_increment_completed_request_count(
    struct http_exchange *this) {
    return this == NULL ? 0U :
        http_session_increment_completed_request_count(this->session);
}

/**
 * @brief Resets per-request state while preserving connection/TLS identity.
 *
 * @param this Exchange.
 * @return 0 on success; -1 when request-owned resources remain unresolved.
 */
static inline int http_exchange_reset_request(struct http_exchange *this) {
    if (this == NULL)
        return -1;
    if (this->structured_request_initialized) {
        if (pkgtool_http_message_request_release(
                &this->structured_request) != 0)
            return -1;
        this->structured_request_initialized = false;
    }
    if (http_request_context_reset(&this->request) != 0)
        return -1;
    atomic_store(&this->completion_claimed, false);
    atomic_store(&this->handler_cleanup_complete, false);
    atomic_store(&this->response_frozen, false);
    this->state = HTTP_EXCHANGE_READING;
    return 0;
}

/**
 * @brief Marks request parsing as complete or invalid.
 *
 * @param this Exchange; must not be NULL.
 * @param request_complete Completion flag.
 *
 * @return Always returns 0.
 */
static inline int http_exchange_set_request_complete(
    struct http_exchange *this, int request_complete) {
    this->request.request_complete = request_complete != 0;
    return 0;
}

/**
 * @brief Returns the parsed HTTP method.
 *
 * @param this Connection handle; may be NULL.
 *
 * @return Returns a NUL-terminated method or an empty string.
 *
 * @note The pointer remains valid until connection close.
 */
static inline const char *http_exchange_get_method(struct http_exchange *this) {
    return this == NULL ? "" : this->request.method;
}

/**
 * @brief Returns the parsed request path without the query string.
 *
 * @param this Connection handle; may be NULL.
 *
 * @return Returns a NUL-terminated path or an empty string.
 *
 * @note The pointer remains valid until connection close.
 */
static inline const char *http_exchange_get_path(struct http_exchange *this) {
    return this == NULL ? "" : this->request.path;
}

/**
 * @brief Returns the parsed query string.
 *
 * @param this Connection handle; may be NULL.
 *
 * @return Returns a NUL-terminated query or an empty string.
 *
 * @note The returned query excludes '?'.
 */
static inline const char *http_exchange_get_query(struct http_exchange *this) {
    return this == NULL ? "" : this->request.query;
}

/** @brief Reads request Origin. @param this Exchange. @return NUL string or empty. */
static inline const char *http_exchange_get_cors_origin(
    struct http_exchange *this) {
    return this == NULL ? "" : this->request.cors_origin;
}

/** @brief Reads preflight requested method. @param this Exchange. @return Method or empty. */
static inline const char *http_exchange_get_cors_request_method(
    struct http_exchange *this) {
    return this == NULL ? "" : this->request.cors_request_method;
}

/** @brief Reads the connection request ID. @param this Exchange. @return ID or empty. */
static inline const char *http_exchange_get_request_id(
    struct http_exchange *this) {
    return this == NULL ? "" : this->request.request_id;
}

/** @brief Sets the connection request ID. @param this Exchange. @param value ID. @return 0/-1. */
static inline int http_exchange_set_request_id(
    struct http_exchange *this, const char *value) {
    if (this == NULL || value == NULL)
        return -1;
    return http_exchange_copy_text(
        this, this->request.request_id, sizeof(this->request.request_id), value);
}

/**
 * @brief Returns the parsed request body.
 *
 * @param this Connection handle; may be NULL.
 * @param size Output body size; may be NULL.
 *
 * @return Returns the body pointer or NULL.
 *
 * @note The pointer remains valid until connection close.
 */
static inline const void *http_exchange_get_body(struct http_exchange *this, size_t *size) {
    if (size != NULL) {
        *size = 0U;
    }
    if (this == NULL || !this->request.headers_complete) {
        return NULL;
    }
    if (size != NULL) {
        *size = this->request.body_size;
    }
    return this->request.request_data == NULL ? NULL :
        this->request.request_data + this->request.body_offset;
}

/**
 * @brief Reads the request deadline/cancellation control.
 *
 * @param this Exchange.
 * @return Borrowed control or NULL.
 */
static inline struct http_request_control *
http_exchange_get_request_control(struct http_exchange *this) {
    return this == NULL ? NULL :
        http_request_context_get_control(&this->request);
}

/**
 * @brief Returns the complete buffered raw request.
 *
 * @param this Exchange.
 * @param size Output byte count.
 *
 * @return Borrowed request data or NULL.
 */
static inline const void *http_exchange_get_request_data(
    struct http_exchange *this, size_t *size) {
    if (size != NULL)
        *size = this == NULL ? 0U : this->request.request_size;
    return this == NULL ? NULL : this->request.request_data;
}

/** @brief Reads currently buffered request bytes. @param this Exchange. @return Byte count. */
static inline size_t http_exchange_get_request_size(
    struct http_exchange *this) {
    return this == NULL ? 0U : this->request.request_size;
}

/** @brief Reads the declared Content-Length body size. @param this Exchange. @return Bytes. */
static inline size_t http_exchange_get_declared_body_size(
    struct http_exchange *this) {
    return this == NULL ? 0U : this->request.body_size;
}

/** @brief Reads decoded body bytes received. @param this Exchange. @return Bytes. */
static inline size_t http_exchange_get_body_received(
    struct http_exchange *this) {
    return this == NULL ? 0U : this->request.body_received;
}

/**
 * @brief Reads the selected request-body ceiling.
 *
 * @param this Exchange.
 * @return Effective byte limit; zero before route selection.
 */
static inline size_t http_exchange_get_request_body_limit(
    struct http_exchange *this) {
    return this == NULL ? 0U : this->request.body_limit;
}

/**
 * @brief Stores the selected request-body ceiling.
 *
 * @param this Exchange.
 * @param value Effective byte limit.
 * @return 0 on success; -1 for NULL input.
 */
static inline int http_exchange_set_request_body_limit(
    struct http_exchange *this, size_t value) {
    if (this == NULL)
        return -1;
    this->request.body_limit = value;
    return 0;
}

/** @brief Reads file-upload streaming mode. @param this Exchange. @return Flag. */
static inline int http_exchange_get_file_upload_mode(
    struct http_exchange *this) {
    return this == NULL ? 0 : this->request.file_upload_mode;
}

/** @brief Reads chunked transfer mode. @param this Exchange. @return Flag. */
static inline int http_exchange_get_transfer_chunked(
    struct http_exchange *this) {
    return this == NULL ? 0 : this->request.transfer_chunked;
}

/** @brief Attaches one framework-owned streaming upload file. @param this Exchange. @param file File. @return 0/-1. */
static inline int http_exchange_set_request_file(
    struct http_exchange *this, struct http_file *file) {
    if (this == NULL || file == NULL)
        return -1;
    this->request.request_file = file;
    this->request.file_upload_mode = 1;
    this->request.body_received = 0U;
    return 0;
}

/** @brief Reads the framework-owned streaming upload file. @param this Exchange. @return File. */
static inline struct http_file *http_exchange_get_request_file(
    struct http_exchange *this) {
    return this == NULL ? NULL : this->request.request_file;
}

/** @brief Transfers the streaming upload file out of the exchange. @param this Exchange. @return File. */
static inline struct http_file *http_exchange_take_request_file(
    struct http_exchange *this) {
    struct http_file *file;
    if (this == NULL)
        return NULL;
    file = this->request.request_file;
    this->request.request_file = NULL;
    return file;
}

/**
 * @brief Reads the borrowed pending response file.
 *
 * @param this Exchange.
 * @return User-owned response file, or NULL.
 */
static inline struct http_file *http_exchange_get_response_file(
    struct http_exchange *this) {
    return this == NULL ? NULL : this->request.response_file;
}

/** @brief Reads response Content-Type. @param this Exchange. @return Borrowed type. */
static inline const char *http_exchange_get_response_content_type(
    struct http_exchange *this) {
    return this == NULL ? "" : this->request.response_content_type;
}

/** @brief Reads the in-memory response body. @param this Exchange. @param size Output size. @return Borrowed body. */
static inline const void *http_exchange_get_response_body(
    struct http_exchange *this, size_t *size) {
    if (size != NULL)
        *size = this == NULL ? 0U : this->request.response_body_size;
    return this == NULL ? NULL : this->request.response_body;
}

/** @brief Reads selected response-file offset. @param this Exchange. @return Offset. */
static inline uint64_t http_exchange_get_response_file_offset(
    struct http_exchange *this) {
    return this == NULL ? 0U : this->request.response_file_offset;
}

/** @brief Reads selected response-file size. @param this Exchange. @return Size. */
static inline uint64_t http_exchange_get_response_file_size(
    struct http_exchange *this) {
    return this == NULL ? 0U : this->request.response_file_size;
}

/**
 * @brief Marks one response as transmitted by a non-HTTP/1 sink.
 *
 * @param this Exchange.
 * @return 0 on success; -1 for invalid input.
 */
static inline int http_exchange_mark_responded(struct http_exchange *this) {
    if (this == NULL)
        return -1;
    this->request.responded = true;
    this->state = HTTP_EXCHANGE_RESPONDED;
    return 0;
}

/**
 * @brief Attaches one user-owned file as the pending response payload.
 *
 * @param this Exchange.
 * @param status HTTP status.
 * @param content_type Response content type.
 * @param file Borrowed user-owned file.
 * @return 0 on success; -1 on invalid input.
 */
static inline int http_exchange_set_response_file(
    struct http_exchange *this, int status, const char *content_type,
    struct http_file *file) {
    unsigned char *body;
    if (this == NULL || atomic_load(&this->response_frozen) ||
        file == NULL || status < 100 || status > 599 ||
        http_exchange_copy_text(
            this, this->request.response_content_type,
            sizeof(this->request.response_content_type),
            content_type == NULL ? "application/octet-stream" :
                                   content_type) != 0)
        return -1;
    body = this->request.response_body;
    this->request.response_body = NULL;
    this->request.response_body_size = 0U;
    free(body);
    this->request.response_file = file;
    this->request.response_file_offset = 0U;
    this->request.response_file_size = http_file_get_size(file);
    this->request.response_status = status;
    return 0;
}

/**
 * @brief Selects one byte range of a user-owned response file.
 *
 * @param this Exchange.
 * @param status HTTP status.
 * @param content_type Response content type.
 * @param file Borrowed file.
 * @param offset Start byte.
 * @param size Selected byte count.
 * @return 0 on success; -1 for invalid range.
 */
static inline int http_exchange_set_response_file_range(
    struct http_exchange *this, int status, const char *content_type,
    struct http_file *file, uint64_t offset, uint64_t size) {
    uint64_t file_size;
    if (this == NULL || file == NULL || status < 100 || status > 599)
        return -1;
    file_size = http_file_get_size(file);
    if (offset > file_size || size > file_size - offset)
        return -1;
    if (http_exchange_set_response_file(
            this, status, content_type, file) != 0)
        return -1;
    this->request.response_file_offset = offset;
    this->request.response_file_size = size;
    return 0;
}

/**
 * @brief Stores response cleanup until after network transmission.
 *
 * @param this Exchange.
 * @param response Handler response pointer.
 * @param end_handler Registered cleanup callback.
 * @return 0 on success; -1 for invalid arguments or existing cleanup.
 */
static inline int http_exchange_set_deferred_response(
    struct http_exchange *this, void *response,
    pkgtool_http_end_handler end_handler) {
    if (this == NULL || atomic_load(&this->response_frozen) ||
        response == NULL || end_handler == NULL ||
        this->request.deferred_response != NULL)
        return -1;
    this->request.deferred_response = response;
    this->request.deferred_end_handler = end_handler;
    return 0;
}

/**
 * @brief Copies extra response header lines.
 *
 * @param this Exchange.
 * @param headers Header bytes including trailing CRLF.
 * @param size Header byte count.
 * @return 0 on success; -1 on invalid input or allocation failure.
 */
static inline int http_exchange_set_response_headers(
    struct http_exchange *this, const char *headers, size_t size) {
    char *copy = NULL;
    size_t cursor = 0U;
    size_t output_length = 0U;
    if (this == NULL || atomic_load(&this->response_frozen) ||
        (headers == NULL && size != 0U))
        return -1;
    if (size != 0U) {
        copy = (char *)malloc(size + 1U);
        if (copy == NULL)
            return -1;
        while (cursor < size) {
            size_t line_end = cursor;
            size_t colon = cursor;
            while (line_end + 1U < size &&
                   !(headers[line_end] == '\r' &&
                     headers[line_end + 1U] == '\n'))
                ++line_end;
            if (line_end + 1U >= size)
                goto invalid;
            while (colon < line_end && headers[colon] != ':')
                ++colon;
            if (colon >= line_end)
                goto invalid;
            if (line_end - cursor == sizeof("Content-Type") - 1U &&
                strncasecmp(
                    headers + cursor, "Content-Type",
                    sizeof("Content-Type") - 1U) == 0) {
                size_t start = colon + 1U;
                size_t end = line_end;
                while (start < end &&
                       (headers[start] == ' ' || headers[start] == '\t'))
                    ++start;
                while (end > start &&
                       (headers[end - 1U] == ' ' ||
                        headers[end - 1U] == '\t'))
                    --end;
                if (end - start + 1U >
                    sizeof(this->request.response_content_type))
                    goto invalid;
                memcpy(
                    this->request.response_content_type, headers + start,
                    end - start);
                this->request.response_content_type[end - start] = '\0';
            } else if (!((line_end - cursor ==
                              sizeof("Content-Length") - 1U &&
                          strncasecmp(
                              headers + cursor, "Content-Length",
                              sizeof("Content-Length") - 1U) == 0) ||
                         (line_end - cursor == sizeof("Connection") - 1U &&
                          strncasecmp(
                              headers + cursor, "Connection",
                              sizeof("Connection") - 1U) == 0) ||
                         (line_end - cursor == sizeof("Date") - 1U &&
                          strncasecmp(
                              headers + cursor, "Date",
                              sizeof("Date") - 1U) == 0) ||
                         (line_end - cursor ==
                              sizeof("Transfer-Encoding") - 1U &&
                          strncasecmp(
                              headers + cursor, "Transfer-Encoding",
                              sizeof("Transfer-Encoding") - 1U) == 0) ||
                         (line_end - cursor ==
                              sizeof("X-Request-Id") - 1U &&
                          strncasecmp(
                              headers + cursor, "X-Request-Id",
                              sizeof("X-Request-Id") - 1U) == 0))) {
                size_t line_size = line_end + 2U - cursor;
                memcpy(copy + output_length, headers + cursor, line_size);
                output_length += line_size;
            }
            cursor = line_end + 2U;
        }
        copy[output_length] = '\0';
    }
    free(this->request.response_headers);
    this->request.response_headers = output_length == 0U ? NULL : copy;
    this->request.response_headers_size = output_length;
    if (output_length == 0U)
        free(copy);
    return 0;

invalid:
    free(copy);
    return -1;
}

/** @brief Reads normalized extra response headers. @param this Exchange. @param size Output bytes. @return Borrowed headers. */
static inline const char *http_exchange_get_response_headers(
    struct http_exchange *this, size_t *size) {
    if (size != NULL)
        *size = this == NULL ? 0U : this->request.response_headers_size;
    return this == NULL ? NULL : this->request.response_headers;
}

/**
 * @brief Copies trailing response fields.
 *
 * @param this Exchange.
 * @param trailers CRLF-delimited `name: value` lines.
 * @param size Byte count.
 * @return 0 on success; -1 for invalid input/allocation.
 */
static inline int http_exchange_set_response_trailers(
    struct http_exchange *this, const char *trailers, size_t size) {
    struct http_header validator;
    char *copy = NULL;
    if (this == NULL || atomic_load(&this->response_frozen) ||
        (trailers == NULL && size != 0U) ||
        size == SIZE_MAX)
        return -1;
    if (http_header_init(&validator) != 0)
        return -1;
    if (trailers != NULL && size != 0U) {
        if (!http_header_text_valid(&validator, trailers, size))
            goto fail;
        copy = (char *)malloc(size + 1U);
        if (copy == NULL)
            goto fail;
        memcpy(copy, trailers, size);
        copy[size] = '\0';
    }
    (void)http_header_release(&validator);
    free(this->request.response_trailers);
    this->request.response_trailers = copy;
    this->request.response_trailers_size = copy == NULL ? 0U : size;
    return 0;

fail:
    free(copy);
    (void)http_header_release(&validator);
    return -1;
}

/**
 * @brief Reads normalized response trailers.
 *
 * @param this Exchange.
 * @param size Output byte count.
 * @return Borrowed trailer text or NULL.
 */
static inline const char *http_exchange_get_response_trailers(
    struct http_exchange *this, size_t *size) {
    if (size != NULL)
        *size = this == NULL ? 0U : this->request.response_trailers_size;
    return this == NULL ? NULL : this->request.response_trailers;
}

/**
 * @brief Invokes and clears one deferred response cleanup callback.
 *
 * @param this Exchange.
 * @return 0 when absent/successful; negative callback status on failure.
 */
static inline int http_exchange_finish_deferred_response(
    struct http_exchange *this) {
    int result = 0;
    void *response;
    pkgtool_http_end_handler end_handler;
    if (this == NULL)
        return -1;
    response = this->request.deferred_response;
    end_handler = this->request.deferred_end_handler;
    this->request.deferred_response = NULL;
    this->request.deferred_end_handler = NULL;
    if (response != NULL) {
        result = end_handler == NULL ? -1 : end_handler(response);
    }
    return result;
}

/**
 * @brief Returns the configured response status.
 *
 * @param this Connection handle; may be NULL.
 *
 * @return Returns the status code or 0 when unset.
 *
 * @note Read-only accessor.
 */
static inline int http_exchange_get_response_status(struct http_exchange *this) {
    return this == NULL ? 0 : this->request.response_status;
}

/** @brief Reads pending response body bytes. @param this Exchange. @return Byte count. */
static inline uint64_t http_exchange_get_response_body_size(
    struct http_exchange *this) {
    if (this == NULL)
        return 0U;
    return this->request.response_file == NULL
        ? (uint64_t)this->request.response_body_size : this->request.response_file_size;
}

/**
 * @brief Copies text with exact-capacity rejection.
 *
 * @param target Destination buffer.
 * @param capacity Destination capacity.
 * @param value Source text; NULL clears the target.
 *
 * @return Returns 0 on success; -1 for oversized text.
 *
 * @note The target is always NUL-terminated on success.
 */
static inline int http_exchange_copy_text(
    struct http_exchange *this, char *target, size_t capacity,
    const char *value) {
    size_t length;
    (void)this;

    if (value == NULL) {
        target[0] = '\0';
        return 0;
    }
    length = strlen(value);
    if (length >= capacity) {
        return -1;
    }
    memcpy(target, value, length + 1U);
    return 0;
}

/**
 * @brief Initializes one accepted HTTP connection.
 *
 * @param this Target connection; must not be NULL.
 * @param session Owning transport session.
 *
 * @return Returns 0 on success; -1 for invalid input.
 *
 * @note The request parser starts in READING state.
 */
static inline int http_exchange_init(
    struct http_exchange *this, struct http_session *session) {
    if (this == NULL || session == NULL ||
        http_session_get_server(session) == NULL ||
        http_session_get_network_connection(session) == NULL) {
        return -1;
    }
    this->server = NULL;
    this->next = NULL;
    this->previous = NULL;
    this->session = NULL;
    this->network_connection = NULL;
    this->stream_id = 0U;
    this->state = HTTP_EXCHANGE_READING;
    this->h2_body_limit = 0U;
    memset(this->connect_protocol, 0, sizeof(this->connect_protocol));
    memset(this->push_path, 0, sizeof(this->push_path));
    this->extended_connect = false;
    this->extended_connect_accepted = false;
    this->extended_connect_send_closed = false;
    this->push_requested = false;
    this->structured_request_initialized = false;
    this->server_listed = false;
    atomic_init(&this->reference_count, 1U);
    atomic_init(&this->handler_active, false);
    atomic_init(&this->completion_claimed, false);
    atomic_init(&this->handler_cleanup_complete, false);
    atomic_init(&this->response_frozen, false);
    atomic_init(&this->detached, false);
    if (http_request_context_init(&this->request) != 0)
        return -1;
    (void)http_exchange_set_server(
        this, http_session_get_server(session));
    (void)http_exchange_set_session(this, session);
    (void)http_exchange_set_stream_id(this, 1U);
    (void)http_exchange_set_state(this, HTTP_EXCHANGE_READING);
    return 0;
}

/**
 * @brief Initializes one HTTP/2 stream exchange after pseudo-header validation.
 *
 * @param this Exchange.
 * @param session Owning transport session.
 * @param stream_id Client-initiated HTTP/2 stream id.
 * @param method Validated :method value.
 * @param target Validated :path value.
 * @return 0 on success; -1 for invalid input or structured-request failure.
 */
static inline int http_exchange_init_h2_request(
    struct http_exchange *this, struct http_session *session,
    uint32_t stream_id, const char *method, const char *target) {
    struct pkgtool_http_message *message;
    if (this == NULL || session == NULL || method == NULL || target == NULL ||
        stream_id == 0U || stream_id > 0x7fffffffU ||
        http_exchange_init(this, session) != 0 ||
        pkgtool_http_message_request_init_structured(
            &this->structured_request, method, target, NULL, 0U) != 0 ||
        http_exchange_copy_text(
            this, this->request.method, sizeof(this->request.method),
            method) != 0 ||
        http_exchange_copy_text(
            this, this->request.path, sizeof(this->request.path),
            pkgtool_http_message_request_path(
                &this->structured_request)) != 0 ||
        http_exchange_copy_text(
            this, this->request.query, sizeof(this->request.query),
            pkgtool_http_message_request_query(
                &this->structured_request)) != 0 ||
        http_exchange_copy_text(
            this, this->request.request_version,
            sizeof(this->request.request_version), "HTTP/2.0") != 0)
        return -1;
    message = pkgtool_http_message_request_get_message(
        &this->structured_request);
    if (message == NULL)
        return -1;
    (void)pkgtool_http_message_set_body_offset(message, 0U);
    (void)http_exchange_set_stream_id(this, stream_id);
    this->h2_body_limit =
        CONFIG_PKGTOOL_HTTP_SERVER_BODY_CAPACITY;
    this->structured_request_initialized = true;
    this->request.keep_alive = true;
    return 0;
}

/**
 * @brief Appends one validated HTTP/2 regular header to the structured request.
 *
 * @param this HTTP/2 exchange.
 * @param name Lowercase header name.
 * @param name_length Name length.
 * @param value Header value.
 * @param value_length Value length.
 * @return 0 on success; -1 for invalid state/header.
 */
static inline int http_exchange_append_h2_header(
    struct http_exchange *this, const char *name, size_t name_length,
    const char *value, size_t value_length) {
    if (this == NULL || !this->structured_request_initialized)
        return -1;
    return pkgtool_http_message_request_append_header(
        &this->structured_request, name, name_length,
        value, value_length);
}

/**
 * @brief Marks the HTTP/2 regular-header section complete.
 *
 * @param this HTTP/2 exchange.
 * @return 0 on success; -1 for invalid state.
 */
static inline int http_exchange_finish_h2_headers(
    struct http_exchange *this) {
    if (this == NULL || !this->structured_request_initialized)
        return -1;
    this->request.headers_complete = true;
    return 0;
}

/**
 * @brief Appends HTTP/2 DATA bytes to exchange-owned request storage.
 *
 * @param this HTTP/2 exchange with complete headers.
 * @param data DATA bytes.
 * @param size Byte count.
 * @return 0 on success, 1 when the configured body limit is exceeded,
 *         -1 for invalid state/storage failure.
 *
 * @note This initial synchronous path supports ordinary body fields up to
 *       CONFIG_PKGTOOL_HTTP_SERVER_BODY_CAPACITY. Streaming file bodies remain
 *       a separate follow-up path.
 */
static inline int http_exchange_append_h2_body(
    struct http_exchange *this, const void *data, size_t size) {
    if (this == NULL || data == NULL || size == 0U ||
        !this->structured_request_initialized ||
        !this->request.headers_complete)
        return -1;
    if (this->request.file_upload_mode) {
        if (this->request.body_received > this->h2_body_limit ||
            size > this->h2_body_limit -
                this->request.body_received)
            return 1;
        if (this->request.request_file == NULL ||
            http_file_write(
                this->request.request_file,
                (uint64_t)this->request.body_received,
                data, size, NULL) != 0)
            return -1;
        this->request.body_received += size;
        if (this->request.body_size < this->request.body_received)
            this->request.body_size = this->request.body_received;
        return 0;
    }
    if (this->request.body_received > this->h2_body_limit ||
        size > this->h2_body_limit - this->request.body_received)
        return 1;
    if (this->request.body_received >
            SIZE_MAX - size - 1U ||
        http_request_context_reserve(
            &this->request,
            this->request.body_received + size + 1U) != 0)
        return -1;
    memcpy(
        this->request.request_data + this->request.body_received,
        data, size);
    this->request.body_received += size;
    this->request.body_size = this->request.body_received;
    this->request.request_size = this->request.body_received;
    this->request.request_data[this->request.request_size] = '\0';
    if (pkgtool_http_message_request_set_body(
            &this->structured_request,
            (const char *)this->request.request_data,
            this->request.body_received) != 0)
        return -1;
    return 0;
}

/**
 * @brief Sets the declared HTTP/2 request-body size used by file streaming.
 *
 * @param this HTTP/2 exchange.
 * @param body_size Declared Content-Length or zero when unknown.
 * @return 0 on success; -1 for invalid input.
 */
static inline int http_exchange_set_h2_declared_body_size(
    struct http_exchange *this, size_t body_size) {
    if (this == NULL)
        return -1;
    this->request.body_size = body_size;
    return 0;
}

/**
 * @brief Sets the maximum HTTP/2 body bytes accepted for one exchange.
 *
 * @param this HTTP/2 exchange.
 * @param limit Maximum byte count.
 * @return 0 on success; -1 for invalid input.
 */
static inline int http_exchange_set_h2_body_limit(
    struct http_exchange *this, size_t limit) {
    if (this == NULL)
        return -1;
    this->h2_body_limit = limit;
    return 0;
}

/**
 * @brief Marks one complete HTTP/2 stream request ready for dispatch.
 *
 * @param this HTTP/2 exchange.
 * @return 0 on success; -1 for invalid state.
 */
static inline int http_exchange_finish_h2_request(
    struct http_exchange *this) {
    if (this == NULL || !this->structured_request_initialized ||
        !this->request.headers_complete)
        return -1;
    if (this->request.file_upload_mode &&
        this->request.request_file != NULL &&
        http_file_set_read_only(this->request.request_file, 1) != 0)
        return -1;
    this->request.request_complete = true;
    this->state = HTTP_EXCHANGE_DISPATCHED;
    return 0;
}

/**
 * @brief Returns the structured request owned by one HTTP/2 exchange.
 *
 * @param this Exchange.
 * @return Structured request, or NULL outside an initialized H2 stream.
 */
static inline struct pkgtool_http_message_request *
http_exchange_get_structured_request(struct http_exchange *this) {
    return this == NULL || !this->structured_request_initialized
        ? NULL : &this->structured_request;
}

/**
 * @brief Validates the Host requirement for an HTTP/1.1 request.
 *
 * @param this Exchange used for object-style call.
 * @param request Parsed request whose header section is complete.
 * @return 1 when Host rules pass; otherwise 0.
 *
 * @note HTTP/1.0 may omit Host. HTTP/1.1 requires exactly one non-empty Host
 *       value without list separators, whitespace or path/authority injection.
 */
static inline int http_exchange_validate_host(
    struct http_exchange *this, const struct pkgtool_http_message_request *request) {
    const struct pkgtool_http_message *message;
    const char *host;
    size_t host_count = 0U;
    size_t index;
    (void)this;
    if (request == NULL)
        return 0;
    message = pkgtool_http_message_request_get_const_message(request);
    if (strcmp(pkgtool_http_message_get_version(message), "HTTP/1.1") != 0)
        return 1;
    for (index = 0U;
         index < pkgtool_http_message_get_header_count(message);
         ++index) {
        const char *name = pkgtool_http_message_get_header_name(
            message, index);
        if (name != NULL && strcasecmp(name, "Host") == 0)
            ++host_count;
    }
    if (host_count != 1U)
        return 0;
    host = pkgtool_http_message_request_header(request, "Host");
    if (host == NULL || host[0] == '\0')
        return 0;
    for (index = 0U; host[index] != '\0'; ++index) {
        unsigned char byte = (unsigned char)host[index];
        if (byte <= 0x20U || byte == 0x7fU ||
            byte == ',' || byte == '/' || byte == '\\')
            return 0;
    }
    return 1;
}

/**
 * @brief Parses and copies one request using the shared HTTP message subsystem.
 *
 * @param this Connection handle in READING state.
 * @param header_size Header size detected by the exchange buffer.
 *
 * @return Returns 1 when complete; 0 when more data is needed; -1 for invalid input.
 */
static inline int http_exchange_parse_headers(struct http_exchange *this, size_t header_size) {
    struct pkgtool_http_message_request request;
    struct pkgtool_http_message *message;
    int request_state;
    size_t declared_body;
    size_t body_size = 0U;
    const void *body;
    const char *origin;
    const char *requested_method;

    message = pkgtool_http_message_request_get_message(&request);
    if (pkgtool_http_message_request_init(
            &request, (const char *)this->request.request_data,
            this->request.request_size) != 0) {
        return -1;
    }
    request_state = pkgtool_http_message_request_state(&request);
    declared_body =
        pkgtool_http_message_request_declared_body_length(&request);
    if (request_state < 0 ||
        http_exchange_copy_text(
            this, this->request.method, sizeof(this->request.method),
            pkgtool_http_message_get_method(message)) != 0 ||
        http_exchange_copy_text(
            this, this->request.path, sizeof(this->request.path),
            pkgtool_http_message_get_path(message)) != 0 ||
        http_exchange_copy_text(
            this, this->request.query, sizeof(this->request.query),
            pkgtool_http_message_get_query(message)) != 0 ||
        http_exchange_copy_text(
            this, this->request.request_version,
            sizeof(this->request.request_version),
            pkgtool_http_message_get_version(message)) != 0) {
        (void)pkgtool_http_message_request_release(&request);
        return -1;
    }
    if (!http_exchange_validate_host(this, &request)) {
        (void)pkgtool_http_message_request_release(&request);
        return -1;
    }
    this->request.body_offset = header_size;
    this->request.body_size = declared_body;
    this->request.transfer_chunked =
        pkgtool_http_message_get_transfer_chunked(message);
    this->request.chunk_state = HTTP_REQUEST_CHUNK_SIZE_LINE;
    this->request.headers_complete = true;
    origin = pkgtool_http_message_request_header(&request, "Origin");
    requested_method = pkgtool_http_message_request_header(
        &request, "Access-Control-Request-Method");
    if (origin != NULL &&
        http_exchange_copy_text(
            this, this->request.cors_origin, sizeof(this->request.cors_origin),
            origin) != 0) {
        (void)pkgtool_http_message_request_release(&request);
        return -1;
    }
    if (requested_method != NULL &&
        http_exchange_copy_text(
            this, this->request.cors_request_method,
            sizeof(this->request.cors_request_method), requested_method) != 0) {
        (void)pkgtool_http_message_request_release(&request);
        return -1;
    }
    if (request_state == 0) {
        (void)pkgtool_http_message_request_release(&request);
        return 0;
    }
    if (declared_body == 0U) {
        (void)pkgtool_http_message_request_release(&request);
        return 1;
    }
    body = pkgtool_http_message_request_body(&request, &body_size);
    if (body == NULL) {
        (void)pkgtool_http_message_request_release(&request);
        return -1;
    }
    this->request.body_received = body_size;
    (void)pkgtool_http_message_request_release(&request);
    return 1;
}

/**
 * @brief Appends bytes until the HTTP header delimiter is complete.
 *
 * @param this Exchange.
 * @param data Incoming network bytes.
 * @param size Incoming byte count.
 * @param consumed Output bytes copied into the header buffer.
 * @return 2 headers complete, 0 need more, -1 invalid.
 */
static inline int http_exchange_append_headers(
    struct http_exchange *this, const void *data, size_t size,
    size_t *consumed) {
    const unsigned char *bytes = (const unsigned char *)data;
    size_t index;
    if (consumed != NULL)
        *consumed = 0U;
    if (this == NULL || data == NULL || size == 0U ||
        this->request.request_complete || this->request.headers_complete)
        return -1;
    for (index = 0U; index < size; ++index) {
        int parse_result;
        if (this->request.request_size + 1U >=
            CONFIG_PKGTOOL_HTTP_SERVER_HEADER_CAPACITY)
            return -1;
        if (http_request_context_reserve(
                &this->request, this->request.request_size + 2U) != 0)
            return -1;
        this->request.request_data[this->request.request_size++] = bytes[index];
        this->request.request_data[this->request.request_size] = '\0';
        if (this->request.request_size >= 4U &&
            memcmp(
                this->request.request_data + this->request.request_size - 4U,
                "\r\n\r\n", 4U) == 0) {
            parse_result = http_exchange_parse_headers(
                this, this->request.request_size);
            if (parse_result < 0)
                return -1;
            if (consumed != NULL)
                *consumed = index + 1U;
            return 2;
        }
    }
    if (consumed != NULL)
        *consumed = size;
    return 0;
}

/**
 * @brief Parses one HTTP chunk-size line.
 *
 * @param this Exchange.
 * @param line Size line excluding CRLF.
 * @param length Line byte count.
 * @param chunk_size Output decoded chunk size.
 * @return 0 on success; -1 malformed/overflow.
 */
static inline int http_exchange_parse_chunk_size(
    struct http_exchange *this, const char *line, size_t length,
    uint64_t *chunk_size) {
    uint64_t value = 0U;
    size_t index = 0U;
    int digit_seen = 0;
    if (this == NULL || line == NULL || chunk_size == NULL)
        return -1;
    while (index < length && line[index] != ';') {
        unsigned char byte = (unsigned char)line[index];
        unsigned int digit;
        if (byte >= '0' && byte <= '9')
            digit = byte - '0';
        else if (byte >= 'a' && byte <= 'f')
            digit = byte - 'a' + 10U;
        else if (byte >= 'A' && byte <= 'F')
            digit = byte - 'A' + 10U;
        else if (byte == ' ' || byte == '\t')
            break;
        else
            return -1;
        if (value > (UINT64_MAX - digit) / 16U)
            return -1;
        value = value * 16U + digit;
        digit_seen = 1;
        ++index;
    }
    if (!digit_seen)
        return -1;
    while (index < length &&
           (line[index] == ' ' || line[index] == '\t'))
        ++index;
    if (index < length && line[index] != ';')
        return -1;
    *chunk_size = value;
    return 0;
}

/**
 * @brief Appends encoded HTTP chunk bytes and emits decoded body bytes.
 *
 * @param this Exchange.
 * @param data Encoded network bytes.
 * @param size Encoded byte count.
 * @param max_decoded_size Maximum decoded body bytes.
 * @return 1 complete, 0 need more, 2 complete with trailing bytes (the caller
 *         must disable connection reuse), -1 malformed wire, -2 decoded-size
 *         limit, -3 file-buffer storage failure.
 */
static inline int http_exchange_append_chunked_body(
    struct http_exchange *this, const void *data, size_t size,
    size_t max_decoded_size) {
    const unsigned char *bytes = (const unsigned char *)data;
    size_t index = 0U;
    if (this == NULL || data == NULL || size == 0U ||
        !this->request.headers_complete || !this->request.transfer_chunked)
        return -1;
    while (index < size) {
        if (this->request.chunk_state == HTTP_REQUEST_CHUNK_SIZE_LINE ||
            this->request.chunk_state == HTTP_REQUEST_CHUNK_TRAILERS) {
            unsigned char byte = bytes[index++];
            if (this->request.chunk_line_length >=
                sizeof(this->request.chunk_line))
                return -1;
            this->request.chunk_line[
                this->request.chunk_line_length++] = (char)byte;
            if (this->request.chunk_line_length >= 2U &&
                this->request.chunk_line[
                    this->request.chunk_line_length - 2U] == '\r' &&
                this->request.chunk_line[
                    this->request.chunk_line_length - 1U] == '\n') {
                size_t line_length =
                    this->request.chunk_line_length - 2U;
                if (this->request.chunk_state ==
                    HTTP_REQUEST_CHUNK_SIZE_LINE) {
                    uint64_t chunk_size;
                    if (http_exchange_parse_chunk_size(
                            this, this->request.chunk_line,
                            line_length, &chunk_size) != 0)
                        return -1;
                    if (this->request.body_received > max_decoded_size ||
                        chunk_size > max_decoded_size -
                            this->request.body_received)
                        return -2;
                    this->request.chunk_line_length = 0U;
                    if (chunk_size == 0U) {
                        this->request.chunk_state =
                            HTTP_REQUEST_CHUNK_TRAILERS;
                    } else {
                        this->request.chunk_remaining = chunk_size;
                        this->request.chunk_state =
                            HTTP_REQUEST_CHUNK_DATA;
                    }
                } else {
                    this->request.chunk_line_length = 0U;
                    if (line_length == 0U) {
                        this->request.chunk_state =
                            HTTP_REQUEST_CHUNK_COMPLETE;
                        this->request.request_size =
                            this->request.body_offset +
                            this->request.body_received;
                        if (this->request.request_size >=
                            this->request.request_capacity)
                            return -2;
                        this->request.request_data[
                            this->request.request_size] = '\0';
                        return index < size ? 2 : 1;
                    }
                }
            }
        } else if (this->request.chunk_state ==
                   HTTP_REQUEST_CHUNK_DATA) {
            size_t available = size - index;
            size_t take = available < this->request.chunk_remaining
                ? available : (size_t)this->request.chunk_remaining;
            if (this->request.body_received > max_decoded_size ||
                take > max_decoded_size - this->request.body_received)
                return -2;
            if (this->request.file_upload_mode) {
                if (http_file_write(
                        this->request.request_file,
                        (uint64_t)this->request.body_received,
                        bytes + index, take, NULL) != 0)
                    return -3;
            } else {
                if (this->request.body_offset > SIZE_MAX - take - 1U ||
                    this->request.body_received >
                        SIZE_MAX - this->request.body_offset - take - 1U ||
                    http_request_context_reserve(
                        &this->request,
                        this->request.body_offset +
                            this->request.body_received + take + 1U) != 0)
                    return -2;
                memcpy(
                    this->request.request_data +
                        this->request.body_offset +
                        this->request.body_received,
                    bytes + index, take);
            }
            index += take;
            this->request.body_received += take;
            this->request.chunk_remaining -= take;
            if (this->request.chunk_remaining == 0U) {
                this->request.chunk_line_length = 0U;
                this->request.chunk_state =
                    HTTP_REQUEST_CHUNK_DATA_CRLF;
            }
        } else if (this->request.chunk_state ==
                   HTTP_REQUEST_CHUNK_DATA_CRLF) {
            if (this->request.chunk_line_length >= 2U)
                return -1;
            this->request.chunk_line[
                this->request.chunk_line_length++] = (char)bytes[index++];
            if (this->request.chunk_line_length == 2U) {
                if (this->request.chunk_line[0] != '\r' ||
                    this->request.chunk_line[1] != '\n')
                    return -1;
                this->request.chunk_line_length = 0U;
                this->request.chunk_state = HTTP_REQUEST_CHUNK_SIZE_LINE;
            }
        } else if (this->request.chunk_state ==
                   HTTP_REQUEST_CHUNK_COMPLETE) {
            return 2;
        } else {
            return -1;
        }
    }
    return this->request.chunk_state == HTTP_REQUEST_CHUNK_COMPLETE ? 2 : 0;
}

/**
 * @brief Appends ordinary request-body bytes into the bounded exchange buffer.
 *
 * @param this Exchange with complete headers.
 * @param data Body bytes.
 * @param size Byte count.
 * @return 1 body complete, 0 need more, -1 invalid/oversized.
 */
static inline int http_exchange_append_body(
    struct http_exchange *this, const void *data, size_t size) {
    if (this == NULL || data == NULL || size == 0U ||
        !this->request.headers_complete || this->request.file_upload_mode ||
        this->request.body_size > CONFIG_PKGTOOL_HTTP_SERVER_BODY_CAPACITY ||
        size > this->request.body_size - this->request.body_received ||
        this->request.body_offset > SIZE_MAX - size - 1U ||
        this->request.body_received >
            SIZE_MAX - this->request.body_offset - size - 1U ||
        http_request_context_reserve(
            &this->request,
            this->request.body_offset + this->request.body_received +
                size + 1U) != 0)
        return -1;
    memcpy(
        this->request.request_data + this->request.body_offset + this->request.body_received,
        data, size);
    this->request.body_received += size;
    this->request.request_size = this->request.body_offset + this->request.body_received;
    this->request.request_data[this->request.request_size] = '\0';
    return this->request.body_received == this->request.body_size ? 1 : 0;
}

/**
 * @brief Appends streamed upload bytes directly to the request http_file.
 *
 * @param this Exchange in file-upload mode.
 * @param data Body bytes.
 * @param size Byte count.
 * @return 1 body complete, 0 need more, -1 storage/declaration failure.
 */
static inline int http_exchange_append_file_body(
    struct http_exchange *this, const void *data, size_t size) {
    if (this == NULL || data == NULL || size == 0U ||
        !this->request.headers_complete || !this->request.file_upload_mode ||
        this->request.request_file == NULL ||
        size > this->request.body_size - this->request.body_received)
        return -1;
    if (http_file_write(
            this->request.request_file, (uint64_t)this->request.body_received,
            data, size, NULL) != 0)
        return -1;
    this->request.body_received += size;
    return this->request.body_received == this->request.body_size ? 1 : 0;
}

/**
 * @brief Appends one complete request chunk using ordinary body buffering.
 *
 * @param this Exchange.
 * @param data Incoming bytes.
 * @param size Incoming byte count.
 * @return 1 complete, 0 need more, -1 invalid.
 */
static inline int http_exchange_append(
    struct http_exchange *this, const void *data, size_t size) {
    size_t consumed = 0U;
    int result;
    if (this == NULL || data == NULL || size == 0U)
        return -1;
    if (!this->request.headers_complete) {
        result = http_exchange_append_headers(
            this, data, size, &consumed);
        if (result <= 0)
            return result;
        data = (const unsigned char *)data + consumed;
        size -= consumed;
        if (this->request.body_size == 0U)
            return 1;
        if (size == 0U)
            return 0;
    }
    if (this->request.file_upload_mode)
        return http_exchange_append_file_body(this, data, size);
    return http_exchange_append_body(this, data, size);
}

/**
 * @brief Copies and replaces the pending HTTP response.
 *
 * @param this Connection handle.
 * @param status HTTP status code in 100..599.
 * @param content_type Content type; NULL selects text/plain.
 * @param body Response body; NULL is allowed only when size is zero.
 * @param size Response body size.
 *
 * @return Returns 0 on success; -1 for invalid or oversized input.
 *
 * @note The caller may release the source body immediately after this call.
 */
#if defined(__GNUC__) && !defined(__clang__)
/* GCC -fanalyzer does not follow ownership transfer into response_body. */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wanalyzer-malloc-leak"
#endif
static inline int http_exchange_set_response(struct http_exchange *this, int status,
                                             const char *content_type, const void *body,
                                             size_t size) {
    unsigned char *copy = NULL;

    if (this == NULL || atomic_load(&this->response_frozen) ||
        status < 100 || status > 599 ||
        size > CONFIG_PKGTOOL_HTTP_SERVER_RESPONSE_CAPACITY || (body == NULL && size != 0U) ||
        http_exchange_copy_text(this, this->request.response_content_type,
                                sizeof(this->request.response_content_type),
                                content_type == NULL ? "text/plain; charset=utf-8"
                                                     : content_type) != 0) {
        return -1;
    }
    if (size != 0U) {
        copy = malloc(size);
        if (copy == NULL) {
            return -1;
        }
        memcpy(copy, body, size);
    }
    free(this->request.response_body);
    this->request.response_body = copy;
    this->request.response_body_size = size;
    this->request.response_file = NULL;
    this->request.response_file_offset = 0U;
    this->request.response_file_size = 0U;
    this->request.response_status = status;
    return 0;
}
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic pop
#endif

/**
 * @brief Replaces the pending response by transferring body ownership.
 *
 * @param this Exchange.
 * @param status HTTP status code in 100..599.
 * @param content_type Content type; NULL selects text/plain.
 * @param body Heap body owned by the exchange on success, or NULL for size zero.
 * @param size Body size.
 * @return 0 on success; -1 for invalid input or content-type overflow.
 *
 * @note On failure ownership remains with the caller. On success the exchange
 *       owns and eventually releases body without another copy.
 */
static inline int http_exchange_set_response_owned(
    struct http_exchange *this, int status, const char *content_type,
    void *body, size_t size) {
    if (this == NULL || atomic_load(&this->response_frozen) ||
        status < 100 || status > 599 ||
        size > CONFIG_PKGTOOL_HTTP_SERVER_RESPONSE_CAPACITY ||
        (body == NULL && size != 0U) ||
        http_exchange_copy_text(
            this, this->request.response_content_type,
            sizeof(this->request.response_content_type),
            content_type == NULL
                ? "text/plain; charset=utf-8" : content_type) != 0)
        return -1;
    free(this->request.response_body);
    this->request.response_body = body;
    this->request.response_body_size = size;
    this->request.response_file = NULL;
    this->request.response_file_offset = 0U;
    this->request.response_file_size = 0U;
    this->request.response_status = status;
    return 0;
}

/**
 * @brief Replaces the pending response with the timeout response and freezes it.
 *
 * @param this Exchange.
 * @return 0 on success; -1 for invalid input.
 *
 * @note A concurrent handler may still be running. This operation deliberately
 *       leaves deferred handler cleanup and request files for the worker-owned
 *       cleanup path.
 */
static inline int http_exchange_set_timeout_response(
    struct http_exchange *this) {
    static const char body[] = "Gateway Timeout";
    unsigned char *copy;
    if (this == NULL)
        return -1;
    copy = (unsigned char *)malloc(sizeof(body) - 1U);
    if (copy == NULL)
        return -1;
    memcpy(copy, body, sizeof(body) - 1U);
    if (http_exchange_copy_text(
            this, this->request.response_content_type,
            sizeof(this->request.response_content_type),
            "text/plain; charset=utf-8") != 0) {
        free(copy);
        return -1;
    }
    atomic_store(&this->response_frozen, true);
    free(this->request.response_body);
    free(this->request.response_headers);
    free(this->request.response_trailers);
    this->request.response_headers = NULL;
    this->request.response_headers_size = 0U;
    this->request.response_trailers = NULL;
    this->request.response_trailers_size = 0U;
    this->request.response_body = copy;
    this->request.response_body_size = sizeof(body) - 1U;
    this->request.response_file = NULL;
    this->request.response_file_offset = 0U;
    this->request.response_file_size = 0U;
    this->request.response_status = 504;
    this->request.keep_alive = false;
    return 0;
}

/**
 * @brief Writes bytes through HTTPS when present, otherwise plain TCP.
 *
 * @param this Exchange with an active network connection.
 * @param data Bytes to send.
 * @param size Byte count.
 *
 * @return Returns 0 on success; -1 on transport failure.
 *
 * @note TLS sessions use the same HTTP response bytes without protocol coupling.
 */
static inline int http_exchange_write(struct http_exchange *this, const void *data, size_t size) {
    struct http_tls_session *tls_session;
    if (this == NULL || this->network_connection == NULL || (data == NULL && size != 0U)) {
        return -1;
    }
    tls_session = http_exchange_get_tls_session(this);
    if (tls_session != NULL) {
        return http_tls_session_write(
            tls_session, this->network_connection, data, size);
    }
    return pkgtool_network_TCP_send(this->network_connection, data, size, NULL);
}

/**
 * @brief Sends the pending response once.
 *
 * @param this Connection handle with a parsed request.
 *
 * @return Returns 0 on success; -1 on invalid state or transport failure.
 *
 * @note HTTP/1.1 switches to chunked framing when trailers are present; other
 *       response paths use Content-Length and the negotiated connection state.
 */
static inline int http_exchange_send_response(struct http_exchange *this) {
    char *header;
    char date[64] = "";
    size_t header_capacity;
    const char *reason;
    const char *version;
    const char *connection;
    uint64_t content_length;
    int chunked;
    int header_length;
    int body_coalesced = 0;
    size_t coalesced_body_size = 0U;

    if (this == NULL || this->network_connection == NULL || !this->request.request_complete ||
        this->request.responded) {
        return -1;
    }
    if (this->request.response_status == 0) {
        this->request.response_status = 204;
        (void)http_exchange_copy_text(this, this->request.response_content_type,
                                      sizeof(this->request.response_content_type), "text/plain");
    }
    switch (this->request.response_status) {
    case 200:
        reason = "OK";
        break;
    case 201:
        reason = "Created";
        break;
    case 202:
        reason = "Accepted";
        break;
    case 204:
        reason = "No Content";
        break;
    case 206:
        reason = "Partial Content";
        break;
    case 301:
        reason = "Moved Permanently";
        break;
    case 302:
        reason = "Found";
        break;
    case 303:
        reason = "See Other";
        break;
    case 304:
        reason = "Not Modified";
        break;
    case 307:
        reason = "Temporary Redirect";
        break;
    case 308:
        reason = "Permanent Redirect";
        break;
    case 401:
        reason = "Unauthorized";
        break;
    case 403:
        reason = "Forbidden";
        break;
    case 400:
        reason = "Bad Request";
        break;
    case 404:
        reason = "Not Found";
        break;
    case 405:
        reason = "Method Not Allowed";
        break;
    case 409:
        reason = "Conflict";
        break;
    case 413:
        reason = "Payload Too Large";
        break;
    case 415:
        reason = "Unsupported Media Type";
        break;
    case 416:
        reason = "Requested Range Not Satisfiable";
        break;
    case 417:
        reason = "Expectation Failed";
        break;
    case 422:
        reason = "Unprocessable Entity";
        break;
    case 429:
        reason = "Too Many Requests";
        break;
    case 500:
        reason = "Internal Server Error";
        break;
    case 502:
        reason = "Bad Gateway";
        break;
    case 503:
        reason = "Service Unavailable";
        break;
    case 504:
        reason = "Gateway Timeout";
        break;
    default:
        reason = "Response";
        break;
    }
    version = this->request.request_version[0] == '\0'
        ? "HTTP/1.0" : this->request.request_version;
    connection = this->request.keep_alive ? "keep-alive" : "close";
    content_length = this->request.response_file == NULL
        ? (uint64_t)this->request.response_body_size : this->request.response_file_size;
    chunked =
        strcmp(version, "HTTP/1.1") == 0 &&
        strcmp(this->request.method, "HEAD") != 0 &&
        this->request.response_status != 204 &&
        this->request.response_status != 304 &&
        this->request.response_trailers_size != 0U;
    {
        static const char *const weekdays[7] = {
            "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"
        };
        static const char *const months[12] = {
            "Jan", "Feb", "Mar", "Apr", "May", "Jun",
            "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"
        };
        time_t now = time(NULL);
        struct tm utc;
        int length;
        if (now == (time_t)-1 ||
            gmtime_r(&now, &utc) == NULL ||
            utc.tm_wday < 0 || utc.tm_wday >= 7 ||
            utc.tm_mon < 0 || utc.tm_mon >= 12)
            return -1;
        length = snprintf(
            date, sizeof(date), "%s, %02d %s %04d %02d:%02d:%02d GMT",
            weekdays[utc.tm_wday], utc.tm_mday, months[utc.tm_mon],
            utc.tm_year + 1900, utc.tm_hour, utc.tm_min, utc.tm_sec);
        if (length < 0 || (size_t)length >= sizeof(date))
            return -1;
    }
    if (this->request.response_headers_size > SIZE_MAX - 512U)
        return -1;
    header_capacity = 512U + this->request.response_headers_size;
    if (!chunked && this->request.response_file == NULL &&
        strcmp(this->request.method, "HEAD") != 0 &&
        this->request.response_body_size <=
            CONFIG_PKGTOOL_HTTP_SERVER_RESPONSE_COALESCE_CAPACITY)
        coalesced_body_size = this->request.response_body_size;
    if (coalesced_body_size > SIZE_MAX - header_capacity)
        return -1;
    header = (char *)malloc(header_capacity + coalesced_body_size);
    if (header == NULL)
        return -1;
    if (chunked) {
        header_length = snprintf(
            header, header_capacity,
            "%s %d %s\r\n"
            "Content-Type: %s\r\n"
            "Transfer-Encoding: chunked\r\n"
            "Date: %s\r\n"
            "Connection: %s\r\n"
            "X-Request-Id: %s\r\n"
            "%s"
            "\r\n",
            version, this->request.response_status, reason,
            this->request.response_content_type, date, connection,
            this->request.request_id,
            this->request.response_headers == NULL
                ? "" : this->request.response_headers);
    } else {
        header_length = snprintf(
            header, header_capacity,
            "%s %d %s\r\n"
            "Content-Type: %s\r\n"
            "Content-Length: %llu\r\n"
            "Date: %s\r\n"
            "Connection: %s\r\n"
            "X-Request-Id: %s\r\n"
            "%s"
            "\r\n",
            version, this->request.response_status, reason,
            this->request.response_content_type,
            (unsigned long long)content_length, date, connection,
            this->request.request_id,
            this->request.response_headers == NULL
                ? "" : this->request.response_headers);
    }
    if (header_length < 0 || (size_t)header_length >= header_capacity) {
        free(header);
        return -1;
    }
    if (coalesced_body_size != 0U) {
        memcpy(
            header + header_length,
            this->request.response_body, coalesced_body_size);
        body_coalesced = 1;
    }
    if (http_exchange_write(
            this,
            header, (size_t)header_length + coalesced_body_size) != 0) {
        free(header);
        return -1;
    }
    free(header);
    if (!body_coalesced && strcmp(this->request.method, "HEAD") != 0) {
        if (this->request.response_file != NULL) {
            unsigned char buffer[CONFIG_PKGTOOL_HTTP_SERVER_TLS_IO_CAPACITY];
            uint64_t offset = this->request.response_file_offset;
            uint64_t end = this->request.response_file_offset +
                this->request.response_file_size;
            while (offset < end) {
                size_t request_size = sizeof(buffer);
                size_t read_count = 0U;
                if ((uint64_t)request_size > end - offset)
                    request_size = (size_t)(
                        end - offset);
                if (http_file_read(
                        this->request.response_file, offset, buffer, request_size,
                        &read_count) != 0 ||
                    read_count != request_size)
                    return -1;
                if (chunked) {
                    char chunk_size[32];
                    int length = snprintf(
                        chunk_size, sizeof(chunk_size), "%zx\r\n",
                        read_count);
                    if (length <= 0 ||
                        (size_t)length >= sizeof(chunk_size) ||
                        http_exchange_write(
                            this, chunk_size, (size_t)length) != 0 ||
                        http_exchange_write(
                            this, buffer, read_count) != 0 ||
                        http_exchange_write(this, "\r\n", 2U) != 0)
                        return -1;
                } else if (http_exchange_write(
                               this, buffer, read_count) != 0) {
                    return -1;
                }
                offset += (uint64_t)read_count;
            }
        } else if (this->request.response_body_size != 0U) {
            if (chunked) {
                char chunk_size[32];
                int length = snprintf(
                    chunk_size, sizeof(chunk_size), "%zx\r\n",
                    this->request.response_body_size);
                if (length <= 0 ||
                    (size_t)length >= sizeof(chunk_size) ||
                    http_exchange_write(
                        this, chunk_size, (size_t)length) != 0 ||
                    http_exchange_write(
                        this, this->request.response_body,
                        this->request.response_body_size) != 0 ||
                    http_exchange_write(this, "\r\n", 2U) != 0)
                    return -1;
            } else if (http_exchange_write(
                           this, this->request.response_body,
                           this->request.response_body_size) != 0) {
                return -1;
            }
        }
        if (chunked) {
            if (http_exchange_write(this, "0\r\n", 3U) != 0 ||
                (this->request.response_trailers_size != 0U &&
                 http_exchange_write(
                     this, this->request.response_trailers,
                     this->request.response_trailers_size) != 0) ||
                http_exchange_write(this, "\r\n", 2U) != 0)
                return -1;
        }
    }
    this->request.responded = true;
    (void)http_exchange_set_state(this, HTTP_EXCHANGE_RESPONDED);
    return 0;
}

/**
 * @brief Releases connection response storage.
 *
 * @param this Connection handle; must not be NULL.
 *
 * @return Always returns 0.
 *
 * @note Does not close or free the HTTP connection object.
 */
static inline int http_exchange_release(struct http_exchange *this) {
    int result = 0;
    if (this == NULL) {
        return -1;
    }
    (void)http_exchange_finish_deferred_response(this);
    if (this->structured_request_initialized) {
        if (pkgtool_http_message_request_release(
                &this->structured_request) != 0)
            result = -1;
        this->structured_request_initialized = false;
    }
    if (http_request_context_release(&this->request) != 0)
        result = -1;
    if (this->session != NULL &&
        http_session_get_active_exchange(this->session) == this)
        (void)http_session_set_active_exchange(this->session, NULL);
    this->session = NULL;
    this->network_connection = NULL;
    (void)http_exchange_set_state(this, HTTP_EXCHANGE_CLOSED);
    return result;
}

/**
 * @brief Retains one exchange for an asynchronous handler.
 *
 * @param this Exchange.
 * @return Retained exchange, or NULL.
 */
static inline struct http_exchange *http_exchange_retain(
    struct http_exchange *this) {
    if (this == NULL)
        return NULL;
    (void)atomic_fetch_add(&this->reference_count, 1U);
    return this;
}

/**
 * @brief Releases one exchange reference and frees on zero.
 *
 * @param this Exchange.
 * @return 0 on success; -1 for invalid input.
 */
static inline int http_exchange_unretain(struct http_exchange *this) {
    size_t previous;
    int result;
    if (this == NULL)
        return -1;
    previous = atomic_fetch_sub(&this->reference_count, 1U);
    if (previous != 1U)
        return 0;
    result = http_exchange_release(this);
    free(this);
    return result;
}

/**
 * @brief Marks whether a business handler currently owns this exchange.
 *
 * @param this Exchange.
 * @param value Non-zero while asynchronous handler work is active.
 * @return 0 on success; -1 for invalid input.
 */
static inline int http_exchange_set_handler_active(
    struct http_exchange *this, int value) {
    if (this == NULL)
        return -1;
    atomic_store(&this->handler_active, value != 0);
    return 0;
}

/**
 * @brief Reads handler ownership flag.
 *
 * @param this Exchange.
 * @return Non-zero while asynchronous handler work is active.
 */
static inline int http_exchange_get_handler_active(
    struct http_exchange *this) {
    return this != NULL && atomic_load(&this->handler_active);
}

/**
 * @brief Marks asynchronous handler resources as fully cleaned.
 *
 * @param this Exchange.
 * @param value Completion flag.
 * @return 0 on success; -1 for NULL input.
 */
static inline int http_exchange_set_handler_cleanup_complete(
    struct http_exchange *this, int value) {
    if (this == NULL)
        return -1;
    atomic_store(&this->handler_cleanup_complete, value != 0);
    return 0;
}

/**
 * @brief Reads the asynchronous handler cleanup-complete flag.
 *
 * @param this Exchange.
 * @return Non-zero after request files and deferred callbacks are resolved.
 */
static inline int http_exchange_get_handler_cleanup_complete(
    struct http_exchange *this) {
    return this != NULL && atomic_load(&this->handler_cleanup_complete);
}

/**
 * @brief Claims responsibility for completing one handler request.
 *
 * @param this Exchange.
 * @return 1 when claimed by this caller; 0 when already claimed.
 */
static inline int http_exchange_claim_handler_completion(
    struct http_exchange *this) {
    bool expected = false;
    return this != NULL && atomic_compare_exchange_strong(
        &this->completion_claimed, &expected, true);
}

/**
 * @brief Reads whether handler completion has already been claimed.
 *
 * @param this Exchange.
 * @return Non-zero after a worker or timeout owner claims completion.
 */
static inline int http_exchange_get_completion_claimed(
    struct http_exchange *this) {
    return this != NULL && atomic_load(&this->completion_claimed);
}

/**
 * @brief Freezes the pending response against late handler writes.
 *
 * @param this Exchange.
 * @return 0 on success; -1 for NULL input.
 */
static inline int http_exchange_freeze_response(
    struct http_exchange *this) {
    if (this == NULL)
        return -1;
    atomic_store(&this->response_frozen, true);
    return 0;
}

/**
 * @brief Reads whether the pending response is frozen.
 *
 * @param this Exchange.
 * @return Non-zero after timeout or final response ownership.
 */
static inline int http_exchange_get_response_frozen(
    struct http_exchange *this) {
    return this != NULL && atomic_load(&this->response_frozen);
}

/**
 * @brief Marks one exchange detached from its live session.
 *
 * @param this Exchange.
 * @param value Detached flag.
 * @return 0 on success; -1 for invalid input.
 */
static inline int http_exchange_set_detached(
    struct http_exchange *this, int value) {
    if (this == NULL)
        return -1;
    atomic_store(&this->detached, value != 0);
    return 0;
}

/**
 * @brief Reads detached flag.
 *
 * @param this Exchange.
 * @return Non-zero when detached.
 */
static inline int http_exchange_get_detached(struct http_exchange *this) {
    return this != NULL && atomic_load(&this->detached);
}

/**
 * @brief Marks one HTTP/2 CONNECT exchange as an extended protocol tunnel.
 *
 * @param this Exchange.
 * @param protocol Validated `:protocol` token.
 * @return 0 on success; -1 for invalid input.
 */
static inline int http_exchange_set_extended_connect(
    struct http_exchange *this, const char *protocol) {
    size_t length;
    if (this == NULL || protocol == NULL)
        return -1;
    length = strlen(protocol);
    if (length == 0U || length >= sizeof(this->connect_protocol))
        return -1;
    memcpy(this->connect_protocol, protocol, length + 1U);
    this->extended_connect = true;
    return 0;
}

/** @brief Reads the extended CONNECT protocol. @param this Exchange. @return Protocol. */
static inline const char *http_exchange_get_connect_protocol(
    struct http_exchange *this) {
    return this == NULL ? "" : this->connect_protocol;
}

/** @brief Reads extended CONNECT flag. @param this Exchange. @return Flag. */
static inline int http_exchange_get_extended_connect(
    struct http_exchange *this) {
    return this != NULL && this->extended_connect;
}

/** @brief Marks extended CONNECT accepted. @param this Exchange. @return 0/-1. */
static inline int http_exchange_set_extended_connect_accepted(
    struct http_exchange *this, int value) {
    if (this == NULL)
        return -1;
    this->extended_connect_accepted = value != 0;
    return 0;
}

/** @brief Reads extended CONNECT accepted flag. @param this Exchange. @return Flag. */
static inline int http_exchange_get_extended_connect_accepted(
    struct http_exchange *this) {
    return this != NULL && this->extended_connect_accepted;
}

/**
 * @brief Marks whether the extended CONNECT response side was closed.
 *
 * @param this Exchange.
 * @param value Non-zero after END_STREAM was accepted or queued.
 * @return 0 on success; -1 for invalid input.
 */
static inline int http_exchange_set_extended_connect_send_closed(
    struct http_exchange *this, int value) {
    if (this == NULL)
        return -1;
    this->extended_connect_send_closed = value != 0;
    return 0;
}

/**
 * @brief Reports whether the extended CONNECT response side was closed.
 *
 * @param this Exchange.
 * @return Non-zero after END_STREAM was accepted or queued.
 */
static inline int http_exchange_get_extended_connect_send_closed(
    struct http_exchange *this) {
    return this != NULL && this->extended_connect_send_closed;
}

/**
 * @brief Requests one resource for server push after the parent response.
 *
 * @param this HTTP/2 request exchange.
 * @param path Absolute path beginning with '/'.
 * @return 0 on success; -1 for NULL, relative or oversized input.
 *
 * @note The exchange stores one bounded path. A second request replaces the
 *       previous path; the current public policy supports one push per parent.
 */
static inline int http_exchange_request_push(
    struct http_exchange *this, const char *path) {
    size_t length;
    if (this == NULL || path == NULL || path[0] != '/')
        return -1;
    length = strlen(path);
    if (length >= sizeof(this->push_path))
        return -1;
    memcpy(this->push_path, path, length + 1U);
    this->push_requested = true;
    return 0;
}

/**
 * @brief Reads the copied server-push path.
 *
 * @param this Exchange.
 * @return Borrowed path, or an empty string for NULL/invalid input.
 */
static inline const char *http_exchange_get_push_path(
    struct http_exchange *this) {
    return this == NULL ? "" : this->push_path;
}

/**
 * @brief Reports whether the parent requested a server push.
 *
 * @param this Exchange.
 * @return Non-zero when a copied path is pending; zero otherwise.
 */
static inline int http_exchange_get_push_requested(
    struct http_exchange *this) {
    return this != NULL && this->push_requested;
}

#endif
