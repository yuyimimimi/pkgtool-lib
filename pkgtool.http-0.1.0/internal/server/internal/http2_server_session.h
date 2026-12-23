/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http2_server_session.h
 * @brief Defines one HTTP/2 request adapter over a shared transport session.
 * @note It owns connection/HPACK state, borrows server-owned exchanges and
 *       delegates route dispatch plus exchange cleanup through injected callbacks.
 */
#ifndef HTTP2_SERVER_SESSION_H
#define HTTP2_SERVER_SESSION_H

#include <ctype.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "../config/pkgtool_http_server_config.h"
#include "http_exchange.h"
#include "http_session.h"
#include "http2_connection.h"
#include "http2_response_sink.h"

struct http_server;
struct http2_server_session;

/**
 * @brief Allocates, initializes and indexes one HTTP/2 stream exchange.
 *
 * @param context Injected server context.
 * @param server Server.
 * @param session Transport session.
 * @param stream_id HTTP/2 stream id.
 * @param method Validated :method.
 * @param target Validated :path.
 * @param exchange Output exchange.
 * @return 0 on success; -1 on invalid/capacity/allocation failure.
 */
typedef int (*http2_server_exchange_acquire_callback)(
    void *context, struct http_server *server, struct http_session *session,
    uint32_t stream_id, const char *method, const char *target,
    struct http_exchange **exchange);

/**
 * @brief Dispatches one complete structured HTTP/2 request.
 *
 * @param context Injected server context.
 * @param server Server.
 * @param session Transport session.
 * @param exchange Complete stream exchange.
 * @return 0 on success; -1 when dispatch/finalization transport setup failed.
 */
typedef int (*http2_server_exchange_dispatch_callback)(
    void *context, struct http_server *server, struct http_session *session,
    struct http_exchange *exchange);

/**
 * @brief Prepares storage for an HTTP/2 request body before DATA arrives.
 *
 * @param context Injected server context.
 * @param server Server.
 * @param session Transport session.
 * @param exchange Exchange with complete headers.
 * @return 0 for normal storage, 1 for an already-formed rejection response,
 *         -1 for invalid body metadata.
 */
typedef int (*http2_server_exchange_body_begin_callback)(
    void *context, struct http_server *server, struct http_session *session,
    struct http_exchange *exchange);

/**
 * @brief Completes or aborts one stream exchange after response transmission.
 *
 * @param context Injected server context.
 * @param server Server.
 * @param session Transport session.
 * @param exchange Exchange.
 * @param send_ok Non-zero when response transmission completed.
 * @return 0 on success; -1 when cleanup fails.
 */
typedef int (*http2_server_exchange_complete_callback)(
    void *context, struct http_server *server, struct http_session *session,
    struct http_exchange *exchange, int send_ok);

/**
 * @brief Delivers one extended CONNECT DATA or close event.
 */
typedef int (*http2_server_extended_data_callback)(
    void *context, struct http_server *server, struct http_session *session,
    struct http_exchange *exchange, const void *data, size_t size,
    int end_stream);

struct http2_server_session {
    struct http_server *server;
    struct http_session *session;
    struct http2_connection connection;
    struct http2_response_sink response_sink;
    http2_server_exchange_acquire_callback acquire_exchange;
    http2_server_exchange_dispatch_callback dispatch_exchange;
    http2_server_exchange_body_begin_callback begin_body;
    http2_server_exchange_complete_callback complete_exchange;
    http2_server_extended_data_callback extended_data;
    void *callback_context;
    struct http_exchange *exchange[
        CONFIG_PKGTOOL_HTTP_SERVER_HTTP2_MAX_CONCURRENT_STREAMS];
    struct http_exchange *ready[
        CONFIG_PKGTOOL_HTTP_SERVER_HTTP2_MAX_CONCURRENT_STREAMS];
    char method[16];
    char path[CONFIG_PKGTOOL_HTTP_SERVER_PATH_CAPACITY];
    char scheme[16];
    char protocol[CONFIG_PKGTOOL_HTTP_SERVER_EXTENDED_PROTOCOL_CAPACITY];
    char authority[CONFIG_PKGTOOL_HTTP_SERVER_BIND_ADDRESS_CAPACITY];
    uint32_t active_stream_id;
    uint32_t cached_exchange_stream_id;
    size_t ready_count;
    size_t cached_exchange_index;
    bool method_seen;
    bool path_seen;
    bool scheme_seen;
    bool protocol_seen;
    bool authority_seen;
    bool regular_headers_seen;
    bool active_trailers;
    bool connection_started;
    bool initialized;
};

