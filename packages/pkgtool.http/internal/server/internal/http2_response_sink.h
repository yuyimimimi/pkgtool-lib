/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http2_response_sink.h
 * @brief Defines one HTTP/2 response encoder with flow-control continuation.
 * @note The sink borrows exchanges, owns HPACK encode state and never runs handlers.
 */
#ifndef HTTP2_RESPONSE_SINK_H
#define HTTP2_RESPONSE_SINK_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <time.h>

#include "../config/pkgtool_http_server_config.h"
#include "http_exchange.h"
#include "http_session.h"
#include "http2_connection.h"
#include "http2_hpack_encoder.h"

struct http_server;
struct http2_response_sink;

enum http2_response_sink_result {
    HTTP2_RESPONSE_SINK_ERROR = -1,
    HTTP2_RESPONSE_SINK_COMPLETE = 0,
    HTTP2_RESPONSE_SINK_BLOCKED = 1
};

/**
 * @brief Reports one fully transmitted or aborted HTTP/2 exchange.
 *
 * @param context Injected completion context.
 * @param sink Response sink.
 * @param exchange Exchange that must no longer be used.
 * @param send_ok Non-zero when HEADERS/DATA were fully transmitted.
 * @return 0 on success; -1 when server cleanup fails.
 */
typedef int (*http2_response_complete_callback)(
    void *context, struct http2_response_sink *sink,
    struct http_exchange *exchange, int send_ok);

struct http2_response_sink {
    struct http2_connection *connection;
    struct http_session *session;
    struct http2_hpack_encoder encoder;
    http2_response_complete_callback complete;
    void *complete_context;
    struct http_exchange *exchange[
        CONFIG_PKGTOOL_HTTP_SERVER_HTTP2_MAX_CONCURRENT_STREAMS];
    uint32_t stream_id[
        CONFIG_PKGTOOL_HTTP_SERVER_HTTP2_MAX_CONCURRENT_STREAMS];
    uint64_t body_offset[
        CONFIG_PKGTOOL_HTTP_SERVER_HTTP2_MAX_CONCURRENT_STREAMS];
    unsigned char *stream_data[
        CONFIG_PKGTOOL_HTTP_SERVER_HTTP2_MAX_CONCURRENT_STREAMS];
    size_t stream_size[
        CONFIG_PKGTOOL_HTTP_SERVER_HTTP2_MAX_CONCURRENT_STREAMS];
    size_t stream_offset[
        CONFIG_PKGTOOL_HTTP_SERVER_HTTP2_MAX_CONCURRENT_STREAMS];
    unsigned char header_block[
        CONFIG_PKGTOOL_HTTP_SERVER_HTTP2_MAX_HEADER_BLOCK_SIZE];
    unsigned char read_buffer[CONFIG_PKGTOOL_HTTP_SERVER_TLS_IO_CAPACITY];
    size_t header_block_size;
    size_t cached_index;
    uint32_t cached_stream_id;
    bool headers_sent[
        CONFIG_PKGTOOL_HTTP_SERVER_HTTP2_MAX_CONCURRENT_STREAMS];
    bool blocked[
        CONFIG_PKGTOOL_HTTP_SERVER_HTTP2_MAX_CONCURRENT_STREAMS];
    bool streaming[
        CONFIG_PKGTOOL_HTTP_SERVER_HTTP2_MAX_CONCURRENT_STREAMS];
    bool stream_end_requested[
        CONFIG_PKGTOOL_HTTP_SERVER_HTTP2_MAX_CONCURRENT_STREAMS];
    bool initialized;
};

/**
 * @brief Captures HPACK encoder bytes into the sink header block.
 *
 * @param context Response sink.
 * @param data Encoded bytes.
 * @param size Byte count.
 * @return 0 on success; -1 on overflow.
 */
static inline int http2_response_sink_writer_callback(
    void *context, const void *data, size_t size) {
    struct http2_response_sink *sink = context;
    if (sink == NULL || (data == NULL && size != 0U) ||
        size > sizeof(sink->header_block) - sink->header_block_size)
        return -1;
    if (size != 0U)
        memcpy(sink->header_block + sink->header_block_size, data, size);
    sink->header_block_size += size;
    return 0;
}

/**
 * @brief Initializes one response sink on a started HTTP/2 connection.
 *
 * @param this Sink.
 * @param connection Started connection core.
 * @param session Transport session.
 * @param complete Completion callback.
 * @param complete_context Callback context.
 * @return 0 on success; -1 for invalid state/allocation.
 */
