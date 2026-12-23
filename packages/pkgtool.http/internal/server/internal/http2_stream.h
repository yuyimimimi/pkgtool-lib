/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http2_stream.h
 * @brief Defines one HTTP/2 stream state and flow-control view.
 * @note Stream storage may be reused after reaching a terminal state.
 */
#ifndef HTTP2_STREAM_H
#define HTTP2_STREAM_H

#include <stdint.h>
#include <string.h>

enum http2_stream_state {
    HTTP2_STREAM_IDLE = 0,
    HTTP2_STREAM_OPEN,
    HTTP2_STREAM_RESERVED_LOCAL,
    HTTP2_STREAM_HALF_CLOSED_REMOTE,
    HTTP2_STREAM_HALF_CLOSED_LOCAL,
    HTTP2_STREAM_CLOSED,
    HTTP2_STREAM_RESET
};

struct http2_stream {
    uint32_t identifier;
    int64_t send_window;
    uint32_t receive_window;
    enum http2_stream_state state;
};

/**
 * @brief Initializes one stream in the idle state.
 *
 * @param this Stream; must not be NULL.
 * @param identifier Client-initiated stream identifier.
 * @param initial_window Initial send and receive window size.
 * @return 0 on success; -1 for invalid input.
 */
static inline int http2_stream_init(
    struct http2_stream *this, uint32_t identifier,
    uint32_t initial_window) {
    if (this == NULL || identifier == 0U || identifier > 0x7fffffffU ||
        initial_window > 0x7fffffffU)
        return -1;
    memset(this, 0, sizeof(*this));
    this->identifier = identifier;
    this->send_window = initial_window;
    this->receive_window = initial_window;
    this->state = HTTP2_STREAM_IDLE;
    return 0;
}

/**
 * @brief Releases one stream slot.
 *
 * @param this Stream; must not be NULL.
 * @return 0 on success; -1 for invalid input.
 */
static inline int http2_stream_release(struct http2_stream *this) {
    if (this == NULL)
        return -1;
    memset(this, 0, sizeof(*this));
    return 0;
}

/** @brief Reads stream identifier. @param this Stream. @return Identifier. */
static inline uint32_t http2_stream_get_identifier(
    const struct http2_stream *this) {
    return this == NULL ? 0U : this->identifier;
}

/** @brief Reads stream state. @param this Stream. @return State. */
static inline enum http2_stream_state http2_stream_get_state(
    const struct http2_stream *this) {
    return this == NULL ? HTTP2_STREAM_CLOSED : this->state;
}

/** @brief Reads send flow-control window. @param this Stream. @return Window. */
static inline int64_t http2_stream_get_send_window(
    const struct http2_stream *this) {
    return this == NULL ? 0 : this->send_window;
}

/** @brief Reads receive flow-control window. @param this Stream. @return Window. */
static inline uint32_t http2_stream_get_receive_window(
    const struct http2_stream *this) {
    return this == NULL ? 0U : this->receive_window;
}

/**
 * @brief Applies a peer initial-window delta to the send window.
 *
 * @param this Stream.
 * @param delta Signed SETTINGS delta.
 * @return 0 on success; -1 when the result exceeds the 31-bit window.
 */
static inline int http2_stream_adjust_send_window(
    struct http2_stream *this, int64_t delta) {
    int64_t updated;
    if (this == NULL)
        return -1;
    updated = this->send_window + delta;
    if (updated < -0x7fffffffLL || updated > 0x7fffffffLL)
        return -1;
    this->send_window = updated;
    return 0;
}

/**
 * @brief Increases a stream send window after WINDOW_UPDATE.
 *
 * @param this Stream.
 * @param increment Positive 31-bit increment.
 * @return 0 on success; -1 on zero or overflow.
 */
static inline int http2_stream_increment_send_window(
    struct http2_stream *this, uint32_t increment) {
    if (this == NULL || increment == 0U ||
        increment > 0x7fffffffU ||
        this->send_window > 0x7fffffffLL - (int64_t)increment)
        return -1;
    this->send_window += (int64_t)increment;
    return 0;
}

/**
 * @brief Consumes outbound stream flow-control capacity.
 *
 * @param this Stream.
 * @param amount Positive byte count.
 * @return 0 on success; -1 when the amount is invalid or exceeds the window.
 */
static inline int http2_stream_consume_send_window(
    struct http2_stream *this, uint32_t amount) {
    if (this == NULL || amount == 0U || this->send_window < (int64_t)amount)
        return -1;
    this->send_window -= (int64_t)amount;
    return 0;
}

/**
 * @brief Consumes stream receive-window capacity.
 *
 * @param this Stream.
 * @param amount Frame flow-controlled byte count.
 * @return 0 on success; -1 on exhaustion.
 */
static inline int http2_stream_consume_receive_window(
    struct http2_stream *this, uint32_t amount) {
    if (this == NULL || amount > this->receive_window)
        return -1;
    this->receive_window -= amount;
    return 0;
}

