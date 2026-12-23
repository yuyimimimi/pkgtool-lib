/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http2_connection_error_smoke.c
 * @brief Verifies HTTP/2 connection-error and continuation-interleaving rejection.
 * @note Each case uses a fresh connection so one terminal error cannot mask another.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "http2_connection.h"

struct sink_buffer {
    unsigned char data[128];
    size_t size;
};

/**
 * @brief Captures serialized error frames.
 *
 * @param context Sink buffer.
 * @param connection Connection.
 * @param data Bytes.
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
 * @brief Accepts decoded header fields for compression-error testing.
 *
 * @param context Unused context.
 * @param name Name.
 * @param name_length Name length.
 * @param value Value.
 * @param value_length Value length.
 * @param sensitive Sensitive flag.
 * @return Always returns 0.
 */
static int header_callback(
    void *context, const char *name, size_t name_length,
    const char *value, size_t value_length, int sensitive) {
    (void)context;
    (void)name;
    (void)name_length;
    (void)value;
    (void)value_length;
    (void)sensitive;
    return 0;
}

/**
 * @brief Builds one test frame.
 *
 * @param output Destination.
 * @param type Frame type.
 * @param flags Frame flags.
 * @param stream_id Stream id.
 * @param payload Payload.
 * @param size Payload size.
 * @return Encoded byte count.
 */
static size_t make_frame(
    unsigned char *output, uint8_t type, uint8_t flags, uint32_t stream_id,
    const void *payload, size_t size) {
    if (output == NULL || size > 0x00ffffffU)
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
        memcpy(output + 9U, payload, size);
    return 9U + size;
}

/**
 * @brief Fails one error-path assertion.
 *
 * @param message Failure label.
 * @param line Source line.
 * @return Always returns 1.
 */
static int fail(const char *message, int line) {
    fprintf(stderr, "http2_connection_error_smoke:%d: %s\n", line, message);
    return 1;
}

/**
 * @brief Initializes one active connection and clears its initial SETTINGS output.
 *
 * @param connection Connection.
 * @param sink Sink buffer.
 * @return 0 on success; -1 on failure.
 */
static int start_connection(
    struct http2_connection *connection, struct sink_buffer *sink,
    int enable_hpack) {
    static const char preface[] = HTTP2_CONNECTION_PREFACE;
    if (http2_connection_init(
            connection, sink_callback, sink, NULL, NULL) != 0 ||
        (enable_hpack &&
         http2_connection_enable_hpack_decoder(
             connection, header_callback, NULL) != 0) ||
        http2_connection_start(connection) != 0 ||
        http2_connection_feed(
            connection, preface, sizeof(preface) - 1U) != 0)
        return -1;
    sink->size = 0U;
    return 0;
}

/**
 * @brief Verifies that even client stream ids fail with GOAWAY PROTOCOL_ERROR.
 *
 * @param connection Connection.
 * @param sink Sink buffer.
 * @param frame Frame buffer.
 * @return 0 on success; 1 on failure.
 */
static int reject_even_stream(
    struct http2_connection *connection, struct sink_buffer *sink,
    unsigned char *frame) {
    size_t size;
    if (start_connection(connection, sink, 0) != 0)
        return fail("start even case", __LINE__);
    size = make_frame(
        frame, HTTP2_FRAME_TYPE_HEADERS,
        HTTP2_FRAME_FLAG_END_HEADERS, 2U, "x", 1U);
    if (size == 0U ||
        http2_connection_feed(connection, frame, size) == 0 ||
        sink->size < 17U ||
        sink->data[3] != HTTP2_FRAME_TYPE_GOAWAY ||
        sink->data[13] != 0U || sink->data[14] != 0U ||
        sink->data[15] != 0U ||
        sink->data[16] != HTTP2_ERROR_PROTOCOL)
        return fail("even stream", __LINE__);
    return 0;
}

/**
 * @brief Verifies that a non-CONTINUATION frame cannot interrupt a header block.
 *
 * @param connection Connection.
 * @param sink Sink buffer.
 * @param frame Frame buffer.
 * @return 0 on success; 1 on failure.
 */
static int reject_continuation_interleave(
    struct http2_connection *connection, struct sink_buffer *sink,
    unsigned char *frame) {
    size_t size;
    static const unsigned char ping[8] = { 0U };
    if (start_connection(connection, sink, 0) != 0)
        return fail("start continuation case", __LINE__);
    size = make_frame(
        frame, HTTP2_FRAME_TYPE_HEADERS, 0U, 1U, "abc", 3U);
    if (size == 0U ||
        http2_connection_feed(connection, frame, size) != 0)
        return fail("partial headers", __LINE__);
    size = make_frame(
        frame, HTTP2_FRAME_TYPE_PING, 0U, 0U,
        ping, sizeof(ping));
    if (size == 0U ||
        http2_connection_feed(connection, frame, size) == 0 ||
        sink->size < 17U ||
        sink->data[3] != HTTP2_FRAME_TYPE_GOAWAY ||
        sink->data[16] != HTTP2_ERROR_PROTOCOL)
        return fail("continuation interleave", __LINE__);
    return 0;
}

/**
 * @brief Verifies invalid HPACK terminates the connection with COMPRESSION_ERROR.
 *
 * @param connection Connection.
 * @param sink Sink buffer.
 * @param frame Frame buffer.
 * @return 0 on success; 1 on failure.
 */
static int reject_invalid_hpack(
    struct http2_connection *connection, struct sink_buffer *sink,
    unsigned char *frame) {
    size_t size;
    if (start_connection(connection, sink, 1) != 0)
        return fail("start hpack case", __LINE__);
    size = make_frame(
        frame, HTTP2_FRAME_TYPE_HEADERS,
        HTTP2_FRAME_FLAG_END_HEADERS, 1U, "\x80", 1U);
    if (size == 0U ||
        http2_connection_feed(connection, frame, size) == 0 ||
        sink->size < 17U ||
        sink->data[3] != HTTP2_FRAME_TYPE_GOAWAY ||
        sink->data[16] != HTTP2_ERROR_COMPRESSION)
        return fail("invalid hpack", __LINE__);
    return 0;
}

/**
 * @brief Runs independent protocol-error cases.
 *
 * @return 0 on success; 1 on failure.
 */
int main(void) {
    struct sink_buffer sink;
    struct http2_connection connection;
    unsigned char frame[64];
    memset(&sink, 0, sizeof(sink));
    if (reject_even_stream(&connection, &sink, frame) != 0 ||
        http2_connection_release(&connection) != 0)
        return 1;
    memset(&sink, 0, sizeof(sink));
    if (reject_continuation_interleave(&connection, &sink, frame) != 0 ||
        http2_connection_release(&connection) != 0)
        return 1;
    memset(&sink, 0, sizeof(sink));
    if (reject_invalid_hpack(&connection, &sink, frame) != 0 ||
        http2_connection_release(&connection) != 0)
        return 1;
    return 0;
}
