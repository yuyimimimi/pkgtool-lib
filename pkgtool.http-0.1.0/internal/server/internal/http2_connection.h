/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http2_connection.h
 * @brief Defines one self-owned HTTP/2 connection state machine.
 * @note This layer validates frames and streams; HPACK and HTTP routes are injected later.
 */
#ifndef HTTP2_CONNECTION_H
#define HTTP2_CONNECTION_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "../config/pkgtool_http_server_config.h"
#include "http2_frame_parser.h"
#include "http2_hpack_decoder.h"
#include "http2_settings.h"
#include "http2_stream.h"

struct http2_connection;

enum http2_connection_state {
    HTTP2_CONNECTION_INITIALIZED = 0,
    HTTP2_CONNECTION_WAIT_PREFACE,
    HTTP2_CONNECTION_ACTIVE,
    HTTP2_CONNECTION_DRAINING,
    HTTP2_CONNECTION_CLOSED,
    HTTP2_CONNECTION_ERROR
};

enum http2_connection_event {
    HTTP2_CONNECTION_EVENT_SETTINGS = 1,
    HTTP2_CONNECTION_EVENT_SETTINGS_ACK,
    HTTP2_CONNECTION_EVENT_HEADERS,
    HTTP2_CONNECTION_EVENT_DATA,
    HTTP2_CONNECTION_EVENT_WINDOW_UPDATE,
    HTTP2_CONNECTION_EVENT_RST_STREAM,
    HTTP2_CONNECTION_EVENT_GOAWAY,
    HTTP2_CONNECTION_EVENT_PING,
    HTTP2_CONNECTION_EVENT_UNKNOWN,
    HTTP2_CONNECTION_EVENT_ERROR
};

/**
 * @brief Writes serialized HTTP/2 bytes to the transport adapter.
 *
 * @param context Injected sink context.
 * @param this Connection.
 * @param data Serialized bytes.
 * @param size Byte count.
 * @return 0 on success; -1 on transport failure.
 */
typedef int (*http2_connection_sink_callback)(
    void *context, struct http2_connection *this,
    const void *data, size_t size);

/**
 * @brief Reports one validated protocol event to the injected upper layer.
 *
 * @param context Injected event context.
 * @param this Connection.
 * @param event Event kind.
 * @param frame Validated input frame.
 * @param data Event payload; HEADERS exposes the complete header block.
 * @param size Event payload byte count.
 * @return 0 on success; -1 when the upper layer cannot accept the event.
 */
typedef int (*http2_connection_event_callback)(
    void *context, struct http2_connection *this,
    enum http2_connection_event event, const struct http2_frame *frame,
    const unsigned char *data, size_t size);

struct http2_connection {
    struct http2_frame_parser parser;
    struct http2_settings local_settings;
    struct http2_settings peer_settings;
    struct http2_hpack_decoder hpack_decoder;
    struct http2_stream streams[
        CONFIG_PKGTOOL_HTTP_SERVER_HTTP2_STREAM_TABLE_CAPACITY];
    http2_connection_sink_callback sink;
    http2_connection_event_callback event;
    void *sink_context;
    void *event_context;
    unsigned char preface[sizeof(HTTP2_CONNECTION_PREFACE) - 1U];
    unsigned char header_block[
        CONFIG_PKGTOOL_HTTP_SERVER_HTTP2_MAX_HEADER_BLOCK_SIZE];
    size_t preface_size;
    size_t header_block_size;
    size_t active_stream_count;
    size_t cached_stream_index;
    uint32_t connection_send_window;
    uint32_t connection_receive_window;
    uint32_t last_peer_stream_id;
    uint32_t last_server_stream_id;
    uint32_t header_stream_id;
    uint32_t goaway_last_stream_id;
    uint32_t goaway_error_code;
    uint32_t error_code;
    uint32_t cached_stream_id;
    enum http2_connection_state state;
    bool local_settings_outstanding;
    bool waiting_continuation;
    bool header_end_stream;
    bool hpack_decoder_enabled;
};

static inline struct http2_stream *http2_connection_find_stream(
    struct http2_connection *this, uint32_t identifier);

/**
 * @brief Initializes one HTTP/2 connection core.
 *
 * @param this Connection storage.
 * @param sink Optional serialized-byte sink.
 * @param sink_context Sink context.
 * @param event Optional validated-event callback.
 * @param event_context Event context.
 * @return 0 on success; -1 for invalid dependency initialization.
 */
static inline int http2_connection_init(
    struct http2_connection *this,
    http2_connection_sink_callback sink, void *sink_context,
    http2_connection_event_callback event, void *event_context) {
    size_t index;
    if (this == NULL)
        return -1;
    memset(this, 0, sizeof(*this));
    if (http2_frame_parser_init(&this->parser) != 0 ||
        http2_settings_init(&this->local_settings) != 0 ||
        http2_settings_init(&this->peer_settings) != 0)
        return -1;
    for (index = 0U; index < sizeof(this->streams) / sizeof(this->streams[0]);
         ++index)
        (void)http2_stream_release(&this->streams[index]);
    (void)http2_settings_set_max_concurrent_streams(
        &this->local_settings,
        CONFIG_PKGTOOL_HTTP_SERVER_HTTP2_MAX_CONCURRENT_STREAMS);
    (void)http2_settings_set_max_header_list_size(
        &this->local_settings,
        CONFIG_PKGTOOL_HTTP_SERVER_HTTP2_MAX_HEADER_BLOCK_SIZE);
    (void)http2_settings_set_enable_connect_protocol(
        &this->local_settings, 1U);
    this->sink = sink;
    this->sink_context = sink_context;
    this->event = event;
    this->event_context = event_context;
    this->connection_send_window = 65535U;
    this->connection_receive_window = 65535U;
    this->state = HTTP2_CONNECTION_INITIALIZED;
    return 0;
}

/**
 * @brief Releases one HTTP/2 connection and all stream slots.
 *
 * @param this Connection.
 * @return 0 on success; -1 for invalid input.
 */
static inline int http2_connection_release(struct http2_connection *this) {
    size_t index;
    if (this == NULL)
        return -1;
    if (this->hpack_decoder_enabled)
        (void)http2_hpack_decoder_release(&this->hpack_decoder);
    for (index = 0U; index < sizeof(this->streams) / sizeof(this->streams[0]);
         ++index)
        (void)http2_stream_release(&this->streams[index]);
    (void)http2_settings_release(&this->peer_settings);
    (void)http2_settings_release(&this->local_settings);
    (void)http2_frame_parser_release(&this->parser);
    memset(this, 0, sizeof(*this));
    return 0;
}