/**
 * @brief Restores stream receive-window capacity after DATA consumption.
 *
 * @param this Stream.
 * @param increment Positive increment.
 * @return 0 on success; -1 for zero/overflow input.
 */
static inline int http2_stream_increment_receive_window(
    struct http2_stream *this, uint32_t increment) {
    if (this == NULL || increment == 0U ||
        increment > 0x7fffffffU ||
        this->receive_window > 0x7fffffffU - increment)
        return -1;
    this->receive_window += increment;
    return 0;
}

/**
 * @brief Starts one peer-created stream after valid HEADERS.
 *
 * @param this Idle stream.
 * @param end_stream Whether END_STREAM is set.
 * @return 0 on success; -1 for invalid state.
 */
static inline int http2_stream_receive_headers(
    struct http2_stream *this, int end_stream) {
    if (this == NULL ||
        (this->state != HTTP2_STREAM_IDLE &&
         this->state != HTTP2_STREAM_OPEN &&
         this->state != HTTP2_STREAM_HALF_CLOSED_LOCAL))
        return -1;
    if (end_stream)
        this->state = this->state == HTTP2_STREAM_HALF_CLOSED_LOCAL
            ? HTTP2_STREAM_CLOSED : HTTP2_STREAM_HALF_CLOSED_REMOTE;
    else if (this->state == HTTP2_STREAM_IDLE)
        this->state = HTTP2_STREAM_OPEN;
    return 0;
}

/**
 * @brief Reserves one server-initiated stream before PUSH_PROMISE output.
 *
 * @param this Idle stream.
 * @return 0 on success; -1 for invalid input/state.
 */
static inline int http2_stream_reserve_local(struct http2_stream *this) {
    if (this == NULL || this->state != HTTP2_STREAM_IDLE)
        return -1;
    this->state = HTTP2_STREAM_RESERVED_LOCAL;
    return 0;
}

/**
 * @brief Applies the first response HEADERS sent by the local endpoint.
 *
 * @param this Stream.
 * @return 0 on success; -1 when the stream cannot send response headers.
 *
 * @note A pushed stream enters HALF_CLOSED_REMOTE; a peer-initiated open or
 *       half-closed-remote stream is already eligible for response HEADERS.
 */
static inline int http2_stream_send_headers(struct http2_stream *this) {
    if (this == NULL)
        return -1;
    if (this->state == HTTP2_STREAM_RESERVED_LOCAL) {
        this->state = HTTP2_STREAM_HALF_CLOSED_REMOTE;
        return 0;
    }
    return this->state == HTTP2_STREAM_OPEN ||
        this->state == HTTP2_STREAM_HALF_CLOSED_REMOTE ? 0 : -1;
}

/**
 * @brief Applies END_STREAM from the peer.
 *
 * @param this Open stream.
 * @return 0 on success; -1 when remote side is already closed.
 */
static inline int http2_stream_receive_end_stream(
    struct http2_stream *this) {
    if (this == NULL)
        return -1;
    if (this->state == HTTP2_STREAM_OPEN) {
        this->state = HTTP2_STREAM_HALF_CLOSED_REMOTE;
        return 0;
    }
    if (this->state == HTTP2_STREAM_HALF_CLOSED_LOCAL) {
        this->state = HTTP2_STREAM_CLOSED;
        return 0;
    }
    return -1;
}

/**
 * @brief Closes the local side after a complete response.
 *
 * @param this Stream.
 * @return 0 on success; -1 for invalid state.
 */
static inline int http2_stream_send_end_stream(
    struct http2_stream *this) {
    if (this == NULL)
        return -1;
    if (this->state == HTTP2_STREAM_OPEN) {
        this->state = HTTP2_STREAM_HALF_CLOSED_LOCAL;
        return 0;
    }
    if (this->state == HTTP2_STREAM_HALF_CLOSED_REMOTE) {
        this->state = HTTP2_STREAM_CLOSED;
        return 0;
    }
    return -1;
}

/**
 * @brief Resets one active stream.
 *
 * @param this Stream.
 * @return 0 on success; -1 when the stream is already terminal.
 */
static inline int http2_stream_reset(struct http2_stream *this) {
    if (this == NULL || this->state == HTTP2_STREAM_IDLE ||
        this->state == HTTP2_STREAM_CLOSED ||
        this->state == HTTP2_STREAM_RESET)
        return -1;
    this->state = HTTP2_STREAM_RESET;
    return 0;
}

/**
 * @brief Tests whether a stream slot can be reclaimed.
 *
 * @param this Stream.
 * @return Non-zero for closed or reset streams.
 */
static inline int http2_stream_terminal(const struct http2_stream *this) {
    return this != NULL &&
        (this->state == HTTP2_STREAM_CLOSED ||
         this->state == HTTP2_STREAM_RESET);
}

#endif