static inline enum http2_response_sink_result
http2_server_session_send_response(
    struct http2_server_session *this, struct http_exchange *exchange);

/**
 * @brief Writes serialized HTTP/2 bytes through TLS or plain transport.
 *
 * @param context HTTP/2 server session.
 * @param connection Connection core.
 * @param data Bytes.
 * @param size Byte count.
 * @return 0 on success; -1 on transport failure.
 */
static inline int http2_server_session_sink_callback(
    void *context, struct http2_connection *connection,
    const void *data, size_t size) {
    struct http2_server_session *this = context;
    struct http_tls_session *tls_session;
    struct connection_record *network_connection;
    (void)connection;
    if (this == NULL || this->session == NULL ||
        (data == NULL && size != 0U))
        return -1;
    network_connection =
        http_session_get_network_connection(this->session);
    tls_session = http_session_get_tls_session(this->session);
    if (network_connection == NULL)
        return -1;
    if (tls_session != NULL)
        return http_tls_session_write(
            tls_session, network_connection, data, size);
    return pkgtool_network_TCP_send(
        network_connection, data, size, NULL);
}

/**
 * @brief Finds one active stream exchange.
 *
 * @param this Session.
 * @param stream_id Stream id.
 * @return Exchange or NULL.
 */
static inline struct http_exchange *http2_server_session_find_exchange(
    struct http2_server_session *this, uint32_t stream_id) {
    size_t index;
    if (this == NULL || stream_id == 0U)
        return NULL;
    if (this->cached_exchange_stream_id == stream_id &&
        this->cached_exchange_index <
            CONFIG_PKGTOOL_HTTP_SERVER_HTTP2_MAX_CONCURRENT_STREAMS &&
        this->exchange[this->cached_exchange_index] != NULL &&
        http_exchange_get_stream_id(
            this->exchange[this->cached_exchange_index]) == stream_id)
        return this->exchange[this->cached_exchange_index];
    for (index = 0U;
         index < CONFIG_PKGTOOL_HTTP_SERVER_HTTP2_MAX_CONCURRENT_STREAMS;
         ++index) {
        if (this->exchange[index] != NULL &&
            http_exchange_get_stream_id(this->exchange[index]) == stream_id) {
            this->cached_exchange_stream_id = stream_id;
            this->cached_exchange_index = index;
            return this->exchange[index];
        }
    }
    return NULL;
}

/**
 * @brief Stores one exchange in the bounded stream index.
 *
 * @param this Session.
 * @param exchange Exchange.
 * @return 0 on success; -1 for duplicate/full input.
 */
static inline int http2_server_session_track_exchange(
    struct http2_server_session *this, struct http_exchange *exchange) {
    size_t index;
    uint32_t stream_id;
    if (this == NULL || exchange == NULL)
        return -1;
    stream_id = http_exchange_get_stream_id(exchange);
    if (stream_id == 0U ||
        http2_server_session_find_exchange(this, stream_id) != NULL)
        return -1;
    for (index = 0U;
         index < CONFIG_PKGTOOL_HTTP_SERVER_HTTP2_MAX_CONCURRENT_STREAMS;
         ++index) {
        if (this->exchange[index] == NULL) {
            this->exchange[index] = exchange;
            this->cached_exchange_stream_id = stream_id;
            this->cached_exchange_index = index;
            return 0;
        }
    }
    return -1;
}

/**
 * @brief Removes one exchange from the stream index.
 *
 * @param this Session.
 * @param exchange Exchange.
 * @return 0 on success; -1 when not found.
 */
static inline int http2_server_session_untrack_exchange(
    struct http2_server_session *this, struct http_exchange *exchange) {
    size_t index;
    if (this == NULL || exchange == NULL)
        return -1;
    for (index = 0U;
         index < CONFIG_PKGTOOL_HTTP_SERVER_HTTP2_MAX_CONCURRENT_STREAMS;
         ++index) {
        if (this->exchange[index] == exchange) {
            this->exchange[index] = NULL;
            if (this->cached_exchange_index == index) {
                this->cached_exchange_stream_id = 0U;
                this->cached_exchange_index = 0U;
            }
            return 0;
        }
    }
    return -1;
}

/**
 * @brief Removes one exchange from the ready FIFO.
 *
 * @param this Session.
 * @param exchange Exchange.
 * @return 0 when found; -1 otherwise.
 */
