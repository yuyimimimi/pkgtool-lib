/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http2_stream_smoke.c
 * @brief Verifies HTTP/2 stream transitions and signed flow-control windows.
 * @note SETTINGS reductions may make a send window negative, so it is not an unsigned value.
 */
#include <stdio.h>

#include "http2_stream.h"

/**
 * @brief Fails one stream assertion.
 *
 * @param message Failure label.
 * @param line Source line.
 * @return Always returns 1.
 */
static int fail(const char *message, int line) {
    fprintf(stderr, "http2_stream_smoke:%d: %s\n", line, message);
    return 1;
}

/**
 * @brief Runs stream state and flow-control checks.
 *
 * @return 0 on success; 1 on failure.
 */
int main(void) {
    struct http2_stream stream;
    if (http2_stream_init(&stream, 1U, 100U) != 0 ||
        http2_stream_get_state(&stream) != HTTP2_STREAM_IDLE)
        return fail("init", __LINE__);
    if (http2_stream_adjust_send_window(&stream, -150) != 0 ||
        http2_stream_get_send_window(&stream) != -50 ||
        http2_stream_increment_send_window(&stream, 25U) != 0 ||
        http2_stream_get_send_window(&stream) != -25 ||
        http2_stream_increment_send_window(&stream, 0U) == 0)
        return fail("signed window", __LINE__);
    if (http2_stream_receive_headers(&stream, 0) != 0 ||
        http2_stream_get_state(&stream) != HTTP2_STREAM_OPEN ||
        http2_stream_receive_end_stream(&stream) != 0 ||
        http2_stream_get_state(&stream) != HTTP2_STREAM_HALF_CLOSED_REMOTE ||
        http2_stream_send_end_stream(&stream) != 0 ||
        http2_stream_get_state(&stream) != HTTP2_STREAM_CLOSED)
        return fail("state transitions", __LINE__);
    if (http2_stream_reset(&stream) == 0 ||
        http2_stream_release(&stream) != 0 ||
        http2_stream_get_identifier(&stream) != 0U)
        return fail("terminal/reset", __LINE__);
    if (http2_stream_init(&stream, 2U, 100U) != 0 ||
        http2_stream_reserve_local(&stream) != 0 ||
        http2_stream_get_state(&stream) != HTTP2_STREAM_RESERVED_LOCAL ||
        http2_stream_send_headers(&stream) != 0 ||
        http2_stream_get_state(&stream) != HTTP2_STREAM_HALF_CLOSED_REMOTE ||
        http2_stream_send_end_stream(&stream) != 0 ||
        http2_stream_get_state(&stream) != HTTP2_STREAM_CLOSED ||
        http2_stream_release(&stream) != 0)
        return fail("server push transitions", __LINE__);
    return 0;
}
