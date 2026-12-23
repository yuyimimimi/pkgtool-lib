/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http2_connection_smoke.c
 * @brief Verifies HTTP/2 preface, SETTINGS, stream states, ACKs and connection errors.
 * @note HPACK decoding and ALPN registration intentionally remain outside this test.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "http2_connection.h"

struct sink_buffer {
    unsigned char data[512];
    size_t size;
};

struct event_buffer {
    size_t settings;
    size_t settings_ack;
    size_t headers;
    size_t data;
    size_t rst_stream;
    size_t goaway;
    size_t ping;
    size_t decoded_headers;
    char last_name[32];
    char last_value[64];
    unsigned char header_block[32];
    size_t header_block_size;
};

/**
 * @brief Captures serialized HTTP/2 output.
 *
 * @param context Sink buffer.
 * @param connection Connection.
 * @param data Output bytes.
 * @param size Byte count.
 * @return 0 on success; -1 on overflow.
 */
static int sink_callback(
    void *context, struct http2_connection *connection,
    const void *data, size_t size) {
    struct sink_buffer *sink = context;
    (void)connection;
    if (sink == NULL || size > sizeof(sink->data) - sink->size)
        return -1;
    memcpy(sink->data + sink->size, data, size);
    sink->size += size;
    return 0;
}

/**
 * @brief Captures validated HTTP/2 events.
 *
 * @param context Event buffer.
 * @param connection Connection.
 * @param event Event kind.
 * @param frame Related frame.
 * @param data Event payload.
 * @param size Payload size.
 * @return Always returns 0.
 */
static int event_callback(
    void *context, struct http2_connection *connection,
    enum http2_connection_event event, const struct http2_frame *frame,
    const unsigned char *data, size_t size) {
    struct event_buffer *events = context;
    (void)connection;
    (void)frame;
    if (events == NULL)
        return -1;
    switch (event) {
    case HTTP2_CONNECTION_EVENT_SETTINGS:
        events->settings += 1U;
        break;
    case HTTP2_CONNECTION_EVENT_SETTINGS_ACK:
        events->settings_ack += 1U;
        break;
    case HTTP2_CONNECTION_EVENT_HEADERS:
        events->headers += 1U;
        if (data != NULL && size <= sizeof(events->header_block)) {
            memcpy(events->header_block, data, size);
            events->header_block_size = size;
        }
        break;
    case HTTP2_CONNECTION_EVENT_DATA:
        events->data += 1U;
        break;
    case HTTP2_CONNECTION_EVENT_RST_STREAM:
        events->rst_stream += 1U;
        break;
    case HTTP2_CONNECTION_EVENT_GOAWAY:
        events->goaway += 1U;
        break;
    case HTTP2_CONNECTION_EVENT_PING:
        events->ping += 1U;
        break;
    default:
        break;
    }
    return 0;
}

/**
 * @brief Captures one decoded HPACK header field.
 *
 * @param context Event buffer.
 * @param name Name.
 * @param name_length Name length.
 * @param value Value.
 * @param value_length Value length.
 * @param sensitive Sensitive flag.
 * @return 0 on success; -1 on overflow.
 */
static int header_callback(
    void *context, const char *name, size_t name_length,
    const char *value, size_t value_length, int sensitive) {
    struct event_buffer *events = context;
    (void)sensitive;
    if (events == NULL || name_length >= sizeof(events->last_name) ||
        value_length >= sizeof(events->last_value))
        return -1;
    memcpy(events->last_name, name, name_length);
    events->last_name[name_length] = '\0';
    memcpy(events->last_value, value, value_length);
    events->last_value[value_length] = '\0';
    events->decoded_headers += 1U;
    return 0;
}

/**
 * @brief Builds one HTTP/2 frame in a test buffer.
 *
 * @param output Destination.
 * @param capacity Destination capacity.
 * @param type Frame type.
 * @param flags Frame flags.
 * @param stream_id Stream id.
 * @param payload Payload.
 * @param size Payload size.
 * @return Encoded byte count, or zero on invalid input.
 */