static inline int http2_response_sink_init(
    struct http2_response_sink *this,
    struct http2_connection *connection, struct http_session *session,
    http2_response_complete_callback complete, void *complete_context) {
    if (this == NULL || connection == NULL || session == NULL ||
        complete == NULL)
        return -1;
    memset(this, 0, sizeof(*this));
    if (http2_hpack_encoder_init(
            &this->encoder, http2_response_sink_writer_callback,
            this, CONFIG_PKGTOOL_HTTP_SERVER_HTTP2_DEFAULT_HEADER_TABLE_SIZE) !=
        0)
        return -1;
    this->connection = connection;
    this->session = session;
    this->complete = complete;
    this->complete_context = complete_context;
    this->initialized = true;
    return 0;
}

/**
 * @brief Releases one response sink and its outbound HPACK state.
 *
 * @param this Sink.
 * @return 0 on success; -1 for invalid input.
 */
static inline int http2_response_sink_release(
    struct http2_response_sink *this) {
    size_t index;
    if (this == NULL)
        return -1;
    for (index = 0U;
         index < CONFIG_PKGTOOL_HTTP_SERVER_HTTP2_MAX_CONCURRENT_STREAMS;
         ++index)
        free(this->stream_data[index]);
    (void)http2_hpack_encoder_release(&this->encoder);
    memset(this, 0, sizeof(*this));
    return 0;
}

/**
 * @brief Finds one response slot by stream id.
 *
 * @param this Sink.
 * @param stream_id Stream id.
 * @return Slot index or SIZE_MAX.
 */
static inline size_t http2_response_sink_find(
    struct http2_response_sink *this, uint32_t stream_id) {
    size_t index;
    if (this == NULL || stream_id == 0U)
        return SIZE_MAX;
    if (this->cached_stream_id == stream_id &&
        this->cached_index <
            CONFIG_PKGTOOL_HTTP_SERVER_HTTP2_MAX_CONCURRENT_STREAMS &&
        this->exchange[this->cached_index] != NULL &&
        this->stream_id[this->cached_index] == stream_id)
        return this->cached_index;
    for (index = 0U;
         index < CONFIG_PKGTOOL_HTTP_SERVER_HTTP2_MAX_CONCURRENT_STREAMS;
         ++index) {
        if (this->exchange[index] != NULL &&
            this->stream_id[index] == stream_id) {
            this->cached_stream_id = stream_id;
            this->cached_index = index;
            return index;
        }
    }
    return SIZE_MAX;
}

/**
 * @brief Acquires one response slot for an exchange.
 *
 * @param this Sink.
 * @param exchange Exchange with a pending response.
 * @return Slot index or SIZE_MAX.
 */
static inline size_t http2_response_sink_acquire(
    struct http2_response_sink *this, struct http_exchange *exchange) {
    uint32_t stream_id;
    size_t index;
    if (this == NULL || exchange == NULL ||
        http2_response_sink_find(
            this, http_exchange_get_stream_id(exchange)) != SIZE_MAX)
        return SIZE_MAX;
    stream_id = http_exchange_get_stream_id(exchange);
    if (stream_id == 0U)
        return SIZE_MAX;
    for (index = 0U;
         index < CONFIG_PKGTOOL_HTTP_SERVER_HTTP2_MAX_CONCURRENT_STREAMS;
         ++index) {
        if (this->exchange[index] == NULL) {
            this->exchange[index] = exchange;
            this->stream_id[index] = stream_id;
            this->cached_stream_id = stream_id;
            this->cached_index = index;
            this->body_offset[index] = 0U;
            this->stream_data[index] = NULL;
            this->stream_size[index] = 0U;
            this->stream_offset[index] = 0U;
            this->headers_sent[index] = false;
            this->blocked[index] = false;
            this->streaming[index] = false;
            this->stream_end_requested[index] = false;
            return index;
        }
    }
    return SIZE_MAX;
}

/**
 * @brief Clears one completed or aborted response slot.
 *
 * @param this Sink.
 * @param index Slot.
 * @return Cleared exchange or NULL.
 */
static inline struct http_exchange *http2_response_sink_clear(
    struct http2_response_sink *this, size_t index) {
    struct http_exchange *exchange;
    if (this == NULL ||
        index >= CONFIG_PKGTOOL_HTTP_SERVER_HTTP2_MAX_CONCURRENT_STREAMS)
        return NULL;
    exchange = this->exchange[index];
    free(this->stream_data[index]);
    this->exchange[index] = NULL;
    this->stream_id[index] = 0U;
    this->body_offset[index] = 0U;
    this->stream_data[index] = NULL;
    this->stream_size[index] = 0U;
    this->stream_offset[index] = 0U;
    this->headers_sent[index] = false;
    this->blocked[index] = false;
    this->streaming[index] = false;
    this->stream_end_requested[index] = false;
    if (this->cached_index == index) {
        this->cached_stream_id = 0U;
        this->cached_index = 0U;
    }
    return exchange;
}

/**
 * @brief Formats the current HTTP Date value.
 *
 * @param this Sink used for object-style call.
 * @param output Destination.
 * @param capacity Destination capacity.
 * @return 0 on success; -1 for invalid input/clock failure.
 */