/** @brief Reads connection state. @param this Connection. @return State. */
static inline enum http2_connection_state http2_connection_get_state(
    const struct http2_connection *this) {
    return this == NULL ? HTTP2_CONNECTION_CLOSED : this->state;
}

/** @brief Reads terminal connection error. @param this Connection. @return Error code. */
static inline uint32_t http2_connection_get_error_code(
    const struct http2_connection *this) {
    return this == NULL ? HTTP2_ERROR_INTERNAL : this->error_code;
}

/** @brief Reads last accepted peer stream id. @param this Connection. @return Stream id. */
static inline uint32_t http2_connection_get_last_peer_stream_id(
    const struct http2_connection *this) {
    return this == NULL ? 0U : this->last_peer_stream_id;
}

/** @brief Reads peer push enable setting. @param this Connection. @return Value. */
static inline uint32_t http2_connection_get_peer_enable_push(
    const struct http2_connection *this) {
    return this == NULL ? 0U :
        http2_settings_get_enable_push(&this->peer_settings);
}

/** @brief Reads active stream count. @param this Connection. @return Count. */
static inline size_t http2_connection_get_active_stream_count(
    const struct http2_connection *this) {
    return this == NULL ? 0U : this->active_stream_count;
}

/** @brief Reads current decoded header stream id. @param this Connection. @return Stream id. */
static inline uint32_t http2_connection_get_current_header_stream_id(
    const struct http2_connection *this) {
    return this == NULL ? 0U : this->header_stream_id;
}

/** @brief Reads peer maximum outbound frame size. @param this Connection. @return Frame size. */
static inline uint32_t http2_connection_get_peer_max_frame_size(
    const struct http2_connection *this) {
    return this == NULL ? 0U :
        http2_settings_get_max_frame_size(&this->peer_settings);
}

/** @brief Reads decoder dynamic entry count. @param this Connection. @return Count. */
static inline size_t http2_connection_get_hpack_dynamic_entry_count(
    const struct http2_connection *this) {
    return this == NULL || !this->hpack_decoder_enabled ? 0U :
        http2_hpack_decoder_get_dynamic_entry_count(&this->hpack_decoder);
}

/** @brief Reads peer initial send window. @param this Connection. @return Window. */
static inline uint32_t http2_connection_get_connection_send_window(
    const struct http2_connection *this) {
    return this == NULL ? 0U : this->connection_send_window;
}

/** @brief Reads local connection receive window. @param this Connection. @return Window. */
static inline uint32_t http2_connection_get_connection_receive_window(
    const struct http2_connection *this) {
    return this == NULL ? 0U : this->connection_receive_window;
}

/**
 * @brief Reads one active stream state.
 *
 * @param this Connection.
 * @param identifier Stream id.
 * @return Stream state, or CLOSED when the slot is not active.
 */
static inline enum http2_stream_state http2_connection_get_stream_state(
    const struct http2_connection *this, uint32_t identifier) {
    size_t index;
    if (this == NULL || identifier == 0U)
        return HTTP2_STREAM_CLOSED;
    for (index = 0U; index < sizeof(this->streams) / sizeof(this->streams[0]);
         ++index) {
        if (http2_stream_get_identifier(&this->streams[index]) == identifier)
            return http2_stream_get_state(&this->streams[index]);
    }
    return HTTP2_STREAM_CLOSED;
}

/**
 * @brief Reads one active stream's outbound flow-control window.
 *
 * @param this Connection.
 * @param identifier Stream id.
 * @return Send window, or -1 when the stream is inactive.
 */
static inline int64_t http2_connection_get_stream_send_window(
    struct http2_connection *this, uint32_t identifier) {
    struct http2_stream *stream =
        http2_connection_find_stream(this, identifier);
    return stream == NULL ? -1 :
        http2_stream_get_send_window(stream);
}

/**
 * @brief Enables request-header HPACK decoding before the connection starts.
 *
 * @param this Initialized connection.
 * @param callback Decoded header callback.
 * @param context Callback context.
 * @return 0 on success; -1 for invalid state/dependency/allocation.
 */
static inline int http2_connection_enable_hpack_decoder(
    struct http2_connection *this, http2_hpack_header_callback callback,
    void *context) {
    if (this == NULL || callback == NULL ||
        this->state != HTTP2_CONNECTION_INITIALIZED ||
        this->hpack_decoder_enabled)
        return -1;
    if (http2_hpack_decoder_init(
            &this->hpack_decoder, callback, context,
            http2_settings_get_header_table_size(&this->local_settings),
            http2_settings_get_max_header_list_size(
                &this->local_settings)) != 0)
        return -1;
    this->hpack_decoder_enabled = true;
    return 0;
}

/**
 * @brief Starts the server side by emitting its initial SETTINGS frame.
 *
 * @param this Initialized connection.
 * @return 0 on success; -1 for invalid state or output failure.
 */
static inline int http2_connection_start(struct http2_connection *this);

/**
 * @brief Writes one serialized frame through the injected sink.
 *
 * @param this Connection.
 * @param type Frame type.
 * @param flags Frame flags.
 * @param stream_id Stream id.
 * @param payload Frame payload; may be NULL for zero length.
 * @param size Payload byte count.
 * @return 0 on success; -1 for invalid input or sink failure.
 */
static inline int http2_connection_write_frame(
    struct http2_connection *this, uint8_t type, uint8_t flags,
    uint32_t stream_id, const void *payload, size_t size) {
    unsigned char header[9];
    if (this == NULL || stream_id > 0x7fffffffU || size > 0x00ffffffU ||
        (payload == NULL && size != 0U))
        return -1;
    header[0] = (unsigned char)((size >> 16) & 0xffU);
    header[1] = (unsigned char)((size >> 8) & 0xffU);
    header[2] = (unsigned char)(size & 0xffU);
    header[3] = type;
    header[4] = flags;
    header[5] = (unsigned char)((stream_id >> 24) & 0x7fU);
    header[6] = (unsigned char)((stream_id >> 16) & 0xffU);
    header[7] = (unsigned char)((stream_id >> 8) & 0xffU);
    header[8] = (unsigned char)(stream_id & 0xffU);
    if (this->sink == NULL)
        return 0;
    if (this->sink(this->sink_context, this, header, sizeof(header)) != 0 ||
        (size != 0U &&
         this->sink(this->sink_context, this, payload, size) != 0))
        return -1;
    return 0;
}