static inline int http2_server_session_remove_ready(
    struct http2_server_session *this, struct http_exchange *exchange) {
    size_t index;
    if (this == NULL || exchange == NULL)
        return -1;
    for (index = 0U; index < this->ready_count; ++index) {
        if (this->ready[index] == exchange) {
            if (index + 1U < this->ready_count)
                memmove(
                    &this->ready[index], &this->ready[index + 1U],
                    (this->ready_count - index - 1U) *
                        sizeof(this->ready[0]));
            this->ready_count -= 1U;
            this->ready[this->ready_count] = NULL;
            return 0;
        }
    }
    return -1;
}

/**
 * @brief Resets state for one new request header block.
 *
 * @param this Session.
 * @param stream_id New stream id.
 * @return Always returns 0.
 */
static inline int http2_server_session_begin_header_block(
    struct http2_server_session *this, uint32_t stream_id) {
    if (this == NULL)
        return -1;
    this->active_stream_id = stream_id;
    memset(this->method, 0, sizeof(this->method));
    memset(this->path, 0, sizeof(this->path));
    memset(this->scheme, 0, sizeof(this->scheme));
    memset(this->protocol, 0, sizeof(this->protocol));
    memset(this->authority, 0, sizeof(this->authority));
    this->method_seen = false;
    this->path_seen = false;
    this->scheme_seen = false;
    this->protocol_seen = false;
    this->authority_seen = false;
    this->regular_headers_seen = false;
    this->active_trailers = false;
    return 0;
}

/**
 * @brief Copies one bounded text value.
 *
 * @param this Session.
 * @param output Output buffer.
 * @param capacity Output capacity.
 * @param value Source bytes.
 * @param length Source length.
 * @return 0 on success; -1 for invalid/oversized input.
 */
static inline int http2_server_session_copy_text(
    struct http2_server_session *this, char *output, size_t capacity,
    const char *value, size_t length) {
    (void)this;
    if (output == NULL || capacity == 0U ||
        (value == NULL && length != 0U) || length >= capacity)
        return -1;
    if (length != 0U)
        memcpy(output, value, length);
    output[length] = '\0';
    return 0;
}

/**
 * @brief Tests one HTTP/2 field name for required lowercase syntax.
 *
 * @param this Session used for object-style call.
 * @param name Name bytes.
 * @param length Name length.
 * @param pseudo Output pseudo-header flag.
 * @return 0 on success; -1 for invalid syntax.
 */
static inline int http2_server_session_validate_field_name(
    struct http2_server_session *this, const char *name,
    size_t length, int *pseudo) {
    size_t index;
    (void)this;
    if (name == NULL || length == 0U || pseudo == NULL)
        return -1;
    *pseudo = name[0] == ':';
    for (index = *pseudo ? 1U : 0U; index < length; ++index) {
        unsigned char byte = (unsigned char)name[index];
        if (byte < 0x21U || byte > 0x7eU ||
            (byte >= 'A' && byte <= 'Z'))
            return -1;
    }
    return 0;
}

/**
 * @brief Tests whether a regular field is forbidden in HTTP/2.
 *
 * @param this Session.
 * @param name Name bytes.
 * @param length Name length.
 * @param value Value bytes.
 * @param value_length Value length.
 * @return 1 allowed, 0 forbidden, -1 invalid input.
 */
static inline int http2_server_session_regular_header_allowed(
    struct http2_server_session *this, const char *name, size_t length,
    const char *value, size_t value_length) {
    (void)this;
    if (name == NULL || value == NULL)
        return -1;
    if ((length == sizeof("connection") - 1U &&
         memcmp(name, "connection", length) == 0) ||
        (length == sizeof("proxy-connection") - 1U &&
         memcmp(name, "proxy-connection", length) == 0) ||
        (length == sizeof("keep-alive") - 1U &&
         memcmp(name, "keep-alive", length) == 0) ||
        (length == sizeof("transfer-encoding") - 1U &&
         memcmp(name, "transfer-encoding", length) == 0) ||
        (length == sizeof("upgrade") - 1U &&
         memcmp(name, "upgrade", length) == 0))
        return 0;
    if (length == sizeof("te") - 1U &&
        memcmp(name, "te", length) == 0)
        return value_length == sizeof("trailers") - 1U &&
            memcmp(value, "trailers", value_length) == 0;
    return 1;
}

/**
 * @brief Acquires and initializes the current stream exchange.
 *
 * @param this Session.
 * @return Exchange or NULL.
 */