static inline int http2_response_sink_format_date(
    struct http2_response_sink *this, char *output, size_t capacity) {
    static const char *const weekdays[7] = {
        "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"
    };
    static const char *const months[12] = {
        "Jan", "Feb", "Mar", "Apr", "May", "Jun",
        "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"
    };
    time_t now;
    struct tm utc;
    int length;
    if (this == NULL || output == NULL || capacity == 0U)
        return -1;
    now = time(NULL);
    if (now == (time_t)-1 || gmtime_r(&now, &utc) == NULL ||
        utc.tm_wday < 0 || utc.tm_wday >= 7 ||
        utc.tm_mon < 0 || utc.tm_mon >= 12)
        return -1;
    length = snprintf(
        output, capacity, "%s, %02d %s %04d %02d:%02d:%02d GMT",
        weekdays[utc.tm_wday], utc.tm_mday, months[utc.tm_mon],
        utc.tm_year + 1900, utc.tm_hour, utc.tm_min, utc.tm_sec);
    return length >= 0 && (size_t)length < capacity ? 0 : -1;
}

/**
 * @brief Encodes one lowercase response header.
 *
 * @param this Sink.
 * @param name Header name.
 * @param name_length Name length.
 * @param value Header value.
 * @param value_length Value length.
 * @return 0 on success; -1 for invalid/oversized input.
 */
static inline int http2_response_sink_encode_header(
    struct http2_response_sink *this, const char *name,
    size_t name_length, const char *value, size_t value_length) {
    char lowered[CONFIG_PKGTOOL_HTTP_SERVER_CONTENT_TYPE_CAPACITY];
    size_t index;
    if (this == NULL || name == NULL || value == NULL ||
        name_length == 0U || name_length >= sizeof(lowered))
        return -1;
    for (index = 0U; index < name_length; ++index) {
        unsigned char byte = (unsigned char)name[index];
        if (byte >= 'A' && byte <= 'Z')
            byte = (unsigned char)(byte - 'A' + 'a');
        lowered[index] = (char)byte;
    }
    return http2_hpack_encoder_encode_header(
        &this->encoder, lowered, name_length, value, value_length, 0, 0);
}

/**
 * @brief Encodes the response HEADERS block.
 *
 * @param this Sink.
 * @param exchange Exchange response state.
 * @return 0 on success; -1 on encode/allocation failure.
 */
static inline int http2_response_sink_encode_headers(
    struct http2_response_sink *this, struct http_exchange *exchange,
    int streaming) {
    char status[16];
    char content_length[32];
    char date[64];
    const char *extra_headers;
    size_t extra_size = 0U;
    size_t cursor = 0U;
    int status_code;
    uint64_t body_size;
    int length;
    if (this == NULL || exchange == NULL ||
        http2_hpack_encoder_failed(&this->encoder))
        return -1;
    this->header_block_size = 0U;
    status_code = http_exchange_get_response_status(exchange);
    if (status_code == 0)
        status_code = 204;
    length = snprintf(status, sizeof(status), "%d", status_code);
    if (length <= 0 || (size_t)length >= sizeof(status) ||
        http2_response_sink_encode_header(
            this, ":status", 7U, status, (size_t)length) != 0)
        return -1;
    {
        const char *content_type =
            http_exchange_get_response_content_type(exchange);
        if (content_type[0] != '\0' &&
            http2_response_sink_encode_header(
                this, "content-type", 12U, content_type,
                strlen(content_type)) != 0)
            return -1;
    }
    body_size = http_exchange_get_response_body_size(exchange);
    if (!streaming) {
        length = snprintf(
            content_length, sizeof(content_length), "%llu",
            (unsigned long long)body_size);
        if (length <= 0 || (size_t)length >= sizeof(content_length) ||
            http2_response_sink_encode_header(
                this, "content-length", 14U, content_length,
                (size_t)length) != 0)
            return -1;
    }
    if (http2_response_sink_format_date(
            this, date, sizeof(date)) != 0 ||
        http2_response_sink_encode_header(
            this, "date", 4U, date, strlen(date)) != 0)
        return -1;
    if (http_exchange_get_request_id(exchange)[0] != '\0' &&
        http2_response_sink_encode_header(
            this, "x-request-id", 12U,
            http_exchange_get_request_id(exchange),
            strlen(http_exchange_get_request_id(exchange))) != 0)
        return -1;
    extra_headers = http_exchange_get_response_headers(
        exchange, &extra_size);
    while (extra_headers != NULL && cursor < extra_size) {
        size_t line_end = cursor;
        size_t colon = cursor;
        size_t value_start;
        size_t value_end;
        while (line_end + 1U < extra_size &&
               !(extra_headers[line_end] == '\r' &&
                 extra_headers[line_end + 1U] == '\n'))
            ++line_end;
        if (line_end + 1U >= extra_size)
            return -1;
        while (colon < line_end && extra_headers[colon] != ':')
            ++colon;
        if (colon >= line_end)
            return -1;
        value_start = colon + 1U;
        value_end = line_end;
        while (value_start < value_end &&
               (extra_headers[value_start] == ' ' ||
                extra_headers[value_start] == '\t'))
            ++value_start;
        while (value_end > value_start &&
               (extra_headers[value_end - 1U] == ' ' ||
                extra_headers[value_end - 1U] == '\t'))
            --value_end;
        if (!((colon - cursor == sizeof("Connection") - 1U &&
               strncasecmp(
                   extra_headers + cursor, "Connection",
                   sizeof("Connection") - 1U) == 0) ||
              (colon - cursor == sizeof("Transfer-Encoding") - 1U &&
               strncasecmp(
                   extra_headers + cursor, "Transfer-Encoding",
                   sizeof("Transfer-Encoding") - 1U) == 0) ||
              (colon - cursor == sizeof("Content-Length") - 1U &&
               strncasecmp(
                   extra_headers + cursor, "Content-Length",
                   sizeof("Content-Length") - 1U) == 0) ||
              (colon - cursor == sizeof("Date") - 1U &&
               strncasecmp(
                   extra_headers + cursor, "Date",
                   sizeof("Date") - 1U) == 0) ||
              (colon - cursor == sizeof("X-Request-Id") - 1U &&
               strncasecmp(
                   extra_headers + cursor, "X-Request-Id",
                   sizeof("X-Request-Id") - 1U) == 0)) &&
            http2_response_sink_encode_header(
                this, extra_headers + cursor, colon - cursor,
                extra_headers + value_start, value_end - value_start) != 0)
            return -1;
        cursor = line_end + 2U;
    }
    return 0;
}