/**
 * @brief Reports one validated event to the injected upper layer.
 *
 * @param this Connection.
 * @param event Event kind.
 * @param frame Related frame.
 * @param data Event data.
 * @param size Event data size.
 * @return 0 on success; -1 when the callback rejects the event.
 */
static inline int http2_connection_notify(
    struct http2_connection *this, enum http2_connection_event event,
    const struct http2_frame *frame, const unsigned char *data,
    size_t size) {
    if (this == NULL)
        return -1;
    return this->event == NULL ? 0 :
        this->event(
            this->event_context, this, event, frame, data, size);
}

/**
 * @brief Emits one GOAWAY frame.
 *
 * @param this Connection.
 * @param last_stream_id Last processed peer stream id.
 * @param error_code HTTP/2 error code.
 * @return 0 on success; -1 on sink failure.
 */
static inline int http2_connection_write_goaway(
    struct http2_connection *this, uint32_t last_stream_id,
    uint32_t error_code) {
    unsigned char payload[8];
    if (this == NULL || last_stream_id > 0x7fffffffU)
        return -1;
    payload[0] = (unsigned char)((last_stream_id >> 24) & 0x7fU);
    payload[1] = (unsigned char)((last_stream_id >> 16) & 0xffU);
    payload[2] = (unsigned char)((last_stream_id >> 8) & 0xffU);
    payload[3] = (unsigned char)(last_stream_id & 0xffU);
    payload[4] = (unsigned char)((error_code >> 24) & 0xffU);
    payload[5] = (unsigned char)((error_code >> 16) & 0xffU);
    payload[6] = (unsigned char)((error_code >> 8) & 0xffU);
    payload[7] = (unsigned char)(error_code & 0xffU);
    return http2_connection_write_frame(
        this, HTTP2_FRAME_TYPE_GOAWAY, 0U, 0U,
        payload, sizeof(payload));
}

/**
 * @brief Enters a terminal connection error and sends GOAWAY.
 *
 * @param this Connection.
 * @param error_code HTTP/2 error code.
 * @return Always returns -1.
 */
static inline int http2_connection_fail(
    struct http2_connection *this, uint32_t error_code) {
    struct http2_frame frame;
    if (this == NULL)
        return -1;
    this->error_code = error_code;
    this->state = HTTP2_CONNECTION_ERROR;
    (void)http2_connection_write_goaway(
        this, this->last_peer_stream_id, error_code);
    (void)http2_frame_init(&frame);
    (void)http2_connection_notify(
        this, HTTP2_CONNECTION_EVENT_ERROR, &frame, NULL, 0U);
    return -1;
}

/**
 * @brief Sends one RST_STREAM for a stream-local protocol failure.
 *
 * @param this Connection.
 * @param stream_id Stream id.
 * @param error_code Stream error code.
 * @return 0 on success; -1 on sink failure.
 */
static inline int http2_connection_write_rst_stream(
    struct http2_connection *this, uint32_t stream_id,
    uint32_t error_code) {
    unsigned char payload[4];
    if (this == NULL || stream_id == 0U || stream_id > 0x7fffffffU)
        return -1;
    payload[0] = (unsigned char)((error_code >> 24) & 0xffU);
    payload[1] = (unsigned char)((error_code >> 16) & 0xffU);
    payload[2] = (unsigned char)((error_code >> 8) & 0xffU);
    payload[3] = (unsigned char)(error_code & 0xffU);
    return http2_connection_write_frame(
        this, HTTP2_FRAME_TYPE_RST_STREAM, 0U, stream_id,
        payload, sizeof(payload));
}

/**
 * @brief Finds one active stream by identifier.
 *
 * @param this Connection.
 * @param identifier Stream id.
 * @return Stream slot or NULL.
 */
static inline struct http2_stream *http2_connection_find_stream(
    struct http2_connection *this, uint32_t identifier) {
    size_t index;
    if (this == NULL || identifier == 0U)
        return NULL;
    if (this->cached_stream_id == identifier &&
        this->cached_stream_index <
            sizeof(this->streams) / sizeof(this->streams[0]) &&
        http2_stream_get_identifier(
            &this->streams[this->cached_stream_index]) == identifier)
        return &this->streams[this->cached_stream_index];
    for (index = 0U; index < sizeof(this->streams) / sizeof(this->streams[0]);
         ++index) {
        if (http2_stream_get_identifier(&this->streams[index]) == identifier) {
            this->cached_stream_id = identifier;
            this->cached_stream_index = index;
            return &this->streams[index];
        }
    }
    return NULL;
}

/**
 * @brief Releases one active stream slot.
 *
 * @param this Connection.
 * @param stream Stream slot.
 * @return 0 on success; -1 for invalid input.
 */
static inline int http2_connection_release_stream(
    struct http2_connection *this, struct http2_stream *stream) {
    if (this == NULL || stream == NULL)
        return -1;
    if (this->cached_stream_id ==
        http2_stream_get_identifier(stream)) {
        this->cached_stream_id = 0U;
        this->cached_stream_index = 0U;
    }
    (void)http2_stream_release(stream);
    if (this->active_stream_count > 0U)
        this->active_stream_count -= 1U;
    return 0;
}

/**
 * @brief Consumes connection and stream outbound flow-control capacity.
 *
 * @param this Connection.
 * @param stream_id Stream id.
 * @param amount DATA payload byte count.
 * @return 0 on success; -1 when the stream is inactive or either window is
 *         insufficient.
 */
static inline int http2_connection_consume_send_window(
    struct http2_connection *this, uint32_t stream_id, uint32_t amount) {
    struct http2_stream *stream;
    if (this == NULL || amount == 0U ||
        amount > this->connection_send_window)
        return -1;
    stream = http2_connection_find_stream(this, stream_id);
    if (stream == NULL ||
        http2_stream_consume_send_window(stream, amount) != 0)
        return -1;
    this->connection_send_window -= amount;
    return 0;
}

/**
 * @brief Restores receive windows and emits WINDOW_UPDATE frames.
 *
 * @param this Connection.
 * @param stream_id Stream id.
 * @param amount Consumed flow-controlled DATA bytes.
 * @return 0 on success; -1 for invalid stream/window/output failure.
 */
