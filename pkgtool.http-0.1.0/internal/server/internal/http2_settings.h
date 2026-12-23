/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http2_settings.h
 * @brief Defines one validated HTTP/2 SETTINGS value set.
 * @note Parsing is atomic: an invalid payload cannot partially replace prior values.
 */
#ifndef HTTP2_SETTINGS_H
#define HTTP2_SETTINGS_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "../config/pkgtool_http_server_config.h"
#include "http2_frame.h"

struct http2_settings {
    uint32_t header_table_size;
    uint32_t enable_push;
    uint32_t max_concurrent_streams;
    uint32_t initial_window_size;
    uint32_t max_frame_size;
    uint32_t max_header_list_size;
    uint32_t enable_connect_protocol;
};

/**
 * @brief Initializes one settings object with protocol defaults.
 *
 * @param this Settings; must not be NULL.
 * @return 0 on success; -1 for invalid input.
 */
static inline int http2_settings_init(struct http2_settings *this) {
    if (this == NULL)
        return -1;
    memset(this, 0, sizeof(*this));
    this->header_table_size =
        CONFIG_PKGTOOL_HTTP_SERVER_HTTP2_DEFAULT_HEADER_TABLE_SIZE;
    this->enable_push = 1U;
    this->max_concurrent_streams = UINT32_MAX;
    this->initial_window_size =
        CONFIG_PKGTOOL_HTTP_SERVER_HTTP2_DEFAULT_INITIAL_WINDOW_SIZE;
    this->max_frame_size =
        CONFIG_PKGTOOL_HTTP_SERVER_HTTP2_MAX_FRAME_SIZE;
    this->max_header_list_size = UINT32_MAX;
    return 0;
}

/**
 * @brief Releases one settings object.
 *
 * @param this Settings; must not be NULL.
 * @return 0 on success; -1 for invalid input.
 */
static inline int http2_settings_release(struct http2_settings *this) {
    if (this == NULL)
        return -1;
    memset(this, 0, sizeof(*this));
    return 0;
}

/** @brief Reads HPACK header-table size. @param this Settings. @return Value. */
static inline uint32_t http2_settings_get_header_table_size(
    const struct http2_settings *this) {
    return this == NULL ? 0U : this->header_table_size;
}

/** @brief Reads server-push enable value. @param this Settings. @return Value. */
static inline uint32_t http2_settings_get_enable_push(
    const struct http2_settings *this) {
    return this == NULL ? 0U : this->enable_push;
}

/** @brief Reads maximum concurrent streams. @param this Settings. @return Value. */
static inline uint32_t http2_settings_get_max_concurrent_streams(
    const struct http2_settings *this) {
    return this == NULL ? 0U : this->max_concurrent_streams;
}

/** @brief Reads initial stream window size. @param this Settings. @return Value. */
static inline uint32_t http2_settings_get_initial_window_size(
    const struct http2_settings *this) {
    return this == NULL ? 0U : this->initial_window_size;
}

/** @brief Reads maximum frame size. @param this Settings. @return Value. */
static inline uint32_t http2_settings_get_max_frame_size(
    const struct http2_settings *this) {
    return this == NULL ? 0U : this->max_frame_size;
}

/** @brief Reads maximum header-list size. @param this Settings. @return Value. */
static inline uint32_t http2_settings_get_max_header_list_size(
    const struct http2_settings *this) {
    return this == NULL ? 0U : this->max_header_list_size;
}

/** @brief Reads extended CONNECT enable value. @param this Settings. @return Value. */
static inline uint32_t http2_settings_get_enable_connect_protocol(
    const struct http2_settings *this) {
    return this == NULL ? 0U : this->enable_connect_protocol;
}

/** @brief Sets extended CONNECT enable value. @param this Settings. @param value Value. @return 0/-1. */
static inline int http2_settings_set_enable_connect_protocol(
    struct http2_settings *this, uint32_t value) {
    if (this == NULL || value > 1U)
        return -1;
    this->enable_connect_protocol = value;
    return 0;
}

/** @brief Sets maximum concurrent streams. @param this Settings. @param value Value. @return 0/-1. */
static inline int http2_settings_set_max_concurrent_streams(
    struct http2_settings *this, uint32_t value) {
    if (this == NULL)
        return -1;
    this->max_concurrent_streams = value;
    return 0;
}

/** @brief Sets initial stream window. @param this Settings. @param value Value. @return 0/-1. */
static inline int http2_settings_set_initial_window_size(
    struct http2_settings *this, uint32_t value) {
    if (this == NULL || value > 0x7fffffffU)
        return -1;
    this->initial_window_size = value;
    return 0;
}

/** @brief Sets maximum frame size. @param this Settings. @param value Value. @return 0/-1. */
static inline int http2_settings_set_max_frame_size(
    struct http2_settings *this, uint32_t value) {
    if (this == NULL || value < 16384U || value > 0x00ffffffU)
        return -1;
    this->max_frame_size = value;
    return 0;
}

/** @brief Sets maximum header-list size. @param this Settings. @param value Value. @return 0/-1. */
static inline int http2_settings_set_max_header_list_size(
    struct http2_settings *this, uint32_t value) {
    if (this == NULL)
        return -1;
    this->max_header_list_size = value;
    return 0;
}