static size_t make_frame(
    unsigned char *output, size_t capacity, uint8_t type, uint8_t flags,
    uint32_t stream_id, const void *payload, size_t size) {
    const unsigned char *bytes = payload;
    if (output == NULL || capacity < 9U + size ||
        size > 0x00ffffffU || stream_id > 0x7fffffffU)
        return 0U;
    output[0] = (unsigned char)((size >> 16) & 0xffU);
    output[1] = (unsigned char)((size >> 8) & 0xffU);
    output[2] = (unsigned char)(size & 0xffU);
    output[3] = type;
    output[4] = flags;
    output[5] = (unsigned char)((stream_id >> 24) & 0x7fU);
    output[6] = (unsigned char)((stream_id >> 16) & 0xffU);
    output[7] = (unsigned char)((stream_id >> 8) & 0xffU);
    output[8] = (unsigned char)(stream_id & 0xffU);
    if (size != 0U)
        memcpy(output + 9U, bytes, size);
    return 9U + size;
}

/**
 * @brief Fails one connection assertion.
 *
 * @param message Failure label.
 * @param line Source line.
 * @return Always returns 1.
 */
static int fail(const char *message, int line) {
    fprintf(stderr, "http2_connection_smoke:%d: %s\n", line, message);
    return 1;
}

/**
 * @brief Starts one connection and consumes the client preface.
 *
 * @param connection Connection.
 * @return 0 on success; -1 on failure.
 */
static int consume_preface(struct http2_connection *connection) {
    static const char preface[] = HTTP2_CONNECTION_PREFACE;
    if (http2_connection_feed(connection, preface, 10U) != 0 ||
        http2_connection_feed(
            connection, preface + 10U,
            sizeof(preface) - 1U - 10U) != 0)
        return -1;
    return http2_connection_get_state(connection) ==
        HTTP2_CONNECTION_ACTIVE ? 0 : -1;
}

/**
 * @brief Runs the HTTP/2 connection-core acceptance test.
 *
 * @return 0 on success; 1 on failure.
 */