static inline int http2_connection_replenish_receive_window(
    struct http2_connection *this, uint32_t stream_id, uint32_t amount) {
    struct http2_stream *stream;
    unsigned char connection_payload[4];
    unsigned char stream_payload[4];
    if (this == NULL || amount == 0U ||
        amount > 0x7fffffffU ||
        this->connection_receive_window > 0x7fffffffU - amount)
        return -1;
    stream = http2_connection_find_stream(this, stream_id);
    if (stream == NULL ||
        http2_stream_increment_receive_window(stream, amount) != 0)
        return -1;
    this->connection_receive_window += amount;
    connection_payload[0] =
        (unsigned char)((amount >> 24) & 0x7fU);
    connection_payload[1] =
        (unsigned char)((amount >> 16) & 0xffU);
    connection_payload[2] =
        (unsigned char)((amount >> 8) & 0xffU);
    connection_payload[3] = (unsigned char)(amount & 0xffU);
    memcpy(stream_payload, connection_payload, sizeof(stream_payload));
    if (http2_connection_write_frame(
            this, HTTP2_FRAME_TYPE_WINDOW_UPDATE,
            0U, 0U, connection_payload, sizeof(connection_payload)) != 0 ||
        http2_connection_write_frame(
            this, HTTP2_FRAME_TYPE_WINDOW_UPDATE,
            0U, stream_id, stream_payload, sizeof(stream_payload)) != 0)
        return -1;
    return 0;
}

/**
 * @brief Closes the local half of one active stream.
 *
 * @param this Connection.
 * @param stream_id Stream id.
 * @return 0 on success/already closed; -1 for an unknown active state.
 */
static inline int http2_connection_send_end_stream(
    struct http2_connection *this, uint32_t stream_id) {
    struct http2_stream *stream;
    enum http2_stream_state state;
    if (this == NULL || stream_id == 0U)
        return -1;
    stream = http2_connection_find_stream(this, stream_id);
    if (stream == NULL)
        return 0;
    state = http2_stream_get_state(stream);
    if (state == HTTP2_STREAM_CLOSED)
        return 0;
    return http2_stream_send_end_stream(stream);
}

/**
 * @brief Applies the first response HEADERS to one stream state.
 *
 * @param this Connection.
 * @param stream_id Request or pushed stream id.
 * @return 0 on success; -1 for an inactive/ineligible stream.
 */
static inline int http2_connection_send_headers(
    struct http2_connection *this, uint32_t stream_id) {
    struct http2_stream *stream;
    if (this == NULL || stream_id == 0U)
        return -1;
    stream = http2_connection_find_stream(this, stream_id);
    return stream == NULL ? -1 : http2_stream_send_headers(stream);
}

/**
 * @brief Releases one completed stream from the active connection table.
 *
 * @param this Connection.
 * @param stream_id Stream id.
 * @return 0 on success; -1 for invalid input.
 */
static inline int http2_connection_release_stream_id(
    struct http2_connection *this, uint32_t stream_id) {
    struct http2_stream *stream =
        http2_connection_find_stream(this, stream_id);
    return stream == NULL ? 0 :
        http2_connection_release_stream(this, stream);
}

/**
 * @brief Creates one new client stream if its identifier is legal.
 *
 * @param this Active connection.
 * @param identifier Client stream id.
 * @return Stream slot, NULL for no slot, or a terminal marker via NULL and
 *         connection/stream state updates performed by the caller.
 */
static inline struct http2_stream *http2_connection_request_stream(
    struct http2_connection *this, uint32_t identifier) {
    size_t index;
    if (this == NULL || identifier == 0U ||
        (identifier & 1U) == 0U ||
        identifier <= this->last_peer_stream_id ||
        this->active_stream_count >=
            http2_settings_get_max_concurrent_streams(&this->local_settings))
        return NULL;
    for (index = 0U; index < sizeof(this->streams) / sizeof(this->streams[0]);
         ++index) {
        if (http2_stream_get_identifier(&this->streams[index]) == 0U) {
            if (http2_stream_init(
                    &this->streams[index], identifier,
                    http2_settings_get_initial_window_size(
                        &this->peer_settings)) != 0)
                return NULL;
            this->last_peer_stream_id = identifier;
            this->active_stream_count += 1U;
            return &this->streams[index];
        }
    }
    return NULL;
}

/**
 * @brief Creates one even server-push stream identifier.
 *
 * @param this Active connection.
 * @return Stream slot or NULL.
 */
static inline struct http2_stream *http2_connection_request_server_stream(
    struct http2_connection *this) {
    size_t index;
    uint32_t identifier;
    if (this == NULL ||
        (this->state != HTTP2_CONNECTION_ACTIVE &&
         this->state != HTTP2_CONNECTION_DRAINING) ||
        this->active_stream_count >=
            http2_settings_get_max_concurrent_streams(&this->peer_settings) ||
        this->last_server_stream_id > 0x7ffffffdU)
        return NULL;
    identifier = this->last_server_stream_id + 2U;
    for (index = 0U; index < sizeof(this->streams) / sizeof(this->streams[0]);
         ++index) {
        if (http2_stream_get_identifier(&this->streams[index]) == 0U) {
            if (http2_stream_init(
                    &this->streams[index], identifier,
                    http2_settings_get_initial_window_size(
                        &this->peer_settings)) != 0 ||
                http2_stream_reserve_local(&this->streams[index]) != 0)
                return NULL;
            this->last_server_stream_id = identifier;
            this->active_stream_count += 1U;
            return &this->streams[index];
        }
    }
    return NULL;
}

/**
 * @brief Appends one header-block fragment.
 *
 * @param this Connection.
 * @param data Fragment bytes.
 * @param size Fragment size.
 * @return 0 on success; -1 when the configured header block would overflow.
 */
static inline int http2_connection_append_header_block(
    struct http2_connection *this, const unsigned char *data, size_t size) {
    if (this == NULL || (data == NULL && size != 0U) ||
        size > sizeof(this->header_block) - this->header_block_size)
        return -1;
    if (size != 0U)
        memcpy(this->header_block + this->header_block_size, data, size);
    this->header_block_size += size;
    return 0;
}

/**
 * @brief Extracts the HPACK fragment from HEADERS payload flags.
 *
 * @param this Connection.
 * @param frame HEADERS frame.
 * @param fragment Output borrowed fragment.
 * @param size Output fragment size.
 * @return 0 on success; -1 for invalid padding/length.
 */