/**
 * @brief Writes one HEADERS block as HEADERS plus CONTINUATION frames.
 *
 * @param this Sink.
 * @param exchange Exchange.
 * @param end_stream Whether the response has no DATA body.
 * @return 0 on success; -1 on encode/transport failure.
 */
static inline int http2_response_sink_write_headers(
    struct http2_response_sink *this, struct http_exchange *exchange,
    int end_stream, int streaming) {
    uint32_t stream_id;
    uint32_t maximum;
    size_t offset = 0U;
    bool first = true;
    if (this == NULL || exchange == NULL ||
        http2_response_sink_encode_headers(
            this, exchange, streaming) != 0)
        return -1;
    stream_id = http_exchange_get_stream_id(exchange);
    maximum = http2_connection_get_peer_max_frame_size(this->connection);
    if (maximum == 0U)
        maximum = CONFIG_PKGTOOL_HTTP_SERVER_HTTP2_MAX_FRAME_SIZE;
    do {
        size_t remaining = this->header_block_size - offset;
        size_t take = remaining > maximum ? maximum : remaining;
        bool final = offset + take == this->header_block_size;
        uint8_t type = first
            ? HTTP2_FRAME_TYPE_HEADERS
            : HTTP2_FRAME_TYPE_CONTINUATION;
        uint8_t flags = final ? HTTP2_FRAME_FLAG_END_HEADERS : 0U;
        if (first && end_stream)
            flags |= HTTP2_FRAME_FLAG_END_STREAM;
        if (http2_connection_write_frame(
                this->connection, type, flags, stream_id,
                this->header_block + offset, take) != 0)
            return -1;
        offset += take;
        first = false;
    } while (offset < this->header_block_size);
    return http2_connection_send_headers(this->connection, stream_id);
}

/**
 * @brief Encodes and sends one trailing HEADERS block with END_STREAM.
 *
 * @param this Sink.
 * @param exchange Exchange with response trailers.
 * @return 0 on success; -1 on invalid/encode/transport failure.
 */