int main(void) {
    static const unsigned char peer_settings[] = {
        0x00, 0x03, 0x00, 0x00, 0x00, 0x08,
        0x00, 0x04, 0x00, 0x00, 0x20, 0x00
    };
    static const unsigned char ping_payload[8] = {
        1U, 2U, 3U, 4U, 5U, 6U, 7U, 8U
    };
    static const unsigned char headers_payload[] = {
        0x82U, 0x86U, 0x84U,
        0x41U, 0x07U, 'a', 'p', 'i', '.', 'c', 'o', 'm'
    };
    static const unsigned char continuation_payload[] = {
        'o', 'o', 0x03U, 'b', 'a', 'r'
    };
    struct sink_buffer *sink;
    struct event_buffer *events;
    struct http2_connection *connection;
    struct http2_stream *pushed;
    unsigned char frame[128];
    size_t frame_size;
    if ((sink = calloc(1U, sizeof(*sink))) == NULL ||
        (events = calloc(1U, sizeof(*events))) == NULL ||
        (connection = calloc(1U, sizeof(*connection))) == NULL)
        return fail("allocation", __LINE__);
    if (http2_connection_init(
            connection, sink_callback, sink,
            event_callback, events) != 0 ||
        http2_connection_enable_hpack_decoder(
            connection, header_callback, events) != 0 ||
        http2_connection_start(connection) != 0 ||
        sink->size < 9U || sink->data[3] != HTTP2_FRAME_TYPE_SETTINGS ||
        sink->data[0] != 0U || sink->data[1] != 0U ||
        sink->data[2] != 36U)
        return fail("initial settings", __LINE__);
    sink->size = 0U;
    if (consume_preface(connection) != 0)
        return fail("preface", __LINE__);
    frame_size = make_frame(
        frame, sizeof(frame), HTTP2_FRAME_TYPE_SETTINGS, 0U, 0U,
        peer_settings, sizeof(peer_settings));
    if (frame_size == 0U ||
        http2_connection_feed(connection, frame, 5U) != 0 ||
        http2_connection_feed(
            connection, frame + 5U, frame_size - 5U) != 0 ||
        sink->size != 9U || sink->data[3] != HTTP2_FRAME_TYPE_SETTINGS ||
        sink->data[4] != HTTP2_FRAME_FLAG_ACK ||
        events->settings != 1U)
        return fail("settings and ack", __LINE__);
    sink->size = 0U;
    frame_size = make_frame(
        frame, sizeof(frame), HTTP2_FRAME_TYPE_PING, 0U, 0U,
        ping_payload, sizeof(ping_payload));
    if (frame_size == 0U ||
        http2_connection_feed(
            connection, frame, frame_size) != 0 ||
        sink->size != 17U ||
        memcmp(sink->data + 9U, ping_payload, sizeof(ping_payload)) != 0 ||
        sink->data[4] != HTTP2_FRAME_FLAG_ACK ||
        events->ping != 1U)
        return fail("ping ack", __LINE__);
    sink->size = 0U;
    frame_size = make_frame(
        frame, sizeof(frame), HTTP2_FRAME_TYPE_HEADERS,
        HTTP2_FRAME_FLAG_END_STREAM | HTTP2_FRAME_FLAG_END_HEADERS,
        1U, headers_payload, sizeof(headers_payload));
    if (frame_size == 0U ||
        http2_connection_feed(
            connection, frame, frame_size) != 0 ||
        events->headers != 1U ||
        events->decoded_headers != 4U ||
        strcmp(events->last_name, ":authority") != 0 ||
        strcmp(events->last_value, "api.com") != 0 ||
        http2_connection_get_hpack_dynamic_entry_count(connection) != 1U ||
        http2_connection_get_stream_state(connection, 1U) !=
            HTTP2_STREAM_HALF_CLOSED_REMOTE)
        return fail("headers stream", __LINE__);
    frame_size = make_frame(
        frame, sizeof(frame), HTTP2_FRAME_TYPE_DATA, 0U,
        1U, "x", 1U);
    if (frame_size == 0U ||
        http2_connection_feed(
            connection, frame, frame_size) != 0 ||
        sink->size != 13U ||
        sink->data[3] != HTTP2_FRAME_TYPE_RST_STREAM)
        return fail("closed stream data", __LINE__);
    sink->size = 0U;
    frame_size = make_frame(
        frame, sizeof(frame), HTTP2_FRAME_TYPE_HEADERS, 0U,
        3U, "\x00\x03" "f", 3U);
    if (frame_size == 0U ||
        http2_connection_feed(
            connection, frame, frame_size) != 0)
        return fail("continued headers", __LINE__);
    frame_size = make_frame(
        frame, sizeof(frame), HTTP2_FRAME_TYPE_CONTINUATION,
        HTTP2_FRAME_FLAG_END_HEADERS, 3U,
        continuation_payload, sizeof(continuation_payload));
    if (frame_size == 0U ||
        http2_connection_feed(
            connection, frame, frame_size) != 0 ||
        events->headers != 2U ||
        events->decoded_headers != 5U ||
        strcmp(events->last_name, "foo") != 0 ||
        strcmp(events->last_value, "bar") != 0)
        return fail("continuation", __LINE__);
    frame_size = make_frame(
        frame, sizeof(frame), HTTP2_FRAME_TYPE_RST_STREAM, 0U,
        3U, "\x00\x00\x00\x08", 4U);
    if (frame_size == 0U ||
        http2_connection_feed(
            connection, frame, frame_size) != 0 ||
        events->rst_stream != 1U ||
        http2_connection_get_active_stream_count(connection) != 1U)
        return fail("rst stream", __LINE__);
    pushed = http2_connection_request_server_stream(connection);
    if (pushed == NULL ||
        http2_stream_get_identifier(pushed) != 2U ||
        http2_connection_get_stream_state(connection, 2U) !=
            HTTP2_STREAM_RESERVED_LOCAL ||
        http2_connection_send_headers(connection, 2U) != 0 ||
        http2_connection_get_stream_state(connection, 2U) !=
            HTTP2_STREAM_HALF_CLOSED_REMOTE ||
        http2_connection_send_end_stream(connection, 2U) != 0 ||
        http2_connection_get_stream_state(connection, 2U) !=
            HTTP2_STREAM_CLOSED ||
        http2_connection_release_stream_id(connection, 2U) != 0 ||
        http2_connection_get_active_stream_count(connection) != 1U)
        return fail("server push stream transitions", __LINE__);
    frame_size = make_frame(
        frame, sizeof(frame), HTTP2_FRAME_TYPE_GOAWAY, 0U,
        0U, "\x00\x00\x00\x03\x00\x00\x00\x00", 8U);
    if (frame_size == 0U ||
        http2_connection_feed(
            connection, frame, frame_size) != 0 ||
        events->goaway != 1U ||
        http2_connection_get_state(connection) !=
            HTTP2_CONNECTION_DRAINING)
        return fail("goaway", __LINE__);
    if (http2_connection_release(connection) != 0)
        return fail("release", __LINE__);
    free(connection);
    free(events);
    free(sink);
    return 0;
}