static inline int http2_connection_extract_header_fragment(
    struct http2_connection *this, const struct http2_frame *frame,
    const unsigned char **fragment, size_t *size) {
    const unsigned char *payload;
    size_t offset = 0U;
    size_t length;
    size_t padding = 0U;
    uint8_t flags;
    (void)this;
    if (frame == NULL || fragment == NULL || size == NULL)
        return -1;
    payload = http2_frame_get_payload(frame);
    length = http2_frame_get_length(frame);
    flags = http2_frame_get_flags(frame);
    if ((flags & HTTP2_FRAME_FLAG_PADDED) != 0U) {
        if (length == 0U)
            return -1;
        padding = payload[offset++];
    }
    if ((flags & HTTP2_FRAME_FLAG_PRIORITY) != 0U) {
        if (length - offset < 5U)
            return -1;
        offset += 5U;
    }
    if (padding > length - offset)
        return -1;
    *fragment = payload + offset;
    *size = length - offset - padding;
    return 0;
}

/**
 * @brief Rejects a frame whose priority dependency targets its own stream.
 *
 * @param this Connection.
 * @param frame PRIORITY or HEADERS frame.
 * @return 0 when valid; -1 for malformed or self-dependent priority.
 */
static inline int http2_connection_validate_priority(
    struct http2_connection *this, const struct http2_frame *frame) {
    const unsigned char *payload;
    size_t length;
    size_t offset = 0U;
    uint32_t stream_id;
    uint32_t dependency;
    uint8_t flags;
    if (this == NULL || frame == NULL)
        return -1;
    payload = http2_frame_get_payload(frame);
    length = http2_frame_get_length(frame);
    flags = http2_frame_get_flags(frame);
    stream_id = http2_frame_get_stream_id(frame);
    if (http2_frame_get_type(frame) == HTTP2_FRAME_TYPE_HEADERS &&
        (flags & HTTP2_FRAME_FLAG_PADDED) != 0U) {
        if (length == 0U)
            return -1;
        offset = 1U;
    }
    if (length - offset < 5U)
        return -1;
    dependency =
        (((uint32_t)payload[offset] << 24) |
         ((uint32_t)payload[offset + 1U] << 16) |
         ((uint32_t)payload[offset + 2U] << 8) |
         (uint32_t)payload[offset + 3U]) &
        0x7fffffffU;
    return dependency == stream_id ? -1 : 0;
}

/**
 * @brief Completes one buffered header block and notifies the upper layer.
 *
 * @param this Connection.
 * @param frame Final HEADERS or CONTINUATION frame.
 * @return 0 on success; -1 when the upper layer rejects the block.
 */
static inline int http2_connection_complete_headers(
    struct http2_connection *this, const struct http2_frame *frame) {
    struct http2_stream *stream;
    int result;
    if (this == NULL || frame == NULL)
        return -1;
    stream = http2_connection_find_stream(this, this->header_stream_id);
    if (stream == NULL)
        return -1;
    if (http2_stream_receive_headers(
            stream, this->header_end_stream ? 1 : 0) != 0)
        return -1;
    if (this->hpack_decoder_enabled &&
        http2_hpack_decoder_decode(
            &this->hpack_decoder, this->header_block,
            this->header_block_size) != 0)
        return http2_connection_fail(
            this, HTTP2_ERROR_COMPRESSION);
    result = http2_connection_notify(
        this, HTTP2_CONNECTION_EVENT_HEADERS, frame,
        this->hpack_decoder_enabled ? NULL : this->header_block,
        this->hpack_decoder_enabled ? 0U : this->header_block_size);
    if (result != 0)
        return http2_connection_fail(
            this, HTTP2_ERROR_INTERNAL);
    this->waiting_continuation = false;
    this->header_stream_id = 0U;
    this->header_block_size = 0U;
    this->header_end_stream = false;
    return 0;
}

/**
 * @brief Processes one complete incoming HEADERS frame.
 *
 * @param this Active connection.
 * @param frame Frame.
 * @return 0 on success or stream-local rejection; -1 on connection failure.
 */
static inline int http2_connection_process_headers(
    struct http2_connection *this, const struct http2_frame *frame) {
    struct http2_stream *stream;
    const unsigned char *fragment = NULL;
    size_t fragment_size = 0U;
    uint32_t stream_id;
    uint8_t flags;
    if (this == NULL || frame == NULL)
        return -1;
    stream_id = http2_frame_get_stream_id(frame);
    flags = http2_frame_get_flags(frame);
    if (stream_id == 0U)
        return http2_connection_fail(this, HTTP2_ERROR_PROTOCOL);
    if ((flags & HTTP2_FRAME_FLAG_PRIORITY) != 0U &&
        http2_connection_validate_priority(this, frame) != 0) {
        (void)http2_connection_write_rst_stream(
            this, stream_id, HTTP2_ERROR_PROTOCOL);
        return 0;
    }
    stream = http2_connection_find_stream(this, stream_id);
    if (stream == NULL) {
        if (this->state != HTTP2_CONNECTION_ACTIVE)
            return http2_connection_fail(this, HTTP2_ERROR_PROTOCOL);
        if ((stream_id & 1U) == 0U ||
            stream_id <= this->last_peer_stream_id)
            return http2_connection_fail(this, HTTP2_ERROR_PROTOCOL);
        stream = http2_connection_request_stream(this, stream_id);
        if (stream == NULL) {
            this->last_peer_stream_id = stream_id;
            return http2_connection_write_rst_stream(
                this, stream_id, HTTP2_ERROR_REFUSED_STREAM) == 0 ? 0 : -1;
        }
    } else if (http2_stream_get_state(stream) ==
                   HTTP2_STREAM_HALF_CLOSED_REMOTE ||
               http2_stream_terminal(stream)) {
        (void)http2_connection_write_rst_stream(
            this, stream_id, HTTP2_ERROR_STREAM_CLOSED);
        return 0;
    }
    if (http2_connection_extract_header_fragment(
            this, frame, &fragment, &fragment_size) != 0)
        return http2_connection_fail(this, HTTP2_ERROR_PROTOCOL);
    this->header_stream_id = stream_id;
    this->header_block_size = 0U;
    this->header_end_stream =
        (flags & HTTP2_FRAME_FLAG_END_STREAM) != 0U;
    if (http2_connection_append_header_block(
            this, fragment, fragment_size) != 0)
        return http2_connection_fail(
            this, HTTP2_ERROR_ENHANCE_YOUR_CALM);
    if ((flags & HTTP2_FRAME_FLAG_END_HEADERS) == 0U) {
        this->waiting_continuation = true;
        return 0;
    }
    return http2_connection_complete_headers(this, frame);
}