static inline struct http_exchange *http2_server_session_prepare_exchange(
    struct http2_server_session *this) {
    struct http_exchange *existing;
    struct http_exchange *exchange = NULL;
    if (this == NULL || this->active_stream_id == 0U ||
        !this->method_seen || !this->path_seen || !this->scheme_seen)
        return NULL;
    existing = http2_server_session_find_exchange(
        this, this->active_stream_id);
    if (existing != NULL)
        return existing;
    if (this->acquire_exchange(
            this->callback_context, this->server, this->session,
            this->active_stream_id, this->method, this->path,
            &exchange) != 0 ||
        exchange == NULL ||
        http2_server_session_track_exchange(this, exchange) != 0)
        return NULL;
    if (this->authority_seen &&
        this->authority[0] != '\0' &&
        http_exchange_append_h2_header(
            exchange, "host", 4U, this->authority,
            strlen(this->authority)) != 0)
        return NULL;
    if (this->protocol_seen &&
        http_exchange_set_extended_connect(
            exchange, this->protocol) != 0)
        return NULL;
    return exchange;
}

/**
 * @brief Receives one decoded request header field from HPACK.
 *
 * @param context HTTP/2 server session.
 * @param name Header name.
 * @param name_length Name length.
 * @param value Header value.
 * @param value_length Value length.
 * @param sensitive Never-indexed flag.
 * @return 0 on success; -1 for malformed HTTP/2 request fields.
 */
static inline int http2_server_session_header_callback(
    void *context, const char *name, size_t name_length,
    const char *value, size_t value_length, int sensitive) {
    struct http2_server_session *this = context;
    struct http_exchange *exchange;
    struct http_exchange *existing;
    uint32_t stream_id;
    int pseudo;
    (void)sensitive;
    if (this == NULL)
        return -1;
    stream_id = http2_connection_get_current_header_stream_id(
        &this->connection);
    if (stream_id == 0U)
        return -1;
    if (this->active_stream_id != stream_id) {
        existing = http2_server_session_find_exchange(this, stream_id);
        if (http2_server_session_begin_header_block(
                this, stream_id) != 0)
            return -1;
        this->active_trailers = existing != NULL;
    }
    if (http2_server_session_validate_field_name(
            this, name, name_length, &pseudo) != 0)
        return -1;
    if (pseudo) {
        if (this->active_trailers)
            return -1;
        if (this->regular_headers_seen)
            return -1;
        if (name_length == sizeof(":method") - 1U &&
            memcmp(name, ":method", name_length) == 0) {
            if (this->method_seen ||
                http2_server_session_copy_text(
                    this, this->method, sizeof(this->method),
                    value, value_length) != 0)
                return -1;
            this->method_seen = true;
        } else if (name_length == sizeof(":path") - 1U &&
                   memcmp(name, ":path", name_length) == 0) {
            if (this->path_seen || value_length == 0U || value[0] != '/' ||
                memchr(value, '#', value_length) != NULL ||
                http2_server_session_copy_text(
                    this, this->path, sizeof(this->path),
                    value, value_length) != 0)
                return -1;
            this->path_seen = true;
        } else if (name_length == sizeof(":scheme") - 1U &&
                   memcmp(name, ":scheme", name_length) == 0) {
            if (this->scheme_seen ||
                http2_server_session_copy_text(
                    this, this->scheme, sizeof(this->scheme),
                    value, value_length) != 0)
                return -1;
            if (!((value_length == 4U &&
                   memcmp(value, "http", 4U) == 0) ||
                  (value_length == 5U &&
                   memcmp(value, "https", 5U) == 0)))
                return -1;
            this->scheme_seen = true;
        } else if (name_length == sizeof(":protocol") - 1U &&
                   memcmp(name, ":protocol", name_length) == 0) {
            if (this->protocol_seen || value_length == 0U ||
                http2_server_session_copy_text(
                    this, this->protocol, sizeof(this->protocol),
                    value, value_length) != 0)
                return -1;
            this->protocol_seen = true;
        } else if (name_length == sizeof(":authority") - 1U &&
                   memcmp(name, ":authority", name_length) == 0) {
            if (this->authority_seen ||
                http2_server_session_copy_text(
                    this, this->authority, sizeof(this->authority),
                    value, value_length) != 0)
                return -1;
            this->authority_seen = true;
        } else {
            return -1;
        }
        return 0;
    }
    if (!http2_server_session_regular_header_allowed(
            this, name, name_length, value, value_length))
        return -1;
    if (this->active_trailers &&
        ((name_length == sizeof("content-length") - 1U &&
          memcmp(name, "content-length", name_length) == 0) ||
         (name_length == sizeof("host") - 1U &&
          memcmp(name, "host", name_length) == 0)))
        return -1;
    this->regular_headers_seen = true;
    if (this->active_trailers) {
        exchange = http2_server_session_find_exchange(this, stream_id);
        return exchange == NULL ? -1 :
            http_exchange_append_h2_header(
                exchange, name, name_length, value, value_length);
    }
    exchange = http2_server_session_prepare_exchange(this);
    if (exchange == NULL)
        return -1;
    return http_exchange_append_h2_header(
        exchange, name, name_length, value, value_length);
}

