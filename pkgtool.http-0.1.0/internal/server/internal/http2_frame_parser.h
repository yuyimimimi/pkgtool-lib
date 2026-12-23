/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http2_frame_parser.h
 * @brief Defines one self-owned incremental HTTP/2 frame parser.
 * @note The parser copies one bounded frame at a time and never uses an external protocol library.
 */
#ifndef HTTP2_FRAME_PARSER_H
#define HTTP2_FRAME_PARSER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "../config/pkgtool_http_server_config.h"
#include "http2_frame.h"

struct http2_frame_parser {
    struct http2_frame frame;
    unsigned char header[9];
    unsigned char payload[CONFIG_PKGTOOL_HTTP_SERVER_HTTP2_MAX_FRAME_SIZE];
    size_t header_size;
    size_t payload_received;
    bool frame_ready;
};

/**
 * @brief Initializes one empty HTTP/2 frame parser.
 *
 * @param this Parser; must not be NULL.
 * @return 0 on success; -1 for invalid input.
 */
static inline int http2_frame_parser_init(
    struct http2_frame_parser *this) {
    if (this == NULL)
        return -1;
    memset(this, 0, sizeof(*this));
    return http2_frame_init(&this->frame);
}

/**
 * @brief Releases one frame parser's non-owning frame view.
 *
 * @param this Parser; must not be NULL.
 * @return 0 on success; -1 for invalid input.
 */
static inline int http2_frame_parser_release(
    struct http2_frame_parser *this) {
    if (this == NULL)
        return -1;
    (void)http2_frame_release(&this->frame);
    memset(this, 0, sizeof(*this));
    return 0;
}

/**
 * @brief Tests whether one complete frame is available.
 *
 * @param this Parser.
 * @return 1 when ready; otherwise 0.
 */
static inline int http2_frame_parser_ready(
    const struct http2_frame_parser *this) {
    return this != NULL && this->frame_ready ? 1 : 0;
}

/**
 * @brief Feeds bytes until one complete frame is available.
 *
 * @param this Parser.
 * @param data Input bytes.
 * @param size Input byte count.
 * @param consumed Output bytes consumed; may be NULL.
 * @return 1 frame ready, 0 need more bytes, -1 malformed/oversized frame.
 *
 * @note If a ready frame is not taken, feed returns -1.
 */
static inline int http2_frame_parser_feed(
    struct http2_frame_parser *this, const void *data, size_t size,
    size_t *consumed) {
    const unsigned char *bytes = (const unsigned char *)data;
    size_t used = 0U;
    if (consumed != NULL)
        *consumed = 0U;
    if (this == NULL || (data == NULL && size != 0U) || this->frame_ready)
        return -1;
    while (used < size && !this->frame_ready) {
        if (this->header_size < sizeof(this->header)) {
            size_t take = sizeof(this->header) - this->header_size;
            if (take > size - used)
                take = size - used;
            memcpy(
                this->header + this->header_size,
                bytes + used, take);
            this->header_size += take;
            used += take;
            if (this->header_size < sizeof(this->header))
                continue;
            {
                uint32_t length =
                    ((uint32_t)this->header[0] << 16) |
                    ((uint32_t)this->header[1] << 8) |
                    (uint32_t)this->header[2];
                uint32_t stream_id =
                    (((uint32_t)this->header[5] & 0x7fU) << 24) |
                    ((uint32_t)this->header[6] << 16) |
                    ((uint32_t)this->header[7] << 8) |
                    (uint32_t)this->header[8];
                if (length > sizeof(this->payload) ||
                    http2_frame_set_length(&this->frame, length) != 0 ||
                    http2_frame_set_type(&this->frame, this->header[3]) != 0 ||
                    http2_frame_set_flags(&this->frame, this->header[4]) != 0 ||
                    http2_frame_set_stream_id(&this->frame, stream_id) != 0)
                    return -1;
                (void)http2_frame_set_payload(
                    &this->frame, this->payload);
                if (length == 0U)
                    this->frame_ready = true;
            }
            continue;
        }
        {
            size_t expected =
                (size_t)http2_frame_get_length(&this->frame);
            size_t take = expected - this->payload_received;
            if (take > size - used)
                take = size - used;
            memcpy(
                this->payload + this->payload_received,
                bytes + used, take);
            this->payload_received += take;
            used += take;
            if (this->payload_received == expected)
                this->frame_ready = true;
        }
    }
    if (consumed != NULL)
        *consumed = used;
    return this->frame_ready ? 1 : 0;
}

/**
 * @brief Takes the ready frame view and resets parser state.
 *
 * @param this Parser.
 * @param output Optional copied frame header/view.
 * @return 0 on success; -1 when no complete frame is ready.
 *
 * @note The payload pointer remains valid until the next parser feed/release.
 */
static inline int http2_frame_parser_take(
    struct http2_frame_parser *this, struct http2_frame *output) {
    if (this == NULL || !this->frame_ready)
        return -1;
    if (output != NULL)
        *output = this->frame;
    this->header_size = 0U;
    this->payload_received = 0U;
    this->frame_ready = false;
    return 0;
}

#endif