/**
 * @brief Processes one CONTINUATION frame for the pending header block.
 *
 * @param this Active connection.
 * @param frame Frame.
 * @return 0 on success; -1 on connection failure.
 */
static inline int http2_connection_process_continuation(
    struct http2_connection *this, const struct http2_frame *frame) {
    const unsigned char *payload;
    size_t size;
    if (this == NULL || frame == NULL || !this->waiting_continuation ||
        http2_frame_get_stream_id(frame) != this->header_stream_id)
        return http2_connection_fail(this, HTTP2_ERROR_PROTOCOL);
    payload = http2_frame_get_payload(frame);
    size = http2_frame_get_length(frame);
    if (http2_connection_append_header_block(this, payload, size) != 0)
        return http2_connection_fail(
            this, HTTP2_ERROR_ENHANCE_YOUR_CALM);
    if ((http2_frame_get_flags(frame) & HTTP2_FRAME_FLAG_END_HEADERS) == 0U)
        return 0;
    return http2_connection_complete_headers(this, frame);
}

/**
 * @brief Applies received SETTINGS and acknowledges them.
 *
 * @param this Active connection.
 * @param frame SETTINGS frame.
 * @return 0 on success; -1 on connection failure.
 */
static inline int http2_connection_process_settings(
    struct http2_connection *this, const struct http2_frame *frame) {
    const unsigned char *payload;
    size_t size;
    uint32_t old_window;
    uint32_t new_window;
    int result;
    size_t index;
    if (this == NULL || frame == NULL ||
        http2_frame_get_stream_id(frame) != 0U)
        return http2_connection_fail(this, HTTP2_ERROR_PROTOCOL);
    payload = http2_frame_get_payload(frame);
    size = http2_frame_get_length(frame);
    if ((http2_frame_get_flags(frame) & HTTP2_FRAME_FLAG_ACK) != 0U) {
        if (size != 0U || !this->local_settings_outstanding)
            return http2_connection_fail(this, HTTP2_ERROR_PROTOCOL);
        this->local_settings_outstanding = false;
        return http2_connection_notify(
            this, HTTP2_CONNECTION_EVENT_SETTINGS_ACK,
            frame, NULL, 0U) == 0 ? 0 :
            http2_connection_fail(this, HTTP2_ERROR_INTERNAL);
    }
    old_window = http2_settings_get_initial_window_size(
        &this->peer_settings);
    result = http2_settings_apply_payload(
        &this->peer_settings, payload, size);
    if (result != HTTP2_ERROR_NO_ERROR)
        return http2_connection_fail(this, (uint32_t)result);
    new_window = http2_settings_get_initial_window_size(
        &this->peer_settings);
    for (index = 0U;
         index < sizeof(this->streams) / sizeof(this->streams[0]); ++index) {
        if (http2_stream_get_identifier(&this->streams[index]) != 0U &&
            http2_stream_adjust_send_window(
                &this->streams[index],
                (int64_t)new_window - (int64_t)old_window) != 0)
            return http2_connection_fail(
                this, HTTP2_ERROR_FLOW_CONTROL);
    }
    if (http2_connection_write_frame(
            this, HTTP2_FRAME_TYPE_SETTINGS, HTTP2_FRAME_FLAG_ACK,
            0U, NULL, 0U) != 0)
        return http2_connection_fail(this, HTTP2_ERROR_INTERNAL);
    return http2_connection_notify(
        this, HTTP2_CONNECTION_EVENT_SETTINGS, frame,
        payload, size) == 0 ? 0 :
        http2_connection_fail(this, HTTP2_ERROR_INTERNAL);
}

/**
 * @brief Processes PING and emits an ACK when requested.
 *
 * @param this Active connection.
 * @param frame PING frame.
 * @return 0 on success; -1 on connection failure.
 */
static inline int http2_connection_process_ping(
    struct http2_connection *this, const struct http2_frame *frame) {
    const unsigned char *payload;
    size_t size;
    uint8_t flags;
    if (this == NULL || frame == NULL ||
        http2_frame_get_stream_id(frame) != 0U)
        return http2_connection_fail(this, HTTP2_ERROR_PROTOCOL);
    payload = http2_frame_get_payload(frame);
    size = http2_frame_get_length(frame);
    flags = http2_frame_get_flags(frame);
    if (size != 8U)
        return http2_connection_fail(this, HTTP2_ERROR_FRAME_SIZE);
    if ((flags & HTTP2_FRAME_FLAG_ACK) == 0U &&
        http2_connection_write_frame(
            this, HTTP2_FRAME_TYPE_PING, HTTP2_FRAME_FLAG_ACK,
            0U, payload, size) != 0)
        return http2_connection_fail(this, HTTP2_ERROR_INTERNAL);
    return http2_connection_notify(
        this, HTTP2_CONNECTION_EVENT_PING, frame,
        payload, size) == 0 ? 0 :
        http2_connection_fail(this, HTTP2_ERROR_INTERNAL);
}

/**
 * @brief Processes a connection or stream WINDOW_UPDATE frame.
 *
 * @param this Active connection.
 * @param frame WINDOW_UPDATE frame.
 * @return 0 on success; -1 on connection failure.
 */
static inline int http2_connection_process_window_update(
    struct http2_connection *this, const struct http2_frame *frame) {
    const unsigned char *payload;
    uint32_t increment;
    uint32_t stream_id;
    struct http2_stream *stream;
    if (this == NULL || frame == NULL ||
        http2_frame_get_length(frame) != 4U)
        return http2_connection_fail(this, HTTP2_ERROR_FRAME_SIZE);
    payload = http2_frame_get_payload(frame);
    stream_id = http2_frame_get_stream_id(frame);
    increment =
        (((uint32_t)payload[0] << 24) |
         ((uint32_t)payload[1] << 16) |
         ((uint32_t)payload[2] << 8) |
         (uint32_t)payload[3]) &
        0x7fffffffU;
    if (stream_id == 0U) {
        if (increment == 0U)
            return http2_connection_fail(
                this, HTTP2_ERROR_PROTOCOL);
        if (this->connection_send_window > 0x7fffffffU - increment)
            return http2_connection_fail(
                this, HTTP2_ERROR_FLOW_CONTROL);
        this->connection_send_window += increment;
        return http2_connection_notify(
            this, HTTP2_CONNECTION_EVENT_WINDOW_UPDATE,
            frame, payload, 4U) == 0 ? 0 :
            http2_connection_fail(this, HTTP2_ERROR_INTERNAL);
    }
    stream = http2_connection_find_stream(this, stream_id);
    if (stream == NULL)
        return stream_id <= this->last_peer_stream_id ? 0 :
            http2_connection_fail(this, HTTP2_ERROR_PROTOCOL);
    if (increment == 0U) {
        (void)http2_connection_write_rst_stream(
            this, stream_id, HTTP2_ERROR_PROTOCOL);
        return 0;
    }
    if (http2_stream_increment_send_window(stream, increment) != 0) {
        (void)http2_connection_write_rst_stream(
            this, stream_id, HTTP2_ERROR_FLOW_CONTROL);
        return 0;
    }
    return http2_connection_notify(
        this, HTTP2_CONNECTION_EVENT_WINDOW_UPDATE,
        frame, payload, 4U) == 0 ? 0 :
        http2_connection_fail(this, HTTP2_ERROR_INTERNAL);
}