/**
 * @brief Validates declared Content-Length against received DATA.
 *
 * @param this Session.
 * @param exchange Exchange.
 * @return 0 on success; -1 on malformed/mismatched length.
 */
static inline int http2_server_session_validate_content_length(
    struct http2_server_session *this, struct http_exchange *exchange) {
    struct pkgtool_http_message_request *request;
    const struct pkgtool_http_message *message;
    const char *value;
    unsigned long long declared;
    char *end = NULL;
    size_t index;
    size_t content_length_count = 0U;
    (void)this;
    request = http_exchange_get_structured_request(exchange);
    if (request == NULL)
        return -1;
    message = pkgtool_http_message_request_get_const_message(request);
    for (index = 0U;
         index < pkgtool_http_message_get_header_count(message);
         ++index) {
        const char *name = pkgtool_http_message_get_header_name(
            message, index);
        if (name != NULL &&
            strcasecmp(name, "content-length") == 0)
            content_length_count += 1U;
    }
    if (content_length_count > 1U)
        return -1;
    value = pkgtool_http_message_request_header(
        request, "content-length");
    if (value == NULL || value[0] == '\0')
        return 0;
    declared = strtoull(value, &end, 10);
    if (end == value || *end != '\0' ||
        declared != (unsigned long long)
            http_exchange_get_body_received(exchange))
        return -1;
    return 0;
}

/**
 * @brief Completes request fields and queues one stream for dispatch.
 *
 * @param this Session.
 * @param exchange Exchange.
 * @return 0 on success; -1 on invalid request/dispatch failure.
 */
static inline int http2_server_session_dispatch(
    struct http2_server_session *this, struct http_exchange *exchange) {
    size_t index;
    if (this == NULL || exchange == NULL ||
        http_exchange_finish_h2_request(exchange) != 0 ||
        http2_server_session_validate_content_length(
            this, exchange) != 0)
        return -1;
    if (http_exchange_get_extended_connect(exchange))
        return this->dispatch_exchange(
            this->callback_context, this->server,
            this->session, exchange);
    for (index = 0U; index < this->ready_count; ++index) {
        if (this->ready[index] == exchange)
            return 0;
    }
    if (this->ready_count >=
        CONFIG_PKGTOOL_HTTP_SERVER_HTTP2_MAX_CONCURRENT_STREAMS)
        return -1;
    this->ready[this->ready_count++] = exchange;
    return 0;
}

/**
 * @brief Dispatches all complete exchanges in FIFO order after frame ingestion.
 *
 * @param this Session.
 * @return 0 on success; -1 when one route dispatch fails.
 */
static inline int http2_server_session_run_ready(
    struct http2_server_session *this) {
    if (this == NULL)
        return -1;
    while (this->ready_count != 0U) {
        struct http_exchange *exchange = this->ready[0];
        if (this->ready_count > 1U)
            memmove(
                &this->ready[0], &this->ready[1U],
                (this->ready_count - 1U) * sizeof(this->ready[0]));
        this->ready_count -= 1U;
        this->ready[this->ready_count] = NULL;
        if (http2_server_session_find_exchange(
                this, http_exchange_get_stream_id(exchange)) != exchange)
            continue;
        if (this->dispatch_exchange(
                this->callback_context, this->server,
                this->session, exchange) != 0)
            return -1;
    }
    return 0;
}

/**
 * @brief Sends one stream-local rejection without closing the session.
 *
 * @param this Session.
 * @param exchange Exchange.
 * @param status HTTP status.
 * @param body Response body.
 * @param body_size Body size.
 * @return 0 on success; -1 on sink failure.
 */
