/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http2_frame.h
 * @brief Defines one parsed HTTP/2 frame header and borrowed payload view.
 * @note Frame payload bytes remain owned by the parser until the next feed.
 */
#ifndef HTTP2_FRAME_H
#define HTTP2_FRAME_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

/** @brief RFC 9113 client connection preface. */
#define HTTP2_CONNECTION_PREFACE "PRI * HTTP/2.0\r\n\r\nSM\r\n\r\n"

#define HTTP2_FRAME_TYPE_DATA 0x0U
#define HTTP2_FRAME_TYPE_HEADERS 0x1U
#define HTTP2_FRAME_TYPE_PRIORITY 0x2U
#define HTTP2_FRAME_TYPE_RST_STREAM 0x3U
#define HTTP2_FRAME_TYPE_SETTINGS 0x4U
#define HTTP2_FRAME_TYPE_PUSH_PROMISE 0x5U
#define HTTP2_FRAME_TYPE_PING 0x6U
#define HTTP2_FRAME_TYPE_GOAWAY 0x7U
#define HTTP2_FRAME_TYPE_WINDOW_UPDATE 0x8U
#define HTTP2_FRAME_TYPE_CONTINUATION 0x9U

#define HTTP2_FRAME_FLAG_END_STREAM 0x1U
#define HTTP2_FRAME_FLAG_ACK 0x1U
#define HTTP2_FRAME_FLAG_END_HEADERS 0x4U
#define HTTP2_FRAME_FLAG_PADDED 0x8U
#define HTTP2_FRAME_FLAG_PRIORITY 0x20U

#define HTTP2_SETTINGS_HEADER_TABLE_SIZE 0x1U
#define HTTP2_SETTINGS_ENABLE_PUSH 0x2U
#define HTTP2_SETTINGS_MAX_CONCURRENT_STREAMS 0x3U
#define HTTP2_SETTINGS_INITIAL_WINDOW_SIZE 0x4U
#define HTTP2_SETTINGS_MAX_FRAME_SIZE 0x5U
#define HTTP2_SETTINGS_MAX_HEADER_LIST_SIZE 0x6U
#define HTTP2_SETTINGS_ENABLE_CONNECT_PROTOCOL 0x8U

/** @brief HTTP/2 connection and stream error codes. */
enum http2_error_code {
    HTTP2_ERROR_NO_ERROR = 0x0,
    HTTP2_ERROR_PROTOCOL = 0x1,
    HTTP2_ERROR_INTERNAL = 0x2,
    HTTP2_ERROR_FLOW_CONTROL = 0x3,
    HTTP2_ERROR_SETTINGS_TIMEOUT = 0x4,
    HTTP2_ERROR_STREAM_CLOSED = 0x5,
    HTTP2_ERROR_FRAME_SIZE = 0x6,
    HTTP2_ERROR_REFUSED_STREAM = 0x7,
    HTTP2_ERROR_CANCEL = 0x8,
    HTTP2_ERROR_COMPRESSION = 0x9,
    HTTP2_ERROR_CONNECT = 0xa,
    HTTP2_ERROR_ENHANCE_YOUR_CALM = 0xb,
    HTTP2_ERROR_INADEQUATE_SECURITY = 0xc,
    HTTP2_ERROR_HTTP_1_1_REQUIRED = 0xd
};

struct http2_frame {
    uint32_t length;
    uint32_t stream_id;
    uint8_t type;
    uint8_t flags;
    const unsigned char *payload;
};

/**
 * @brief Initializes one empty HTTP/2 frame view.
 *
 * @param this Frame storage; must not be NULL.
 * @return 0 on success; -1 for invalid input.
 */
static inline int http2_frame_init(struct http2_frame *this) {
    if (this == NULL)
        return -1;
    memset(this, 0, sizeof(*this));
    return 0;
}

/**
 * @brief Clears one HTTP/2 frame view.
 *
 * @param this Frame; must not be NULL.
 * @return 0 on success; -1 for invalid input.
 */
static inline int http2_frame_release(struct http2_frame *this) {
    if (this == NULL)
        return -1;
    memset(this, 0, sizeof(*this));
    return 0;
}

/** @brief Reads frame payload length. @param this Frame. @return Length. */
static inline uint32_t http2_frame_get_length(
    const struct http2_frame *this) {
    return this == NULL ? 0U : this->length;
}

/** @brief Sets frame payload length. @param this Frame. @param value Length. @return 0/-1. */
static inline int http2_frame_set_length(
    struct http2_frame *this, uint32_t value) {
    if (this == NULL || value > 0x00ffffffU)
        return -1;
    this->length = value;
    return 0;
}

/** @brief Reads frame type. @param this Frame. @return Type byte. */
static inline uint8_t http2_frame_get_type(
    const struct http2_frame *this) {
    return this == NULL ? 0U : this->type;
}

/** @brief Sets frame type. @param this Frame. @param value Type byte. @return 0/-1. */
static inline int http2_frame_set_type(
    struct http2_frame *this, uint8_t value) {
    if (this == NULL)
        return -1;
    this->type = value;
    return 0;
}

/** @brief Reads frame flags. @param this Frame. @return Flags byte. */
static inline uint8_t http2_frame_get_flags(
    const struct http2_frame *this) {
    return this == NULL ? 0U : this->flags;
}

/** @brief Sets frame flags. @param this Frame. @param value Flags byte. @return 0/-1. */
static inline int http2_frame_set_flags(
    struct http2_frame *this, uint8_t value) {
    if (this == NULL)
        return -1;
    this->flags = value;
    return 0;
}

/** @brief Reads stream id. @param this Frame. @return Stream id. */
static inline uint32_t http2_frame_get_stream_id(
    const struct http2_frame *this) {
    return this == NULL ? 0U : this->stream_id;
}

/** @brief Sets stream id. @param this Frame. @param value Stream id. @return 0/-1. */
static inline int http2_frame_set_stream_id(
    struct http2_frame *this, uint32_t value) {
    if (this == NULL || value > 0x7fffffffU)
        return -1;
    this->stream_id = value;
    return 0;
}

/** @brief Reads payload view. @param this Frame. @return Payload or NULL. */
static inline const unsigned char *http2_frame_get_payload(
    const struct http2_frame *this) {
    return this == NULL ? NULL : this->payload;
}

/** @brief Sets borrowed payload view. @param this Frame. @param value Payload. @return 0/-1. */
static inline int http2_frame_set_payload(
    struct http2_frame *this, const unsigned char *value) {
    if (this == NULL)
        return -1;
    this->payload = value;
    return 0;
}

#endif