/**
 * @brief Processes one DATA frame and charges both receive windows.
 *
 * @param this Active connection.
 * @param frame DATA frame.
 * @return 0 on success; -1 on connection failure.
 */
static inline int http2_connection_process_data(
    struct http2_connection *this, const struct http2_frame *frame) {
    struct http2_stream *stream;
    const unsigned char *payload;
    size_t length;
    size_t offset = 0U;
    size_t padding = 0U;
    uint32_t stream_id;
    uint8_t flags;
    if (this == NULL || frame == NULL)
        return -1;
    stream_id = http2_frame_get_stream_id(frame);
    if (stream_id == 0U)
        return http2_connection_fail(this, HTTP2_ERROR_PROTOCOL);
    stream = http2_connection_find_stream(this, stream_id);
    if (stream == NULL) {
        if (stream_id <= this->last_peer_stream_id) {
            (void)http2_connection_write_rst_stream(
                this, stream_id, HTTP2_ERROR_STREAM_CLOSED);
            return 0;
        }
        return http2_connection_fail(this, HTTP2_ERROR_PROTOCOL);
    }
    if (http2_stream_get_state(stream) ==
            HTTP2_STREAM_HALF_CLOSED_REMOTE ||
        http2_stream_terminal(stream)) {
        (void)http2_connection_write_rst_stream(
            this, stream_id, HTTP2_ERROR_STREAM_CLOSED);
        return 0;
    }
    payload = http2_frame_get_payload(frame);
    length = http2_frame_get_length(frame);
    flags = http2_frame_get_flags(frame);
    if ((uint32_t)length > this->connection_receive_window ||
        http2_stream_consume_receive_window(
            stream, (uint32_t)length) != 0)
        return http2_connection_fail(
            this, HTTP2_ERROR_FLOW_CONTROL);
    this->connection_receive_window -= (uint32_t)length;
    if ((flags & HTTP2_FRAME_FLAG_PADDED) != 0U) {
        if (length == 0U)
            return http2_connection_fail(this, HTTP2_ERROR_PROTOCOL);
        padding = payload[offset++];
        if (padding > length - offset)
            return http2_connection_fail(this, HTTP2_ERROR_PROTOCOL);
    }
    if ((flags & HTTP2_FRAME_FLAG_END_STREAM) != 0U &&
        http2_stream_receive_end_stream(stream) != 0) {
        (void)http2_connection_write_rst_stream(
            this, stream_id, HTTP2_ERROR_STREAM_CLOSED);
        return 0;
    }
    return http2_connection_notify(
        this, HTTP2_CONNECTION_EVENT_DATA, frame,
        payload + offset, length - offset - padding) == 0 ? 0 :
        http2_connection_fail(this, HTTP2_ERROR_INTERNAL);
}

/**
 * @brief Processes RST_STREAM and releases the stream slot.
 *
 * @param this Active connection.
 * @param frame RST_STREAM frame.
 * @return 0 on success; -1 on connection failure.
 */
static inline int http2_connection_process_rst_stream(
    struct http2_connection *this, const struct http2_frame *frame) {
    struct http2_stream *stream;
    uint32_t stream_id;
    if (this == NULL || frame == NULL ||
        http2_frame_get_length(frame) != 4U)
        return http2_connection_fail(this, HTTP2_ERROR_FRAME_SIZE);
    stream_id = http2_frame_get_stream_id(frame);
    if (stream_id == 0U)
        return http2_connection_fail(this, HTTP2_ERROR_PROTOCOL);
    stream = http2_connection_find_stream(this, stream_id);
    if (stream == NULL)
        return stream_id <= this->last_peer_stream_id ? 0 :
            http2_connection_fail(this, HTTP2_ERROR_PROTOCOL);
    (void)http2_stream_reset(stream);
    if (http2_connection_notify(
            this, HTTP2_CONNECTION_EVENT_RST_STREAM, frame,
            http2_frame_get_payload(frame),
            http2_frame_get_length(frame)) != 0)
        return http2_connection_fail(this, HTTP2_ERROR_INTERNAL);
    (void)http2_connection_release_stream(this, stream);
    return 0;
}

/**
 * @brief Processes GOAWAY and enters draining state.
 *
 * @param this Active connection.
 * @param frame GOAWAY frame.
 * @return 0 on success; -1 on connection failure.
 */
static inline int http2_connection_process_goaway(
    struct http2_connection *this, const struct http2_frame *frame) {
    const unsigned char *payload;
    size_t size;
    if (this == NULL || frame == NULL ||
        http2_frame_get_stream_id(frame) != 0U)
        return http2_connection_fail(this, HTTP2_ERROR_PROTOCOL);
    size = http2_frame_get_length(frame);
    if (size < 8U)
        return http2_connection_fail(this, HTTP2_ERROR_FRAME_SIZE);
    payload = http2_frame_get_payload(frame);
    this->goaway_last_stream_id =
        (((uint32_t)payload[0] << 24) |
         ((uint32_t)payload[1] << 16) |
         ((uint32_t)payload[2] << 8) |
         (uint32_t)payload[3]) &
        0x7fffffffU;
    this->goaway_error_code =
        ((uint32_t)payload[4] << 24) |
        ((uint32_t)payload[5] << 16) |
        ((uint32_t)payload[6] << 8) |
        (uint32_t)payload[7];
    this->state = HTTP2_CONNECTION_DRAINING;
    return http2_connection_notify(
        this, HTTP2_CONNECTION_EVENT_GOAWAY, frame,
        payload, size) == 0 ? 0 :
        http2_connection_fail(this, HTTP2_ERROR_INTERNAL);
}