static inline int http2_server_session_reject(
    struct http2_server_session *this, struct http_exchange *exchange,
    int status, const char *body, size_t body_size) {
    enum http2_response_sink_result result;
    if (this == NULL || exchange == NULL)
        return -1;
    (void)http_exchange_set_request_complete(exchange, 1);
    if (http_exchange_set_response(
            exchange, status, "text/plain; charset=utf-8",
            body, body_size) != 0)
        return -1;
    result = http2_server_session_send_response(this, exchange);
    return result == HTTP2_RESPONSE_SINK_COMPLETE ? 0 : -1;
}

/**
 * @brief Completes one request header block.
 *
 * @param this Session.
 * @param frame HEADERS or final CONTINUATION frame.
 * @return 0 on success; -1 on validation/finalization failure.
 */
static inline int http2_server_session_finish_headers(
    struct http2_server_session *this, const struct http2_frame *frame) {
    struct http_exchange *exchange;
    uint32_t stream_id;
    enum http2_stream_state state;
    int body_result;
    if (this == NULL || frame == NULL)
        return -1;
    stream_id = http2_frame_get_stream_id(frame);
    if (stream_id == 0U || this->active_stream_id != stream_id)
        return -1;
    if (this->active_trailers) {
        exchange = http2_server_session_find_exchange(this, stream_id);
        state = http2_connection_get_stream_state(
            &this->connection, stream_id);
        if (exchange == NULL ||
            (state != HTTP2_STREAM_HALF_CLOSED_REMOTE &&
             state != HTTP2_STREAM_CLOSED))
            return -1;
        return http2_server_session_dispatch(this, exchange);
    }
    exchange = http2_server_session_prepare_exchange(this);
    if (exchange == NULL ||
        http_exchange_finish_h2_headers(exchange) != 0)
        return -1;
    if (strcmp(this->method, "CONNECT") == 0) {
        int result;
        if (!this->protocol_seen)
            return http2_server_session_reject(
                this, exchange, 400, "Bad Request", 11U);
        result = http2_server_session_dispatch(this, exchange);
        if (result != 0)
            return result;
        state = http2_connection_get_stream_state(
            &this->connection, stream_id);
        if (http_exchange_get_extended_connect_accepted(exchange) &&
            (state == HTTP2_STREAM_HALF_CLOSED_REMOTE ||
             state == HTTP2_STREAM_CLOSED))
            return this->extended_data(
                this->callback_context, this->server, this->session,
                exchange, NULL, 0U, 1);
        return 0;
    }
    if (this->protocol_seen)
        return http2_server_session_reject(
            this, exchange, 400, "Bad Request", 11U);
    state = http2_connection_get_stream_state(
        &this->connection, stream_id);
    if (state == HTTP2_STREAM_HALF_CLOSED_REMOTE ||
        state == HTTP2_STREAM_CLOSED)
        return http2_server_session_dispatch(this, exchange);
    body_result = this->begin_body(
        this->callback_context, this->server,
        this->session, exchange);
    if (body_result == 1)
        return http2_server_session_reject(
            this, exchange, 413, "Payload Too Large", 17U);
    return body_result == 0 ? 0 : -1;
}

/**
 * @brief Adapter from response sink completion to the injected server callback.
 *
 * @param context HTTP/2 server session.
 * @param sink Response sink.
 * @param exchange Exchange.
 * @param send_ok Success flag.
 * @return Server cleanup status.
 */
static inline int http2_server_session_response_complete_callback(
    void *context, struct http2_response_sink *sink,
    struct http_exchange *exchange, int send_ok) {
    struct http2_server_session *this = context;
    (void)sink;
    if (this == NULL || exchange == NULL)
        return -1;
    (void)http2_server_session_untrack_exchange(this, exchange);
    return this->complete_exchange(
        this->callback_context, this->server, this->session,
        exchange, send_ok);
}

/**
 * @brief Handles one validated HTTP/2 connection event.
 *
 * @param context HTTP/2 server session.
 * @param connection Connection core.
 * @param event Event kind.
 * @param frame Related frame.
 * @param data Event payload.
 * @param size Event payload size.
 * @return 0 on success; -1 on application-level failure.
 */