static inline int http2_response_sink_write_trailers(
    struct http2_response_sink *this, struct http_exchange *exchange) {
    const char *text;
    size_t text_size = 0U;
    size_t cursor = 0U;
    uint32_t stream_id;
    uint32_t maximum;
    size_t offset = 0U;
    bool first = true;
    if (this == NULL || exchange == NULL)
        return -1;
    text = http_exchange_get_response_trailers(
        exchange, &text_size);
    if (text == NULL || text_size == 0U)
        return 0;
    this->header_block_size = 0U;
    while (cursor < text_size) {
        size_t line_end = cursor;
        size_t colon = cursor;
        size_t value_start;
        size_t value_end;
        while (line_end + 1U < text_size &&
               !(text[line_end] == '\r' &&
                 text[line_end + 1U] == '\n'))
            ++line_end;
        if (line_end + 1U >= text_size)
            return -1;
        while (colon < line_end && text[colon] != ':')
            ++colon;
        if (colon >= line_end || text[cursor] == ':')
            return -1;
        value_start = colon + 1U;
        value_end = line_end;
        while (value_start < value_end &&
               (text[value_start] == ' ' ||
                text[value_start] == '\t'))
            ++value_start;
        while (value_end > value_start &&
               (text[value_end - 1U] == ' ' ||
                text[value_end - 1U] == '\t'))
            --value_end;
        if (!((colon - cursor == sizeof("Content-Length") - 1U &&
               strncasecmp(
                   text + cursor, "Content-Length",
                   sizeof("Content-Length") - 1U) == 0) ||
              (colon - cursor == sizeof("Transfer-Encoding") - 1U &&
               strncasecmp(
                   text + cursor, "Transfer-Encoding",
                   sizeof("Transfer-Encoding") - 1U) == 0) ||
              (colon - cursor == sizeof("Connection") - 1U &&
               strncasecmp(
                   text + cursor, "Connection",
                   sizeof("Connection") - 1U) == 0) ||
              (colon - cursor == sizeof("Keep-Alive") - 1U &&
               strncasecmp(
                   text + cursor, "Keep-Alive",
                   sizeof("Keep-Alive") - 1U) == 0) ||
              (colon - cursor == sizeof("Host") - 1U &&
               strncasecmp(
                   text + cursor, "Host",
                   sizeof("Host") - 1U) == 0) ||
              (colon - cursor == sizeof("Trailer") - 1U &&
               strncasecmp(
                   text + cursor, "Trailer",
                   sizeof("Trailer") - 1U) == 0)) &&
            http2_response_sink_encode_header(
                this, text + cursor, colon - cursor,
                text + value_start, value_end - value_start) != 0)
            return -1;
        cursor = line_end + 2U;
    }
    stream_id = http_exchange_get_stream_id(exchange);
    maximum = http2_connection_get_peer_max_frame_size(this->connection);
    if (maximum == 0U)
        maximum = CONFIG_PKGTOOL_HTTP_SERVER_HTTP2_MAX_FRAME_SIZE;
    do {
        size_t remaining = this->header_block_size - offset;
        size_t take = remaining > maximum ? maximum : remaining;
        bool final = offset + take == this->header_block_size;
        uint8_t type = first
            ? HTTP2_FRAME_TYPE_HEADERS
            : HTTP2_FRAME_TYPE_CONTINUATION;
        uint8_t flags = final ? HTTP2_FRAME_FLAG_END_HEADERS : 0U;
        if (first)
            flags |= HTTP2_FRAME_FLAG_END_STREAM;
        if (http2_connection_write_frame(
                this->connection, type, flags, stream_id,
                this->header_block + offset, take) != 0)
            return -1;
        offset += take;
        first = false;
    } while (offset < this->header_block_size);
    return 0;
}

/**
 * @brief Completes and clears one response slot.
 *
 * @param this Sink.
 * @param index Slot.
 * @param send_ok Success flag.
 * @return Callback status.
 */
static inline int http2_response_sink_finish(
    struct http2_response_sink *this, size_t index, int send_ok) {
    struct http_exchange *exchange;
    uint32_t stream_id;
    int result;
    if (this == NULL)
        return -1;
    exchange = http2_response_sink_clear(this, index);
    if (exchange == NULL)
        return -1;
    stream_id = http_exchange_get_stream_id(exchange);
    if (stream_id != 0U)
        (void)http2_connection_release_stream_id(
            this->connection, stream_id);
    if (send_ok)
        (void)http_exchange_mark_responded(exchange);
    result = this->complete(
        this->complete_context, this, exchange, send_ok);
    return result;
}

/**
 * @brief Sends or resumes one exchange response.
 *
 * @param this Sink.
 * @param exchange Exchange.
 * @return COMPLETE, BLOCKED or ERROR.
 */