/**
 * @brief Atomically applies one SETTINGS frame payload.
 *
 * @param this Settings object.
 * @param payload Six-byte identifier/value pairs.
 * @param size Payload byte count.
 * @return HTTP2_ERROR_NO_ERROR, a protocol error code, or -1 for invalid input.
 *
 * @note Unknown identifiers are ignored as required by HTTP/2.
 */
static inline int http2_settings_apply_payload(
    struct http2_settings *this, const unsigned char *payload, size_t size) {
    struct http2_settings staged;
    size_t offset;
    if (this == NULL || (payload == NULL && size != 0U))
        return -1;
    if (size % 6U != 0U)
        return HTTP2_ERROR_FRAME_SIZE;
    staged = *this;
    for (offset = 0U; offset < size; offset += 6U) {
        uint16_t identifier = (uint16_t)(
            ((uint16_t)payload[offset] << 8) | payload[offset + 1U]);
        uint32_t value =
            ((uint32_t)payload[offset + 2U] << 24) |
            ((uint32_t)payload[offset + 3U] << 16) |
            ((uint32_t)payload[offset + 4U] << 8) |
            (uint32_t)payload[offset + 5U];
        switch (identifier) {
        case HTTP2_SETTINGS_HEADER_TABLE_SIZE:
            staged.header_table_size = value;
            break;
        case HTTP2_SETTINGS_ENABLE_PUSH:
            if (value > 1U)
                return HTTP2_ERROR_PROTOCOL;
            staged.enable_push = value;
            break;
        case HTTP2_SETTINGS_MAX_CONCURRENT_STREAMS:
            staged.max_concurrent_streams = value;
            break;
        case HTTP2_SETTINGS_INITIAL_WINDOW_SIZE:
            if (value > 0x7fffffffU)
                return HTTP2_ERROR_FLOW_CONTROL;
            staged.initial_window_size = value;
            break;
        case HTTP2_SETTINGS_MAX_FRAME_SIZE:
            if (value < 16384U || value > 0x00ffffffU)
                return HTTP2_ERROR_PROTOCOL;
            staged.max_frame_size = value;
            break;
        case HTTP2_SETTINGS_MAX_HEADER_LIST_SIZE:
            staged.max_header_list_size = value;
            break;
        case HTTP2_SETTINGS_ENABLE_CONNECT_PROTOCOL:
            if (value > 1U)
                return HTTP2_ERROR_PROTOCOL;
            staged.enable_connect_protocol = value;
            break;
        default:
            break;
        }
    }
    *this = staged;
    return HTTP2_ERROR_NO_ERROR;
}

/**
 * @brief Writes one six-byte SETTINGS identifier/value pair.
 *
 * @param this Settings object.
 * @param output Destination buffer.
 * @param offset Input/output byte offset.
 * @param identifier Setting identifier.
 * @param value Setting value.
 * @return 0 on success; -1 for invalid input.
 */
static inline int http2_settings_write_entry(
    const struct http2_settings *this, unsigned char *output,
    size_t *offset, uint16_t identifier, uint32_t value) {
    if (this == NULL || output == NULL || offset == NULL)
        return -1;
    output[*offset] = (unsigned char)((identifier >> 8) & 0xffU);
    output[*offset + 1U] = (unsigned char)(identifier & 0xffU);
    output[*offset + 2U] = (unsigned char)((value >> 24) & 0xffU);
    output[*offset + 3U] = (unsigned char)((value >> 16) & 0xffU);
    output[*offset + 4U] = (unsigned char)((value >> 8) & 0xffU);
    output[*offset + 5U] = (unsigned char)(value & 0xffU);
    *offset += 6U;
    return 0;
}

/**
 * @brief Serializes the server-selected SETTINGS payload.
 *
 * @param this Settings object.
 * @param output Destination buffer.
 * @param capacity Destination capacity.
 * @param output_size Output byte count; may be NULL.
 * @return 0 on success; -1 for invalid/capacity failure.
 */
static inline int http2_settings_serialize_payload(
    const struct http2_settings *this, unsigned char *output,
    size_t capacity, size_t *output_size) {
    size_t offset = 0U;
    if (output_size != NULL)
        *output_size = 0U;
    if (this == NULL || output == NULL || capacity < 36U)
        return -1;
    if (http2_settings_write_entry(
            this, output, &offset, HTTP2_SETTINGS_HEADER_TABLE_SIZE,
            this->header_table_size) != 0 ||
        http2_settings_write_entry(
            this, output, &offset, HTTP2_SETTINGS_MAX_CONCURRENT_STREAMS,
            this->max_concurrent_streams) != 0 ||
        http2_settings_write_entry(
            this, output, &offset, HTTP2_SETTINGS_INITIAL_WINDOW_SIZE,
            this->initial_window_size) != 0 ||
        http2_settings_write_entry(
            this, output, &offset, HTTP2_SETTINGS_MAX_FRAME_SIZE,
            this->max_frame_size) != 0 ||
        http2_settings_write_entry(
            this, output, &offset, HTTP2_SETTINGS_MAX_HEADER_LIST_SIZE,
            this->max_header_list_size) != 0 ||
        http2_settings_write_entry(
            this, output, &offset, HTTP2_SETTINGS_ENABLE_CONNECT_PROTOCOL,
            this->enable_connect_protocol) != 0)
        return -1;
    if (output_size != NULL)
        *output_size = offset;
    return 0;
}

#endif