static inline int http2_server_session_event_callback(
    void *context, struct http2_connection *connection,
    enum http2_connection_event event, const struct http2_frame *frame,
    const unsigned char *data, size_t size) {
    struct http2_server_session *this = context;
    struct http_exchange *exchange;
    int body_result;
    uint32_t stream_id;
    enum http2_stream_state state;
    (void)connection;
    if (this == NULL || frame == NULL)
        return -1;
    stream_id = http2_frame_get_stream_id(frame);
    if (event == HTTP2_CONNECTION_EVENT_HEADERS) {
        if (http2_server_session_finish_headers(this, frame) != 0) {
            fprintf(
                stderr, "h2 finish_headers failed stream=%u method=%s path=%s\n",
                (unsigned int)stream_id, this->method, this->path);
            return -1;
        }
        this->active_stream_id = 0U;
        return 0;
    }
    if (event == HTTP2_CONNECTION_EVENT_DATA) {
        exchange = http2_server_session_find_exchange(this, stream_id);
        if (exchange == NULL)
            return -1;
        if (http_exchange_get_extended_connect(exchange) &&
            http_exchange_get_extended_connect_accepted(exchange)) {
            int end_stream =
                (http2_frame_get_flags(frame) &
                 HTTP2_FRAME_FLAG_END_STREAM) != 0U;
            if (http2_frame_get_length(frame) != 0U &&
                http2_connection_replenish_receive_window(
                    &this->connection, stream_id,
                    http2_frame_get_length(frame)) != 0)
                return -1;
            if (this->extended_data == NULL ||
                this->extended_data(
                    this->callback_context, this->server, this->session,
                    exchange, data, size, end_stream) != 0)
                return -1;
            return 0;
        }
        body_result = size == 0U ? 0 :
            http_exchange_append_h2_body(exchange, data, size);
        if (body_result < 0)
            return -1;
        if (http2_frame_get_length(frame) != 0U &&
            http2_connection_replenish_receive_window(
                &this->connection, stream_id,
                http2_frame_get_length(frame)) != 0)
            return -1;
        if (body_result > 0)
            return http2_server_session_reject(
                this, exchange, 413, "Payload Too Large", 17U);
        state = http2_connection_get_stream_state(
            &this->connection, stream_id);
        if (state == HTTP2_STREAM_HALF_CLOSED_REMOTE ||
            state == HTTP2_STREAM_CLOSED)
            return http2_server_session_dispatch(this, exchange);
        return 0;
    }
    if (event == HTTP2_CONNECTION_EVENT_WINDOW_UPDATE)
        return http2_response_sink_resume(
            &this->response_sink, stream_id);
    if (event == HTTP2_CONNECTION_EVENT_RST_STREAM) {
        exchange = http2_server_session_find_exchange(this, stream_id);
        if (exchange == NULL)
            return 0;
        if (http_exchange_get_request_control(exchange) != NULL)
            (void)http_request_control_cancel(
                http_exchange_get_request_control(exchange),
                HTTP_REQUEST_CANCEL_CLIENT_DISCONNECTED);
        (void)http2_server_session_remove_ready(this, exchange);
        if (http2_response_sink_abort(
                &this->response_sink, exchange) == 0)
            return 0;
        (void)http2_server_session_untrack_exchange(this, exchange);
        return this->complete_exchange(
            this->callback_context, this->server, this->session,
            exchange, 0);
    }
    return 0;
}

/**
 * @brief Initializes one HTTP/2 server session and sends initial SETTINGS.
 *
 * @param this Session object.
 * @param server Server.
 * @param session Transport session.
 * @param acquire Exchange acquisition callback.
 * @param dispatch Request dispatch callback.
 * @param begin_body Body storage preparation callback.
 * @param complete Exchange completion callback.
 * @param callback_context Callback context.
 * @return 0 on success; -1 on initialization/transport failure.
 */
static inline int http2_server_session_init(
    struct http2_server_session *this,
    struct http_server *server, struct http_session *session,
    http2_server_exchange_acquire_callback acquire,
    http2_server_exchange_dispatch_callback dispatch,
    http2_server_exchange_body_begin_callback begin_body,
    http2_server_exchange_complete_callback complete,
    http2_server_extended_data_callback extended_data,
    void *callback_context) {
    if (this == NULL || server == NULL || session == NULL ||
        acquire == NULL || dispatch == NULL || begin_body == NULL ||
        complete == NULL || extended_data == NULL)
        return -1;
    memset(this, 0, sizeof(*this));
    if (http2_connection_init(
            &this->connection, http2_server_session_sink_callback,
            this, http2_server_session_event_callback, this) != 0 ||
        http2_connection_enable_hpack_decoder(
            &this->connection,
            http2_server_session_header_callback, this) != 0)
        return -1;
    this->server = server;
    this->session = session;
    this->acquire_exchange = acquire;
    this->dispatch_exchange = dispatch;
    this->begin_body = begin_body;
    this->complete_exchange = complete;
    this->extended_data = extended_data;
    this->callback_context = callback_context;
    if (http2_response_sink_init(
            &this->response_sink, &this->connection, session,
            http2_server_session_response_complete_callback, this) != 0) {
        (void)http2_connection_release(&this->connection);
        return -1;
    }
    this->initialized = true;
    return 0;
}