/**
 * @brief Processes one complete frame after global continuation validation.
 *
 * @param this Active or draining connection.
 * @param frame Frame.
 * @return 0 on success; -1 on connection failure.
 */
static inline int http2_connection_process_frame(
    struct http2_connection *this, const struct http2_frame *frame) {
    uint8_t type;
    if (this == NULL || frame == NULL)
        return -1;
    type = http2_frame_get_type(frame);
    if (this->waiting_continuation &&
        type != HTTP2_FRAME_TYPE_CONTINUATION)
        return http2_connection_fail(this, HTTP2_ERROR_PROTOCOL);
    switch (type) {
    case HTTP2_FRAME_TYPE_DATA:
        return http2_connection_process_data(this, frame);
    case HTTP2_FRAME_TYPE_HEADERS:
        return http2_connection_process_headers(this, frame);
    case HTTP2_FRAME_TYPE_PRIORITY:
        if (http2_frame_get_stream_id(frame) == 0U)
            return http2_connection_fail(
                this, HTTP2_ERROR_PROTOCOL);
        if (http2_frame_get_length(frame) != 5U)
            return http2_connection_fail(
                this, HTTP2_ERROR_FRAME_SIZE);
        if (http2_connection_validate_priority(this, frame) != 0) {
            (void)http2_connection_write_rst_stream(
                this, http2_frame_get_stream_id(frame),
                HTTP2_ERROR_PROTOCOL);
        }
        return 0;
    case HTTP2_FRAME_TYPE_RST_STREAM:
        return http2_connection_process_rst_stream(this, frame);
    case HTTP2_FRAME_TYPE_SETTINGS:
        return http2_connection_process_settings(this, frame);
    case HTTP2_FRAME_TYPE_PUSH_PROMISE:
        return http2_connection_fail(this, HTTP2_ERROR_PROTOCOL);
    case HTTP2_FRAME_TYPE_PING:
        return http2_connection_process_ping(this, frame);
    case HTTP2_FRAME_TYPE_GOAWAY:
        return http2_connection_process_goaway(this, frame);
    case HTTP2_FRAME_TYPE_WINDOW_UPDATE:
        return http2_connection_process_window_update(this, frame);
    case HTTP2_FRAME_TYPE_CONTINUATION:
        return http2_connection_process_continuation(this, frame);
    default:
        return http2_connection_notify(
            this, HTTP2_CONNECTION_EVENT_UNKNOWN, frame,
            http2_frame_get_payload(frame),
            http2_frame_get_length(frame)) == 0 ? 0 :
            http2_connection_fail(this, HTTP2_ERROR_INTERNAL);
    }
}

/**
 * @brief Consumes the 24-byte client connection preface incrementally.
 *
 * @param this Waiting connection.
 * @param data Input bytes.
 * @param size Input size.
 * @param consumed Output prefix byte count.
 * @return 0 on success; -1 on protocol mismatch.
 */
static inline int http2_connection_consume_preface(
    struct http2_connection *this, const unsigned char *data,
    size_t size, size_t *consumed) {
    size_t take;
    if (consumed != NULL)
        *consumed = 0U;
    if (this == NULL || (data == NULL && size != 0U))
        return -1;
    take = sizeof(this->preface) - this->preface_size;
    if (take > size)
        take = size;
    if (take != 0U)
        memcpy(this->preface + this->preface_size, data, take);
    this->preface_size += take;
    if (this->preface_size != 0U &&
        memcmp(
            this->preface, HTTP2_CONNECTION_PREFACE,
            this->preface_size) != 0)
        return http2_connection_fail(this, HTTP2_ERROR_PROTOCOL);
    if (this->preface_size == sizeof(this->preface))
        this->state = HTTP2_CONNECTION_ACTIVE;
    if (consumed != NULL)
        *consumed = take;
    return 0;
}

/**
 * @brief Feeds plaintext bytes through preface and frame parsing.
 *
 * @param this Started connection.
 * @param data Plaintext bytes.
 * @param size Byte count.
 * @return 0 when all input is accepted; -1 on protocol or sink failure.
 */
static inline int http2_connection_feed(
    struct http2_connection *this, const void *data, size_t size) {
    const unsigned char *bytes = data;
    size_t offset = 0U;
    if (this == NULL || (data == NULL && size != 0U))
        return -1;
    if (this->state == HTTP2_CONNECTION_INITIALIZED ||
        this->state == HTTP2_CONNECTION_CLOSED ||
        this->state == HTTP2_CONNECTION_ERROR)
        return -1;
    if (this->state == HTTP2_CONNECTION_WAIT_PREFACE) {
        size_t consumed = 0U;
        if (http2_connection_consume_preface(
                this, bytes, size, &consumed) != 0)
            return -1;
        offset += consumed;
    }
    while (offset < size &&
           (this->state == HTTP2_CONNECTION_ACTIVE ||
            this->state == HTTP2_CONNECTION_DRAINING)) {
        struct http2_frame frame;
        size_t consumed = 0U;
        int result = http2_frame_parser_feed(
            &this->parser, bytes + offset, size - offset, &consumed);
        offset += consumed;
        if (result < 0)
            return http2_connection_fail(
                this, HTTP2_ERROR_FRAME_SIZE);
        if (result == 0)
            break;
        if (http2_frame_parser_take(&this->parser, &frame) != 0)
            return http2_connection_fail(
                this, HTTP2_ERROR_INTERNAL);
        if (http2_connection_process_frame(this, &frame) != 0)
            return -1;
    }
    return this->state == HTTP2_CONNECTION_ERROR ? -1 : 0;
}

/**
 * @brief Starts the server connection preface.
 *
 * @param this Initialized connection.
 * @return 0 on success; -1 for invalid state or sink failure.
 */
static inline int http2_connection_start(struct http2_connection *this) {
    unsigned char payload[36];
    size_t size = 0U;
    if (this == NULL || this->state != HTTP2_CONNECTION_INITIALIZED)
        return -1;
    if (http2_settings_serialize_payload(
            &this->local_settings, payload, sizeof(payload), &size) != 0 ||
        http2_connection_write_frame(
            this, HTTP2_FRAME_TYPE_SETTINGS, 0U, 0U,
            payload, size) != 0)
        return -1;
    this->local_settings_outstanding = true;
    this->state = HTTP2_CONNECTION_WAIT_PREFACE;
    return 0;
}

#endif
