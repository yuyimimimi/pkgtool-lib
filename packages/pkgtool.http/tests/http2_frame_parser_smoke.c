/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http2_frame_parser_smoke.c
 * @brief Verifies split HTTP/2 frame headers, payload boundaries and frame views.
 * @note This test does not negotiate or execute HTTP/2 at the server layer.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "http2_frame_parser.h"

/**
 * @brief Fails one parser smoke assertion.
 *
 * @param message Failure label.
 * @param line Source line.
 * @return Always returns 1.
 */
static int fail(const char *message, int line) {
    fprintf(stderr, "http2_frame_parser_smoke:%d: %s\n", line, message);
    return 1;
}

/**
 * @brief Runs split-boundary and frame-view checks.
 *
 * @return 0 on success; 1 on failure.
 */
int main(void) {
    static const unsigned char settings_frame[] = {
        0x00, 0x00, 0x06, 0x04, 0x01,
        0x00, 0x00, 0x00, 0x00,
        0x00, 0x03, 0x00, 0x00, 0x00, 0x64
    };
    static const unsigned char empty_ping_frame[] = {
        0x00, 0x00, 0x00, 0x06, 0x00,
        0x00, 0x00, 0x00, 0x00
    };
    static const unsigned char oversized_header[] = {
        0x00, 0x40, 0x01, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x01
    };
    struct http2_frame_parser parser;
    struct http2_frame frame;
    size_t consumed = 0U;
    int result;
    if (http2_frame_parser_init(&parser) != 0)
        return fail("init", __LINE__);
    result = http2_frame_parser_feed(
        &parser, settings_frame, 5U, &consumed);
    if (result != 0 || consumed != 5U ||
        http2_frame_parser_ready(&parser))
        return fail("split header", __LINE__);
    result = http2_frame_parser_feed(
        &parser, settings_frame + 5U,
        sizeof(settings_frame) - 5U, &consumed);
    if (result != 1 || consumed != sizeof(settings_frame) - 5U ||
        !http2_frame_parser_ready(&parser) ||
        http2_frame_parser_take(&parser, &frame) != 0 ||
        http2_frame_get_length(&frame) != 6U ||
        http2_frame_get_type(&frame) != 4U ||
        http2_frame_get_flags(&frame) != 1U ||
        http2_frame_get_stream_id(&frame) != 0U ||
        memcmp(frame.payload, "\x00\x03\x00\x00\x00\x64", 6U) != 0)
        return fail("settings frame", __LINE__);
    if (http2_frame_parser_ready(&parser) ||
        http2_frame_parser_feed(
            &parser, empty_ping_frame,
            sizeof(empty_ping_frame), &consumed) != 1 ||
        http2_frame_parser_take(&parser, &frame) != 0 ||
        http2_frame_get_length(&frame) != 0U ||
        http2_frame_get_type(&frame) != 6U)
        return fail("zero-length frame", __LINE__);
    result = http2_frame_parser_feed(
        &parser, settings_frame, sizeof(settings_frame), &consumed);
    if (result != 1 || consumed != sizeof(settings_frame) ||
        http2_frame_parser_take(&parser, NULL) != 0)
        return fail("take without output", __LINE__);
    if (http2_frame_parser_feed(
            &parser, oversized_header,
            sizeof(oversized_header), &consumed) != -1)
        return fail("oversized frame", __LINE__);
    if (http2_frame_parser_release(&parser) != 0)
        return fail("release", __LINE__);
    return 0;
}