static inline enum http2_response_sink_result
http2_response_sink_send_response(
    struct http2_response_sink *this, struct http_exchange *exchange) {
    size_t index;
    uint32_t stream_id;
    uint64_t body_size;
    size_t trailer_size = 0U;
    int has_trailers;
    int no_body;
    if (this == NULL || exchange == NULL)
        return HTTP2_RESPONSE_SINK_ERROR;
    index = http2_response_sink_find(
        this, http_exchange_get_stream_id(exchange));
    if (index == SIZE_MAX) {
        index = http2_response_sink_acquire(this, exchange);
        if (index == SIZE_MAX)
            return HTTP2_RESPONSE_SINK_ERROR;
    }
    stream_id = this->stream_id[index];
    body_size = http_exchange_get_response_body_size(exchange);
    (void)http_exchange_get_response_trailers(exchange, &trailer_size);
    has_trailers = trailer_size != 0U;
    no_body =
        strcmp(http_exchange_get_method(exchange), "HEAD") == 0 ||
        http_exchange_get_response_status(exchange) == 204 ||
        http_exchange_get_response_status(exchange) == 304 ||
        body_size == 0U;
    if (!this->headers_sent[index]) {
        if (http2_response_sink_write_headers(
                this, exchange, no_body && !has_trailers,
                this->streaming[index]) != 0)
            return HTTP2_RESPONSE_SINK_ERROR;
        this->headers_sent[index] = true;
        if (no_body) {
            if (has_trailers &&
                http2_response_sink_write_trailers(
                    this, exchange) != 0)
                return HTTP2_RESPONSE_SINK_ERROR;
            if (http2_connection_send_end_stream(
                    this->connection, stream_id) != 0)
                return HTTP2_RESPONSE_SINK_ERROR;
            return http2_response_sink_finish(this, index, 1) == 0
                ? HTTP2_RESPONSE_SINK_COMPLETE
                : HTTP2_RESPONSE_SINK_ERROR;
        }
    }
    while (this->body_offset[index] < body_size) {
        uint64_t remaining = body_size - this->body_offset[index];
        uint32_t connection_window =
            http2_connection_get_connection_send_window(this->connection);
        int64_t stream_window =
            http2_connection_get_stream_send_window(
                this->connection, stream_id);
        uint32_t maximum =
            http2_connection_get_peer_max_frame_size(this->connection);
        uint32_t available;
        size_t take;
        size_t data_size = 0U;
        const void *data;
        int final;
        if (stream_window <= 0 || connection_window == 0U) {
            this->blocked[index] = true;
            return HTTP2_RESPONSE_SINK_BLOCKED;
        }
        if (maximum == 0U)
            maximum = CONFIG_PKGTOOL_HTTP_SERVER_HTTP2_MAX_FRAME_SIZE;
        available = maximum < connection_window
            ? maximum : connection_window;
        if ((uint64_t)available > remaining)
            available = (uint32_t)remaining;
        if ((int64_t)available > stream_window)
            available = (uint32_t)stream_window;
        if (available == 0U) {
            this->blocked[index] = true;
            return HTTP2_RESPONSE_SINK_BLOCKED;
        }
        take = available;
        if (http_exchange_get_response_file(exchange) != NULL) {
            uint64_t offset =
                http_exchange_get_response_file_offset(exchange) +
                this->body_offset[index];
            if (http_file_read(
                    http_exchange_get_response_file(exchange), offset,
                    this->read_buffer, take, &data_size) != 0 ||
                data_size != take)
                return HTTP2_RESPONSE_SINK_ERROR;
            data = this->read_buffer;
        } else {
            size_t memory_size = 0U;
            const unsigned char *memory =
                http_exchange_get_response_body(exchange, &memory_size);
            if (memory == NULL ||
                this->body_offset[index] > memory_size ||
                take > memory_size - this->body_offset[index])
                return HTTP2_RESPONSE_SINK_ERROR;
            data = memory + this->body_offset[index];
            data_size = take;
        }
        final = (uint64_t)data_size == remaining;
        if (http2_connection_consume_send_window(
                this->connection, stream_id, (uint32_t)data_size) != 0 ||
            http2_connection_write_frame(
                this->connection, HTTP2_FRAME_TYPE_DATA,
                final && !has_trailers
                    ? HTTP2_FRAME_FLAG_END_STREAM : 0U,
                stream_id, data, data_size) != 0)
            return HTTP2_RESPONSE_SINK_ERROR;
        this->body_offset[index] += data_size;
        if (final) {
            if (has_trailers &&
                http2_response_sink_write_trailers(
                    this, exchange) != 0)
                return HTTP2_RESPONSE_SINK_ERROR;
            if (http2_connection_send_end_stream(
                    this->connection, stream_id) != 0)
                return HTTP2_RESPONSE_SINK_ERROR;
            return http2_response_sink_finish(this, index, 1) == 0
                ? HTTP2_RESPONSE_SINK_COMPLETE
                : HTTP2_RESPONSE_SINK_ERROR;
        }
    }
    if (http2_connection_send_end_stream(
            this->connection, stream_id) != 0)
        return HTTP2_RESPONSE_SINK_ERROR;
    return http2_response_sink_finish(this, index, 1) == 0
        ? HTTP2_RESPONSE_SINK_COMPLETE
        : HTTP2_RESPONSE_SINK_ERROR;
}

/**
 * @brief Starts one extended CONNECT response without ending the stream.
 *
 * @param this Sink.
 * @param exchange Accepted extended CONNECT exchange.
 * @return 0 on success; -1 on invalid state.
 */
static inline int http2_response_sink_start_extended_connect(
    struct http2_response_sink *this, struct http_exchange *exchange) {
    size_t index;
    if (this == NULL || exchange == NULL ||
        !http_exchange_get_extended_connect(exchange))
        return -1;
    index = http2_response_sink_find(
        this, http_exchange_get_stream_id(exchange));
    if (index == SIZE_MAX) {
        index = http2_response_sink_acquire(this, exchange);
        if (index == SIZE_MAX)
            return -1;
    }
    if (this->headers_sent[index])
        return 0;
    this->streaming[index] = true;
    if (http2_response_sink_write_headers(
            this, exchange, 0, 1) != 0)
        return -1;
    this->headers_sent[index] = true;
    return 0;
}

