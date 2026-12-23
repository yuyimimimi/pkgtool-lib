/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http2_cleartext_smoke.c
 * @brief Verifies one h2c prior-knowledge request over a plaintext listener.
 * @note HTTP/1.1 Upgrade and automatic cleartext protocol sniffing are not used.
 */
#define _POSIX_C_SOURCE 200809L

#include <arpa/inet.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#include "http2_frame_parser.h"
#include "http2_hpack_decoder.h"
#include "http_server.h"

struct response_capture {
    char status[16];
    char content_type[64];
};

/**
 * @brief Fails one h2c smoke stage.
 *
 * @param message Stage.
 * @param line Source line.
 * @return Always returns 1.
 */
static int fail(const char *message, int line) {
    fprintf(stderr, "http2_cleartext_smoke:%d: %s\n", line, message);
    return 1;
}

/**
 * @brief Connects one loopback TCP client.
 *
 * @param port Destination port.
 * @return Connected socket or -1.
 */
static int connect_client(uint16_t port) {
    struct sockaddr_in address;
    struct timeval timeout = {3, 0};
    int socket_handle = socket(AF_INET, SOCK_STREAM, 0);
    if (socket_handle < 0)
        return -1;
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(0x7f000001U);
    if (connect(
            socket_handle, (const struct sockaddr *)&address,
            sizeof(address)) != 0) {
        (void)close(socket_handle);
        return -1;
    }
    (void)setsockopt(
        socket_handle, SOL_SOCKET, SO_RCVTIMEO,
        &timeout, sizeof(timeout));
    (void)setsockopt(
        socket_handle, SOL_SOCKET, SO_SNDTIMEO,
        &timeout, sizeof(timeout));
    return socket_handle;
}

/**
 * @brief Builds one HTTP/2 frame.
 *
 * @param output Destination.
 * @param type Frame type.
 * @param flags Flags.
 * @param stream_id Stream id.
 * @param payload Payload.
 * @param size Payload size.
 * @return Encoded byte count.
 */
