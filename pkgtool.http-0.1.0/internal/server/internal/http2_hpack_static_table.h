/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http2_hpack_static_table.h
 * @brief Defines the immutable HPACK static-table lookup object.
 * @note Table entries are from RFC 7541 Appendix A and contain no heap state.
 */
#ifndef HTTP2_HPACK_STATIC_TABLE_H
#define HTTP2_HPACK_STATIC_TABLE_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <strings.h>

#define HTTP2_HPACK_STATIC_ENTRY_COUNT 61U

struct http2_hpack_static_table {
    uint8_t reserved;
};

/**
 * @brief Initializes one immutable static-table view.
 *
 * @param this Table object.
 * @return 0 on success; -1 for invalid input.
 */
static inline int http2_hpack_static_table_init(
    struct http2_hpack_static_table *this) {
    if (this == NULL)
        return -1;
    this->reserved = 0U;
    return 0;
}

/**
 * @brief Releases one immutable static-table view.
 *
 * @param this Table object.
 * @return 0 on success; -1 for invalid input.
 */
static inline int http2_hpack_static_table_release(
    struct http2_hpack_static_table *this) {
    if (this == NULL)
        return -1;
    this->reserved = 0U;
    return 0;
}

/**
 * @brief Returns one RFC static-table name/value pair.
 *
 * @param this Table object.
 * @param index One-based static index.
 * @param name Output borrowed name.
 * @param name_length Output name length.
 * @param value Output borrowed value.
 * @param value_length Output value length.
 * @return 0 on success; -1 for invalid input/index.
 */
static inline int http2_hpack_static_table_get(
    const struct http2_hpack_static_table *this, uint32_t index,
    const char **name, size_t *name_length,
    const char **value, size_t *value_length) {
    static const char *const names[] = {
        NULL,
        ":authority", ":method", ":method", ":path", ":path",
        ":scheme", ":scheme", ":status", ":status", ":status",
        ":status", ":status", ":status", ":status",
        "accept-charset", "accept-encoding", "accept-language",
        "accept-ranges", "accept", "access-control-allow-origin",
        "age", "allow", "authorization", "cache-control",
        "content-disposition", "content-encoding", "content-language",
        "content-length", "content-location", "content-range",
        "content-type", "cookie", "date", "etag", "expect", "expires",
        "from", "host", "if-match", "if-modified-since", "if-none-match",
        "if-range", "if-unmodified-since", "last-modified", "link",
        "location", "max-forwards", "proxy-authenticate",
        "proxy-authorization", "range", "referer", "refresh",
        "retry-after", "server", "set-cookie",
        "strict-transport-security", "transfer-encoding", "user-agent",
        "vary", "via", "www-authenticate"
    };
    static const char *const values[] = {
        [0] = NULL,
        [1] = "", [2] = "GET", [3] = "POST", [4] = "/",
        [5] = "/index.html", [6] = "http", [7] = "https",
        [8] = "200", [9] = "204", [10] = "206", [11] = "304",
        [12] = "400", [13] = "404", [14] = "500",
        [15] = "", [16] = "gzip, deflate",
        [17] = "", [18] = "", [19] = "", [20] = "", [21] = "",
        [22] = "", [23] = "", [24] = "", [25] = "", [26] = "",
        [27] = "", [28] = "", [29] = "", [30] = "", [31] = "",
        [32] = "", [33] = "", [34] = "", [35] = "", [36] = "",
        [37] = "", [38] = "", [39] = "", [40] = "", [41] = "",
        [42] = "", [43] = "", [44] = "", [45] = "", [46] = "",
        [47] = "", [48] = "", [49] = "", [50] = "", [51] = "",
        [52] = "", [53] = "", [54] = "", [55] = "", [56] = "",
        [57] = "", [58] = "", [59] = "", [60] = "", [61] = ""
    };
    _Static_assert(
        sizeof(names) / sizeof(names[0]) ==
            HTTP2_HPACK_STATIC_ENTRY_COUNT + 1U,
        "HPACK static names must cover RFC 7541 Appendix A");
    _Static_assert(
        sizeof(values) / sizeof(values[0]) ==
            HTTP2_HPACK_STATIC_ENTRY_COUNT + 1U,
        "HPACK static values must cover RFC 7541 Appendix A");
    if (this == NULL || index == 0U ||
        index > HTTP2_HPACK_STATIC_ENTRY_COUNT ||
        name == NULL || name_length == NULL ||
        value == NULL || value_length == NULL)
        return -1;
    *name = names[index];
    *name_length = strlen(names[index]);
    *value = values[index];
    *value_length = strlen(values[index]);
    return 0;
}

/**
 * @brief Finds the first static entry with one header name.
 *
 * @param this Table object.
 * @param name Header name bytes.
 * @param name_length Name length.
 * @param index Output one-based index; may be NULL.
 * @return 1 found, 0 not found, -1 invalid input.
 */
static inline int http2_hpack_static_table_find_name(
    const struct http2_hpack_static_table *this, const char *name,
    size_t name_length, uint32_t *index) {
    uint32_t current;
    if (index != NULL)
        *index = 0U;
    if (this == NULL || name == NULL)
        return -1;
    for (current = 1U; current <= HTTP2_HPACK_STATIC_ENTRY_COUNT;
         ++current) {
        const char *candidate;
        size_t candidate_length;
        const char *unused_value;
        size_t unused_value_length;
        if (http2_hpack_static_table_get(
                this, current, &candidate, &candidate_length,
                &unused_value, &unused_value_length) != 0)
            return -1;
        if (candidate_length == name_length &&
            strlen(candidate) == name_length &&
            strncasecmp(candidate, name, name_length) == 0) {
            if (index != NULL)
                *index = current;
            return 1;
        }
    }
    return 0;
}

/**
 * @brief Finds one exact static name/value pair.
 *
 * @param this Table object.
 * @param name Header name bytes.
 * @param name_length Name length.
 * @param value Header value bytes.
 * @param value_length Value length.
 * @param index Output one-based index; may be NULL.
 * @return 1 found, 0 not found, -1 invalid input.
 */
static inline int http2_hpack_static_table_find_exact(
    const struct http2_hpack_static_table *this, const char *name,
    size_t name_length, const char *value, size_t value_length,
    uint32_t *index) {
    uint32_t current;
    if (index != NULL)
        *index = 0U;
    if (this == NULL || name == NULL || value == NULL)
        return -1;
    for (current = 1U; current <= HTTP2_HPACK_STATIC_ENTRY_COUNT;
         ++current) {
        const char *candidate_name;
        const char *candidate_value;
        size_t candidate_name_length;
        size_t candidate_value_length;
        if (http2_hpack_static_table_get(
                this, current, &candidate_name, &candidate_name_length,
                &candidate_value, &candidate_value_length) != 0)
            return -1;
        if (candidate_name_length == name_length &&
            candidate_value_length == value_length &&
            strlen(candidate_name) == name_length &&
            strlen(candidate_value) == value_length &&
            strncasecmp(candidate_name, name, name_length) == 0 &&
            memcmp(candidate_value, value, value_length) == 0) {
            if (index != NULL)
                *index = current;
            return 1;
        }
    }
    return 0;
}

#endif