/**
 * @brief Sends one PUSH_PROMISE for a promised even stream.
 *
 * @param this Sink.
 * @param parent Parent request exchange.
 * @param promised Synthetic promised request exchange.
 * @return 0 on success; -1 on encode/transport failure.
 */
static inline int http2_response_sink_send_push_promise(
    struct http2_response_sink *this, struct http_exchange *parent,
    struct http_exchange *promised) {
    struct pkgtool_http_message_request *request;
    const char *authority;
    uint32_t parent_id;
    uint32_t promised_id;
    uint32_t maximum;
    size_t offset = 0U;
    bool first = true;
    const char *scheme;
    if (this == NULL || parent == NULL || promised == NULL)
        return -1;
    parent_id = http_exchange_get_stream_id(parent);
    promised_id = http_exchange_get_stream_id(promised);
    if (parent_id == 0U || promised_id == 0U ||
        (promised_id & 1U) != 0U ||
        http2_connection_get_peer_enable_push(this->connection) == 0U)
        return -1;
    request = http_exchange_get_structured_request(promised);
    if (request == NULL)
        return -1;
    authority = pkgtool_http_message_request_header(request, "host");
    if (authority == NULL || authority[0] == '\0')
        authority = "localhost";
    scheme = http_session_get_tls_session(
        http_exchange_get_session(parent)) == NULL ? "http" : "https";
    this->header_block_size = 0U;
    if (http2_response_sink_encode_header(
            this, ":method", 7U, "GET", 3U) != 0 ||
        http2_response_sink_encode_header(
            this, ":scheme", 7U,
            scheme, strlen(scheme)) != 0 ||
        http2_response_sink_encode_header(
            this, ":path", 5U, http_exchange_get_path(promised),
            strlen(http_exchange_get_path(promised))) != 0 ||
        http2_response_sink_encode_header(
            this, ":authority", 10U, authority,
            strlen(authority)) != 0)
        return -1;
    maximum = http2_connection_get_peer_max_frame_size(this->connection);
    if (maximum == 0U)
        maximum = CONFIG_PKGTOOL_HTTP_SERVER_HTTP2_MAX_FRAME_SIZE;
    if (maximum <= 4U)
        return -1;
    while (offset < this->header_block_size) {
        unsigned char payload[
            CONFIG_PKGTOOL_HTTP_SERVER_HTTP2_MAX_FRAME_SIZE + 4U];
        size_t available = maximum - (first ? 4U : 0U);
        size_t remaining = this->header_block_size - offset;
        size_t take = remaining < available ? remaining : available;
        bool final = offset + take == this->header_block_size;
        uint8_t type = first
            ? HTTP2_FRAME_TYPE_PUSH_PROMISE : HTTP2_FRAME_TYPE_CONTINUATION;
        uint8_t flags = final ? HTTP2_FRAME_FLAG_END_HEADERS : 0U;
        size_t payload_size = take;
        if (first) {
            payload[0] = (unsigned char)((promised_id >> 24) & 0x7fU);
            payload[1] = (unsigned char)((promised_id >> 16) & 0xffU);
            payload[2] = (unsigned char)((promised_id >> 8) & 0xffU);
            payload[3] = (unsigned char)(promised_id & 0xffU);
            memcpy(payload + 4U, this->header_block + offset, take);
            payload_size += 4U;
        } else {
            memcpy(payload, this->header_block + offset, take);
        }
        if (http2_connection_write_frame(
                this->connection, type, flags, parent_id,
                payload, payload_size) != 0)
            return -1;
        offset += take;
        first = false;
    }
    return 0;
}

/**
 * @brief Continues one buffered extended CONNECT DATA write.
 *
 * @param this Sink.
 * @param index Response slot.
 * @param exchange Exchange.
 * @return 0 sent/finished, 1 blocked, -1 failure.
 */