static size_t make_frame(
    unsigned char *output, uint8_t type, uint8_t flags,
    uint32_t stream_id, const void *payload, size_t size) {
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
 * @brief Sends all bytes to one socket.
 *
 * @param socket_handle Socket.
 * @param data Bytes.
 * @param size Byte count.
 * @return 0 on success; -1 on failure.
 */
static int send_all(
    int socket_handle, const void *data, size_t size) {
    const unsigned char *bytes = data;
    size_t sent = 0U;
    while (sent < size) {
        ssize_t result = send(
            socket_handle, bytes + sent, size - sent,
            MSG_NOSIGNAL);
        if (result <= 0)
            return -1;
        sent += (size_t)result;
    }
    return 0;
}

/**
 * @brief Sends one HTTP/2 frame.
 *
 * @param socket_handle Socket.
 * @param type Type.
 * @param flags Flags.
 * @param stream_id Stream id.
 * @param payload Payload.
 * @param size Payload size.
 * @return 0 on success; -1 on failure.
 */
static int send_frame(
    int socket_handle, uint8_t type, uint8_t flags,
    uint32_t stream_id, const void *payload, size_t size) {
    unsigned char frame[
        CONFIG_PKGTOOL_HTTP_SERVER_HTTP2_MAX_FRAME_SIZE + 9U];
    size_t frame_size = make_frame(
        frame, type, flags, stream_id, payload, size);
    return frame_size == 0U ? -1 :
        send_all(socket_handle, frame, frame_size);
}

/**
 * @brief Reads one complete frame.
 *
 * @param socket_handle Socket.
 * @param parser Parser.
 * @param frame Output frame.
 * @return 0 on success; -1 on failure.
 */
static int read_frame(
    int socket_handle, struct http2_frame_parser *parser,
    struct http2_frame *frame) {
    unsigned char byte;
    while (!http2_frame_parser_ready(parser)) {
        ssize_t result = recv(socket_handle, &byte, 1U, 0);
        size_t consumed = 0U;
        if (result != 1 ||
            http2_frame_parser_feed(
                parser, &byte, 1U, &consumed) < 0 ||
            consumed != 1U) {
            if (result == 1)
                fprintf(
                    stderr, "h2c frame byte=0x%02x\n",
                    (unsigned int)byte);
            return -1;
        }
    }
    return http2_frame_parser_take(parser, frame);
}

/**
 * @brief Captures response pseudo/regular headers.
 *
 * @param context Capture.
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
    struct response_capture *capture = context;
    (void)sensitive;
    if (name_length == 7U && memcmp(name, ":status", 7U) == 0 &&
        value_length < sizeof(capture->status)) {
        memcpy(capture->status, value, value_length);
        capture->status[value_length] = '\0';
    } else if (name_length == 12U &&
               memcmp(name, "content-type", 12U) == 0 &&
               value_length < sizeof(capture->content_type)) {
        memcpy(capture->content_type, value, value_length);
        capture->content_type[value_length] = '\0';
    }
    return 0;
}

/**
 * @brief Handles GET /h2c.
 *
 * @param context Unused.
 * @param exchange Exchange.
 */
static void h2c_hook(void *context, struct http_exchange *exchange) {
    static const char body[] = "h2c-ok";
    (void)context;
    (void)http_exchange_set_response(
        exchange, 200, "text/plain", body, sizeof(body) - 1U);
}

/**
 * @brief Waits for all sessions/exchanges to close.
 *
 * @param server Server.
 * @return 0 on success; -1 on timeout.
 */
static int wait_for_idle(struct http_server *server) {
    struct timespec delay = {0, 10000000L};
    size_t attempt;
    for (attempt = 0U; attempt < 200U; ++attempt) {
        if (http_server_get_exchange_count(server) == 0U &&
            http_server_get_session_count(server) == 0U)
            return 0;
        (void)nanosleep(&delay, NULL);
    }
    return -1;
}

/**
 * @brief Performs one h2c prior-knowledge request.
 *
 * @param port Server port.
 * @return 0 on success; -1 on failure.
 */
static int request_h2c(uint16_t port) {
    static const char preface[] = HTTP2_CONNECTION_PREFACE;
    static const unsigned char request_block[] = {
        0x82U, 0x86U, 0x04U, 0x04U, '/', 'h', '2', 'c'
    };
    struct http2_frame_parser parser;
    struct http2_hpack_decoder decoder;
    struct response_capture capture;
    unsigned char frame_buffer[64];
    unsigned char body[32];
    size_t frame_size;
    size_t body_size = 0U;
    size_t frames = 0U;
    bool headers_seen = false;
    int socket_handle = -1;
    int result = -1;
    const char *stage = "initialize";
    memset(&parser, 0, sizeof(parser));
    memset(&decoder, 0, sizeof(decoder));
    memset(&capture, 0, sizeof(capture));
    if (http2_frame_parser_init(&parser) != 0 ||
        http2_hpack_decoder_init(
            &decoder, header_callback, &capture,
            4096U, 65536U) != 0)
        goto cleanup;
    stage = "connect";
    socket_handle = connect_client(port);
    if (socket_handle < 0 ||
        send_all(
            socket_handle, preface,
            sizeof(preface) - 1U) != 0 ||
        send_frame(
            socket_handle, HTTP2_FRAME_TYPE_SETTINGS,
            0U, 0U, NULL, 0U) != 0)
        goto cleanup;
    frame_size = make_frame(
        frame_buffer, HTTP2_FRAME_TYPE_HEADERS,
        HTTP2_FRAME_FLAG_END_STREAM | HTTP2_FRAME_FLAG_END_HEADERS,
        1U, request_block, sizeof(request_block));
    if (frame_size == 0U ||
        send_all(socket_handle, frame_buffer, frame_size) != 0)
        goto cleanup;
    stage = "response";
    for (;;) {
        struct http2_frame frame;
        const unsigned char *payload;
        uint8_t type;
        uint8_t flags;
        uint32_t stream_id;
        if (++frames > 64U ||
            read_frame(socket_handle, &parser, &frame) != 0) {
            fprintf(
                stderr,
                "h2c read failed frames=%llu errno=%d\n",
                (unsigned long long)frames, errno);
            goto cleanup;
        }
        type = http2_frame_get_type(&frame);
        flags = http2_frame_get_flags(&frame);
        stream_id = http2_frame_get_stream_id(&frame);
        payload = http2_frame_get_payload(&frame);
        if (type == HTTP2_FRAME_TYPE_SETTINGS &&
            (flags & HTTP2_FRAME_FLAG_ACK) == 0U) {
            if (send_frame(
                    socket_handle, HTTP2_FRAME_TYPE_SETTINGS,
                    HTTP2_FRAME_FLAG_ACK, 0U, NULL, 0U) != 0)
                goto cleanup;
            continue;
        }
        if (stream_id != 1U)
            continue;
        if (type == HTTP2_FRAME_TYPE_HEADERS) {
            if ((flags & HTTP2_FRAME_FLAG_END_HEADERS) == 0U ||
                http2_hpack_decoder_decode(
                    &decoder, payload,
                    http2_frame_get_length(&frame)) != 0)
                goto cleanup;
            headers_seen = true;
        } else if (type == HTTP2_FRAME_TYPE_DATA) {
            size_t size = http2_frame_get_length(&frame);
            if (!headers_seen || size > sizeof(body) - body_size)
                goto cleanup;
            memcpy(body + body_size, payload, size);
            body_size += size;
        }
        if ((flags & HTTP2_FRAME_FLAG_END_STREAM) != 0U)
            break;
    }
    if (strcmp(capture.status, "200") != 0 ||
        strcmp(capture.content_type, "text/plain") != 0 ||
        body_size != sizeof("h2c-ok") - 1U ||
        memcmp(body, "h2c-ok", sizeof("h2c-ok") - 1U) != 0)
        goto cleanup;
    result = 0;

cleanup:
    if (result != 0)
        fprintf(stderr, "h2c client stage: %s\n", stage);
    (void)http2_hpack_decoder_release(&decoder);
    (void)http2_frame_parser_release(&parser);
    if (socket_handle >= 0)
        (void)close(socket_handle);
    return result;
}

/**
 * @brief Runs the h2c prior-knowledge smoke.
 *
 * @return 0 on success; 1 on failure.
 */
int main(void) {
    struct http_server server_storage;
    struct http_server *server = &server_storage;
    struct http_route *connection;
    uint16_t port = 0U;
    int initialized = 0;
    int exit_code = 1;
    if (http_server_init(server, "h2c-smoke") != 0) {
        fail("server init", __LINE__);
        goto cleanup;
    }
    initialized = 1;
    if (http_server_set_bind_address(server, "127.0.0.1") != 0 ||
        http_server_enable_http2_cleartext(server) != 0 ||
        http_server_enable_http2_cleartext(server) != 0 ||
        !http_server_http2_enabled(server) ||
        http_server_start(server, &port) != 0 || port == 0U) {
        fail("server start", __LINE__);
        goto cleanup;
    }
    connection = http_server_route_request(
        server, h2c_hook, "/h2c", "GET", NULL);
    if (connection == NULL || request_h2c(port) != 0 ||
        wait_for_idle(server) != 0 ||
        http_server_stop(server) != 0 ||
        http_server_release(server) != 0) {
        fail("h2c request", __LINE__);
        goto cleanup;
    }
    initialized = 0;
    exit_code = 0;

cleanup:
    if (initialized) {
        if (http_server_get_started(server))
            (void)http_server_stop_force(server);
        (void)http_server_release(server);
    }
    return exit_code;
}