/**
 * @brief Feeds decrypted HTTP/2 bytes into the connection core.
 *
 * @param this Session.
 * @param data Bytes.
 * @param size Byte count.
 * @return 0 on success; -1 on protocol/application failure.
 */
static inline int http2_server_session_feed(
    struct http2_server_session *this, const void *data, size_t size) {
    int result;
    if (this == NULL || !this->initialized)
        return -1;
    if (!this->connection_started) {
        if (http2_connection_start(&this->connection) != 0)
            return -1;
        this->connection_started = true;
    }
    result = http2_connection_feed(&this->connection, data, size);
    return result == 0 ?
        http2_server_session_run_ready(this) : -1;
}

/**
 * @brief Sends or resumes one pending exchange response.
 *
 * @param this Session.
 * @param exchange Exchange.
 * @return COMPLETE, BLOCKED or ERROR.
 */
static inline enum http2_response_sink_result
http2_server_session_send_response(
    struct http2_server_session *this, struct http_exchange *exchange) {
    return this == NULL || !this->initialized
        ? HTTP2_RESPONSE_SINK_ERROR :
        http2_response_sink_send_response(
            &this->response_sink, exchange);
}

/**
 * @brief Sends the initial response HEADERS for one extended CONNECT tunnel.
 *
 * @param this Initialized HTTP/2 server session.
 * @param exchange Accepted CONNECT exchange.
 * @return 0 when HEADERS are sent; -1 for invalid state or transport failure.
 */
static inline int http2_server_session_start_extended_connect(
    struct http2_server_session *this, struct http_exchange *exchange) {
    return this == NULL || !this->initialized ? -1 :
        http2_response_sink_start_extended_connect(
            &this->response_sink, exchange);
}

/**
 * @brief Sends or queues one extended CONNECT DATA block.
 *
 * @param this Initialized HTTP/2 server session.
 * @param exchange Accepted extended CONNECT exchange.
 * @param data Borrowed DATA bytes; NULL is valid only with size zero.
 * @param size Byte count.
 * @param end_stream Non-zero to close the response side after this block.
 * @return 0 accepted/sent, 1 flow-control blocked, -1 invalid state or failure.
 */
static inline int http2_server_session_send_extended_data(
    struct http2_server_session *this, struct http_exchange *exchange,
    const void *data, size_t size, int end_stream) {
    return this == NULL || !this->initialized ? -1 :
        http2_response_sink_send_extended_data(
            &this->response_sink, exchange, data, size, end_stream);
}

/**
 * @brief Sends one PUSH_PROMISE for a promised even stream.
 *
 * @param this Initialized HTTP/2 server session.
 * @param parent Parent request exchange.
 * @param promised Synthetic GET exchange with an even stream id.
 * @return 0 on successful frame output; -1 for invalid state, disabled push,
 *         HPACK failure or transport failure.
 */
static inline int http2_server_session_send_push_promise(
    struct http2_server_session *this, struct http_exchange *parent,
    struct http_exchange *promised) {
    return this == NULL || !this->initialized ? -1 :
        http2_response_sink_send_push_promise(
            &this->response_sink, parent, promised);
}

/**
 * @brief Tracks one synthetic promised exchange in the session stream index.
 *
 * @param this Initialized HTTP/2 server session.
 * @param exchange Promised exchange not already tracked.
 * @return 0 on success; -1 for duplicate, full, invalid or NULL input.
 */
static inline int http2_server_session_register_pushed_exchange(
    struct http2_server_session *this, struct http_exchange *exchange) {
    return this == NULL || !this->initialized ? -1 :
        http2_server_session_track_exchange(this, exchange);
}

/**
 * @brief Releases one HTTP/2 server session.
 *
 * @param this Session.
 * @return 0 on success; -1 for invalid input.
 */
static inline int http2_server_session_release(
    struct http2_server_session *this) {
    if (this == NULL)
        return -1;
    (void)http2_response_sink_release(&this->response_sink);
    (void)http2_connection_release(&this->connection);
    memset(this, 0, sizeof(*this));
    return 0;
}

#endif
