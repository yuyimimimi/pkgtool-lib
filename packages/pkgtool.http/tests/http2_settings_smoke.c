/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http2_settings_smoke.c
 * @brief Verifies HTTP/2 SETTINGS defaults, validation, atomicity and serialization.
 * @note No external HTTP/2 library is used.
 */
#include <stdio.h>
#include <string.h>

#include "http2_settings.h"

/**
 * @brief Fails one settings assertion.
 *
 * @param message Failure label.
 * @param line Source line.
 * @return Always returns 1.
 */
static int fail(const char *message, int line) {
    fprintf(stderr, "http2_settings_smoke:%d: %s\n", line, message);
    return 1;
}

/**
 * @brief Runs SETTINGS positive and negative-path checks.
 *
 * @return 0 on success; 1 on failure.
 */
int main(void) {
    static const unsigned char valid_payload[] = {
        0x00, 0x03, 0x00, 0x00, 0x00, 0x10,
        0x00, 0x04, 0x00, 0x00, 0x20, 0x00,
        0x00, 0x05, 0x00, 0x00, 0x40, 0x00,
        0x00, 0x77, 0xff, 0xff, 0xff, 0xff
    };
    static const unsigned char invalid_push[] = {
        0x00, 0x02, 0x00, 0x00, 0x00, 0x02
    };
    static const unsigned char invalid_window[] = {
        0x00, 0x04, 0x80, 0x00, 0x00, 0x00
    };
    struct http2_settings settings;
    struct http2_settings parsed;
    unsigned char serialized[36];
    size_t serialized_size = 0U;
    uint32_t previous_max_streams;
    if (http2_settings_init(&settings) != 0 ||
        http2_settings_init(&parsed) != 0)
        return fail("init", __LINE__);
    if (http2_settings_get_header_table_size(&settings) != 4096U ||
        http2_settings_get_initial_window_size(&settings) != 65535U ||
        http2_settings_get_max_frame_size(&settings) != 16384U)
        return fail("defaults", __LINE__);
    if (http2_settings_apply_payload(
            &settings, valid_payload, sizeof(valid_payload)) !=
            HTTP2_ERROR_NO_ERROR ||
        http2_settings_set_enable_connect_protocol(&settings, 1U) != 0 ||
        http2_settings_get_max_concurrent_streams(&settings) != 16U ||
        http2_settings_get_initial_window_size(&settings) != 8192U ||
        http2_settings_get_max_frame_size(&settings) != 16384U)
        return fail("valid payload", __LINE__);
    if (http2_settings_serialize_payload(
            &settings, serialized, sizeof(serialized),
            &serialized_size) != 0 ||
        serialized_size != 36U ||
        http2_settings_apply_payload(
            &parsed, serialized, serialized_size) !=
            HTTP2_ERROR_NO_ERROR ||
        parsed.max_concurrent_streams != settings.max_concurrent_streams ||
        parsed.initial_window_size != settings.initial_window_size ||
        parsed.max_frame_size != settings.max_frame_size ||
        http2_settings_get_enable_connect_protocol(&parsed) != 1U)
        return fail("serialize round trip", __LINE__);
    previous_max_streams =
        http2_settings_get_max_concurrent_streams(&settings);
    if (http2_settings_apply_payload(
            &settings, valid_payload, sizeof(valid_payload) - 1U) !=
            HTTP2_ERROR_FRAME_SIZE ||
        http2_settings_get_max_concurrent_streams(&settings) !=
            previous_max_streams ||
        http2_settings_apply_payload(
            &settings, invalid_push, sizeof(invalid_push)) !=
            HTTP2_ERROR_PROTOCOL ||
        http2_settings_apply_payload(
            &settings, invalid_window, sizeof(invalid_window)) !=
            HTTP2_ERROR_FLOW_CONTROL)
        return fail("atomic rejection", __LINE__);
    if (http2_settings_release(&parsed) != 0 ||
        http2_settings_release(&settings) != 0)
        return fail("release", __LINE__);
    return 0;
}