static inline int http2_response_sink_write_stream_pending(
    struct http2_response_sink *this, size_t index) {
    uint32_t stream_id = this->stream_id[index];
    while (this->stream_offset[index] < this->stream_size[index]) {
        size_t remaining =
            this->stream_size[index] - this->stream_offset[index];
        uint32_t connection_window =
            http2_connection_get_connection_send_window(this->connection);
        int64_t stream_window =
            http2_connection_get_stream_send_window(
                this->connection, stream_id);
        uint32_t maximum =
            http2_connection_get_peer_max_frame_size(this->connection);
        size_t take;
        int final;
        if (stream_window <= 0 || connection_window == 0U) {
            this->blocked[index] = true;
            return 1;
        }
        if (maximum == 0U)
            maximum = CONFIG_PKGTOOL_HTTP_SERVER_HTTP2_MAX_FRAME_SIZE;
        take = remaining < maximum ? remaining : maximum;
        if (take > connection_window)
            take = connection_window;
        if ((int64_t)take > stream_window)
            take = (size_t)stream_window;
        if (take == 0U) {
            this->blocked[index] = true;
            return 1;
        }
        final = take == remaining;
        if (http2_connection_consume_send_window(
                this->connection, stream_id, (uint32_t)take) != 0 ||
            http2_connection_write_frame(
                this->connection, HTTP2_FRAME_TYPE_DATA,
                final && this->stream_end_requested[index]
                    ? HTTP2_FRAME_FLAG_END_STREAM : 0U,
                stream_id,
                this->stream_data[index] + this->stream_offset[index],
                take) != 0)
            return -1;
        this->stream_offset[index] += take;
    }
    this->blocked[index] = false;
    free(this->stream_data[index]);
    this->stream_data[index] = NULL;
    this->stream_size[index] = 0U;
    this->stream_offset[index] = 0U;
    if (!this->stream_end_requested[index])
        return 0;
    this->stream_end_requested[index] = false;
    if (http2_connection_send_end_stream(
            this->connection, this->stream_id[index]) != 0)
        return -1;
    return http2_response_sink_finish(this, index, 1) == 0 ? 0 : -1;
}

/**
 * @brief Queues and writes one extended CONNECT DATA payload.
 *
 * @param this Sink.
 * @param exchange Accepted extended CONNECT exchange.
 * @param data DATA bytes.
 * @param size Byte count.
 * @param end_stream Whether this payload closes the send side.
 * @return 0 accepted, 1 flow blocked, -1 failure.
 */
static inline int http2_response_sink_send_extended_data(
    struct http2_response_sink *this, struct http_exchange *exchange,
    const void *data, size_t size, int end_stream) {
    unsigned char *copy = NULL;
    size_t index;
    if (this == NULL || exchange == NULL ||
        (data == NULL && size != 0U))
        return -1;
    index = http2_response_sink_find(
        this, http_exchange_get_stream_id(exchange));
    if (index == SIZE_MAX || !this->headers_sent[index] ||
        !this->streaming[index] || this->stream_data[index] != NULL)
        return -1;
    if (size != 0U) {
        copy = (unsigned char *)malloc(size);
        if (copy == NULL)
            return -1;
        memcpy(copy, data, size);
    }
    this->stream_data[index] = copy;
    this->stream_size[index] = size;
    this->stream_offset[index] = 0U;
    this->stream_end_requested[index] = end_stream != 0;
    if (size == 0U && end_stream) {
        uint32_t stream_id = this->stream_id[index];
        if (http2_connection_write_frame(
                this->connection, HTTP2_FRAME_TYPE_DATA,
                HTTP2_FRAME_FLAG_END_STREAM, stream_id, NULL, 0U) != 0)
            return -1;
        if (http2_connection_send_end_stream(
                this->connection, stream_id) != 0)
            return -1;
        return http2_response_sink_finish(this, index, 1) == 0 ? 0 : -1;
    }
    return http2_response_sink_write_stream_pending(
        this, index);
}

/**
 * @brief Resumes blocked responses after WINDOW_UPDATE.
 *
 * @param this Sink.
 * @param stream_id Updated stream id; zero means connection-wide.
 * @return 0 on success; -1 when a resumed response fails.
 */
static inline int http2_response_sink_resume(
    struct http2_response_sink *this, uint32_t stream_id) {
    size_t index;
    if (this == NULL)
        return -1;
    for (index = 0U;
         index < CONFIG_PKGTOOL_HTTP_SERVER_HTTP2_MAX_CONCURRENT_STREAMS;
         ++index) {
        enum http2_response_sink_result result;
        if (this->exchange[index] == NULL || !this->blocked[index] ||
            (stream_id != 0U && this->stream_id[index] != stream_id))
            continue;
        if (this->streaming[index]) {
            int stream_result = http2_response_sink_write_stream_pending(
                this, index);
            if (stream_result < 0)
                return -1;
            continue;
        }
        result = http2_response_sink_send_response(
            this, this->exchange[index]);
        if (result == HTTP2_RESPONSE_SINK_ERROR)
            return -1;
    }
    return 0;
}

/**
 * @brief Aborts one pending exchange without marking its response successful.
 *
 * @param this Sink.
 * @param exchange Exchange.
 * @return 0 on success; -1 for invalid/not found state.
 */
static inline int http2_response_sink_abort(
    struct http2_response_sink *this, struct http_exchange *exchange) {
    size_t index;
    if (this == NULL || exchange == NULL)
        return -1;
    index = http2_response_sink_find(
        this, http_exchange_get_stream_id(exchange));
    return index == SIZE_MAX ? -1 :
        http2_response_sink_finish(this, index, 0);
}

#endif
