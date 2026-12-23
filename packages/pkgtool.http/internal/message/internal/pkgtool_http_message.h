/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file pkgtool_http_message.h
 * @brief Implements the private bounded HTTP request/response parsing engine.
 * @note Body and query values are copied only into caller buffers during extraction.
 */
#ifndef PKGTOOL_HTTP_MESSAGE_H
#define PKGTOOL_HTTP_MESSAGE_H

#include <ctype.h>
#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "pkgtool_http_message_field.h"
#include "pkgtool_json.h"

#ifndef PKGTOOL_HTTP_MESSAGE_MAX_HEADERS
#define PKGTOOL_HTTP_MESSAGE_MAX_HEADERS 100U
#endif

#ifndef PKGTOOL_HTTP_MESSAGE_MAX_VALUE_SLOTS
#define PKGTOOL_HTTP_MESSAGE_MAX_VALUE_SLOTS 16U
#endif

#if PKGTOOL_HTTP_MESSAGE_MAX_HEADERS == 0U
#error "PKGTOOL_HTTP_MESSAGE_MAX_HEADERS must be greater than zero"
#endif

#if PKGTOOL_HTTP_MESSAGE_MAX_VALUE_SLOTS == 0U
#error "PKGTOOL_HTTP_MESSAGE_MAX_VALUE_SLOTS must be greater than zero"
#endif

#define PKGTOOL_HTTP_MESSAGE_METHOD_CAPACITY 16U
#define PKGTOOL_HTTP_MESSAGE_TARGET_CAPACITY 2048U
#define PKGTOOL_HTTP_MESSAGE_VERSION_CAPACITY 16U
#define PKGTOOL_HTTP_MESSAGE_HEADER_NAME_CAPACITY 64U
#define PKGTOOL_HTTP_MESSAGE_HEADER_VALUE_CAPACITY 1024U
#define PKGTOOL_HTTP_MESSAGE_KEY_CAPACITY 128U
#define PKGTOOL_HTTP_MESSAGE_TYPE_CAPACITY 16U

#define PKGTOOL_HTTP_MESSAGE_INCOMPLETE 0
#define PKGTOOL_HTTP_MESSAGE_COMPLETE 1
#define PKGTOOL_HTTP_MESSAGE_INVALID -1

#define PKGTOOL_HTTP_MESSAGE_SOURCE_RAW 0
#define PKGTOOL_HTTP_MESSAGE_SOURCE_URL 1
#define PKGTOOL_HTTP_MESSAGE_SOURCE_JSON 2

#define PKGTOOL_HTTP_MESSAGE_BIND_OK 0
#define PKGTOOL_HTTP_MESSAGE_BIND_ARGUMENT -1
#define PKGTOOL_HTTP_MESSAGE_BIND_MISSING -2
#define PKGTOOL_HTTP_MESSAGE_BIND_INVALID_VALUE -3
#define PKGTOOL_HTTP_MESSAGE_BIND_CAPACITY -4
#define PKGTOOL_HTTP_MESSAGE_BIND_UNSUPPORTED_TYPE -5

/**
 * @brief Stores one extracted request value without a per-value allocation.
 */
union pkgtool_http_message_value {
    int64_t integer;
    uint64_t unsigned_integer;
    double number;
    float single;
    int boolean;
};

/**
 * @brief Stores one parsed HTTP request and typed extraction cache.
 *
 * @note Header strings are copied; body remains a borrowed slice of the source.
 */
struct pkgtool_http_message {
    const char *source;
    size_t source_length;
    int state;
    size_t error_offset;
    char method[PKGTOOL_HTTP_MESSAGE_METHOD_CAPACITY];
    char target[PKGTOOL_HTTP_MESSAGE_TARGET_CAPACITY];
    char path[PKGTOOL_HTTP_MESSAGE_TARGET_CAPACITY];
    char query[PKGTOOL_HTTP_MESSAGE_TARGET_CAPACITY];
    char version[PKGTOOL_HTTP_MESSAGE_VERSION_CAPACITY];
    char header_name[PKGTOOL_HTTP_MESSAGE_MAX_HEADERS][PKGTOOL_HTTP_MESSAGE_HEADER_NAME_CAPACITY];
    char header_value[PKGTOOL_HTTP_MESSAGE_MAX_HEADERS][PKGTOOL_HTTP_MESSAGE_HEADER_VALUE_CAPACITY];
    size_t header_count;
    size_t body_offset;
    size_t body_length;
    int transfer_chunked;
    size_t consumed_length;
    size_t value_slot_count;
    char value_source[PKGTOOL_HTTP_MESSAGE_MAX_VALUE_SLOTS][PKGTOOL_HTTP_MESSAGE_TYPE_CAPACITY];
    char value_key[PKGTOOL_HTTP_MESSAGE_MAX_VALUE_SLOTS][PKGTOOL_HTTP_MESSAGE_KEY_CAPACITY];
    char value_type[PKGTOOL_HTTP_MESSAGE_MAX_VALUE_SLOTS][PKGTOOL_HTTP_MESSAGE_TYPE_CAPACITY];
    union pkgtool_http_message_value value[PKGTOOL_HTTP_MESSAGE_MAX_VALUE_SLOTS];
};

/**
 * @brief Initializes one empty parsed-message value object.
 *
 * @param this Message; must not be NULL.
 *
 * @return 0 success; -1 for invalid input.
 */
static inline int pkgtool_http_message_init(struct pkgtool_http_message *this) {
    if (this == NULL)
        return -1;
    memset(this, 0, sizeof(*this));
    return 0;
}

/**
 * @brief Releases the borrowed source and all inline parse caches.
 *
 * @param this Message; NULL is accepted.
 *
 * @return 0 success; -1 for invalid input.
 *
 * @note This object owns no heap allocation; the raw request bytes are borrowed.
 */
static inline int pkgtool_http_message_release(struct pkgtool_http_message *this) {
    if (this == NULL)
        return -1;
    memset(this, 0, sizeof(*this));
    return 0;
}

/** @brief Reads parse state. @param this Message. @return State. */
static inline int pkgtool_http_message_get_state(
    const struct pkgtool_http_message *this) { return this->state; }
/** @brief Sets parse state. @param this Message. @param value State. @return 0. */
static inline int pkgtool_http_message_set_state(
    struct pkgtool_http_message *this, int value) { this->state = value; return 0; }
/** @brief Reads parse error offset. @param this Message. @return Offset. */
static inline size_t pkgtool_http_message_get_error_offset(
    const struct pkgtool_http_message *this) { return this->error_offset; }
/** @brief Reads source bytes. @param this Message. @return Borrowed source. */
static inline const char *pkgtool_http_message_get_source(
    const struct pkgtool_http_message *this) { return this->source; }
/** @brief Sets source bytes. @param this Message. @param value Source. @return 0. */
static inline int pkgtool_http_message_set_source(
    struct pkgtool_http_message *this, const char *value) { this->source = value; return 0; }
/** @brief Reads source length. @param this Message. @return Byte count. */
static inline size_t pkgtool_http_message_get_source_length(
    const struct pkgtool_http_message *this) { return this->source_length; }
/** @brief Sets source length. @param this Message. @param value Byte count. @return 0. */
static inline int pkgtool_http_message_set_source_length(
    struct pkgtool_http_message *this, size_t value) { this->source_length = value; return 0; }
/** @brief Reads method. @param this Message. @return Method. */
static inline const char *pkgtool_http_message_get_method(
    const struct pkgtool_http_message *this) { return this->method; }
/** @brief Reads HTTP version. @param this Message. @return Version. */
static inline const char *pkgtool_http_message_get_version(
    const struct pkgtool_http_message *this) { return this->version; }
/** @brief Reads chunked transfer marker. @param this Message. @return Flag. */
static inline int pkgtool_http_message_get_transfer_chunked(
    const struct pkgtool_http_message *this) { return this->transfer_chunked; }
/** @brief Reads path. @param this Message. @return Path. */
static inline const char *pkgtool_http_message_get_path(
    const struct pkgtool_http_message *this) { return this->path; }
/** @brief Reads query. @param this Message. @return Query. */
static inline const char *pkgtool_http_message_get_query(
    const struct pkgtool_http_message *this) { return this->query; }
/** @brief Reads body offset. @param this Message. @return Byte offset. */
static inline size_t pkgtool_http_message_get_body_offset(
    const struct pkgtool_http_message *this) { return this->body_offset; }
/** @brief Sets body offset. @param this Message. @param value Byte offset. @return 0. */
static inline int pkgtool_http_message_set_body_offset(
    struct pkgtool_http_message *this, size_t value) { this->body_offset = value; return 0; }
/** @brief Reads body length. @param this Message. @return Byte count. */
static inline size_t pkgtool_http_message_get_body_length(
    const struct pkgtool_http_message *this) { return this->body_length; }
/** @brief Sets body length. @param this Message. @param value Byte count. @return 0. */
static inline int pkgtool_http_message_set_body_length(
    struct pkgtool_http_message *this, size_t value) { this->body_length = value; return 0; }
/** @brief Reads header count. @param this Message. @return Header count. */
static inline size_t pkgtool_http_message_get_header_count(
    const struct pkgtool_http_message *this) { return this->header_count; }
/** @brief Reads one header name. @param this Message. @param index Header index. @return Header name. */
static inline const char *pkgtool_http_message_get_header_name(
    const struct pkgtool_http_message *this, size_t index) {
    return index < this->header_count ? this->header_name[index] : NULL;
}
/** @brief Reads one header value. @param this Message. @param index Header index. @return Header value. */
static inline const char *pkgtool_http_message_get_header_value(
    const struct pkgtool_http_message *this, size_t index) {
    return index < this->header_count ? this->header_value[index] : NULL;
}

/**
 * @brief Compares two byte ranges without case sensitivity.
 *
 * @param this HTTP message.
 * @param left First bytes.
 * @param left_length First length.
 * @param right Second bytes.
 * @param right_length Second length.
 *
 * @return Returns 1 when equal; otherwise 0.
 */
static inline int pkgtool_http_message_case_equal(
    const struct pkgtool_http_message *this,
    const char *left, size_t left_length,
    const char *right, size_t right_length) {
    size_t index;
    (void)this;
    if (left == NULL || right == NULL || left_length != right_length)
        return 0;
    for (index = 0U; index < left_length; ++index) {
        if (tolower((unsigned char)left[index]) !=
            tolower((unsigned char)right[index]))
            return 0;
    }
    return 1;
}

/**
 * @brief Copies one bounded byte range into a NUL-terminated buffer.
 *
 * @param this HTTP message.
 * @param output Output.
 * @param capacity Output capacity.
 * @param start Source start.
 * @param end Source exclusive end.
 *
 * @return Returns 0 on success; -1 on overflow.
 */
static inline int pkgtool_http_message_copy_range(
    struct pkgtool_http_message *this, char *output, size_t capacity,
    size_t start, size_t end) {
    size_t length;
    if (this == NULL || output == NULL || capacity == 0U ||
        end < start || end > this->source_length)
        return -1;
    length = end - start;
    if (length >= capacity)
        return -1;
    memcpy(output, this->source + start, length);
    output[length] = '\0';
    return 0;
}

/**
 * @brief Finds a case-insensitive HTTP header value.
 *
 * @return Returns header index or SIZE_MAX.
 */
static inline size_t pkgtool_http_message_header_find(
    const struct pkgtool_http_message *this, const char *name) {
    size_t index;
    size_t length;
    if (this == NULL || name == NULL)
        return SIZE_MAX;
    length = strlen(name);
    for (index = 0U; index < this->header_count; ++index) {
        if (pkgtool_http_message_case_equal(
                this, this->header_name[index], strlen(this->header_name[index]),
                name, length))
            return index;
    }
    return SIZE_MAX;
}

/**
 * @brief Finds a case-insensitive token inside one bounded byte range.
 *
 * @param this HTTP message.
 * @param text Source bytes.
 * @param length Source length.
 * @param token Token bytes.
 *
 * @return Returns 1 when found; otherwise 0.
 */
static inline int pkgtool_http_message_token_find(
    const struct pkgtool_http_message *this, const char *text, size_t length,
    const char *token) {
    size_t token_length;
    size_t index;
    if (text == NULL || token == NULL)
        return 0;
    token_length = strlen(token);
    if (token_length == 0U || token_length > length)
        return 0;
    for (index = 0U; index <= length - token_length; ++index) {
        if (pkgtool_http_message_case_equal(
                this, text + index, token_length, token, token_length))
            return 1;
    }
    return 0;
}

/**
 * @brief Tests one ASCII HTTP token byte.
 *
 * @param this Message used for object-style call.
 * @param byte Candidate byte.
 * @return 1 when the byte is an RFC 9110 token character; otherwise 0.
 *
 * @note Token characters exclude whitespace, separators and all control bytes.
 */
static inline int pkgtool_http_message_header_name_byte(
    const struct pkgtool_http_message *this, unsigned char byte) {
    (void)this;
    if ((byte >= '0' && byte <= '9') ||
        (byte >= 'A' && byte <= 'Z') ||
        (byte >= 'a' && byte <= 'z'))
        return 1;
    switch (byte) {
    case '!':
    case '#':
    case '$':
    case '%':
    case '&':
    case '\'':
    case '*':
    case '+':
    case '-':
    case '.':
    case '^':
    case '_':
    case '`':
    case '|':
    case '~':
        return 1;
    default:
        return 0;
    }
}

/**
 * @brief Validates one bounded HTTP header name.
 *
 * @param this Message used for object-style call.
 * @param name Header-name bytes.
 * @param length Byte count.
 * @return 1 when every byte is a token character; otherwise 0.
 */
static inline int pkgtool_http_message_header_name_valid(
    const struct pkgtool_http_message *this,
    const char *name, size_t length) {
    size_t index;
    if (name == NULL || length == 0U)
        return 0;
    for (index = 0U; index < length; ++index) {
        if (!pkgtool_http_message_header_name_byte(
                this, (unsigned char)name[index]))
            return 0;
    }
    return 1;
}

/**
 * @brief Validates one bounded HTTP header value.
 *
 * @param this Message used for object-style call.
 * @param value Header-value bytes.
 * @param length Byte count.
 * @return 1 for HTAB/SP/VCHAR/obs-text only; otherwise 0.
 *
 * @note CR, LF, NUL, DEL and other control bytes are rejected even when a
 *       sender embeds them without terminating the current line.
 */
static inline int pkgtool_http_message_header_value_valid(
    const struct pkgtool_http_message *this,
    const char *value, size_t length) {
    size_t index;
    (void)this;
    if (value == NULL)
        return 0;
    for (index = 0U; index < length; ++index) {
        unsigned char byte = (unsigned char)value[index];
        if (byte == '\t')
            continue;
        if (byte < 0x20U || byte == 0x7fU)
            return 0;
    }
    return 1;
}

/**
 * @brief Validates one bounded request-target.
 *
 * @param this Message used for object-style call.
 * @param target Request-target bytes.
 * @param length Byte count.
 * @return 1 for visible ASCII without whitespace/control bytes; otherwise 0.
 *
 * @note Non-ASCII user data must be percent-encoded at the HTTP layer.
 */
static inline int pkgtool_http_message_request_target_valid(
    const struct pkgtool_http_message *this,
    const char *target, size_t length) {
    size_t index;
    (void)this;
    if (target == NULL || length == 0U)
        return 0;
    for (index = 0U; index < length; ++index) {
        unsigned char byte = (unsigned char)target[index];
        if (byte <= 0x20U || byte >= 0x7fU)
            return 0;
    }
    return 1;
}

/**
 * @brief Initializes one parsed message from already structured request fields.
 *
 * @param this Message.
 * @param method Supported uppercase HTTP method.
 * @param target Absolute request target including optional query.
 * @param version Visible protocol version string.
 * @return 0 on success; -1 for invalid/oversized input.
 *
 * @note This is the non-text adapter used by HTTP/2. It does not synthesize an
 *       HTTP/1 request line or header block.
 */
static inline int pkgtool_http_message_init_structured(
    struct pkgtool_http_message *this, const char *method,
    const char *target, const char *version) {
    size_t method_length;
    size_t target_length;
    size_t version_length;
    char *question;
    if (this == NULL || method == NULL || target == NULL || version == NULL)
        return -1;
    method_length = strlen(method);
    target_length = strlen(target);
    version_length = strlen(version);
    if (method_length == 0U ||
        method_length >= sizeof(this->method) ||
        target_length == 0U || target_length >= sizeof(this->target) ||
        target[0] != '/' ||
        !pkgtool_http_message_request_target_valid(
            this, target, target_length) ||
        version_length == 0U ||
        version_length >= sizeof(this->version))
        return -1;
    if (strcmp(method, "GET") != 0 && strcmp(method, "HEAD") != 0 &&
        strcmp(method, "POST") != 0 && strcmp(method, "PUT") != 0 &&
        strcmp(method, "PATCH") != 0 &&
        strcmp(method, "DELETE") != 0 &&
        strcmp(method, "OPTIONS") != 0 &&
        strcmp(method, "CONNECT") != 0)
        return -1;
    memset(this, 0, sizeof(*this));
    memcpy(this->method, method, method_length + 1U);
    memcpy(this->target, target, target_length + 1U);
    memcpy(this->version, version, version_length + 1U);
    question = strchr(target, '?');
    if (question == NULL) {
        memcpy(this->path, target, target_length + 1U);
    } else {
        size_t path_length = (size_t)(question - target);
        memcpy(this->path, target, path_length);
        this->path[path_length] = '\0';
        memcpy(this->query, question + 1, strlen(question + 1) + 1U);
    }
    this->state = PKGTOOL_HTTP_MESSAGE_COMPLETE;
    return 0;
}

/**
 * @brief Appends one validated structured request header.
 *
 * @param this Message.
 * @param name Header name bytes.
 * @param name_length Name length.
 * @param value Header value bytes.
 * @param value_length Value length.
 * @return 0 on success; -1 for invalid/oversized/capacity input.
 */
static inline int pkgtool_http_message_append_header(
    struct pkgtool_http_message *this, const char *name,
    size_t name_length, const char *value, size_t value_length) {
    if (this == NULL ||
        !pkgtool_http_message_header_name_valid(
            this, name, name_length) ||
        !pkgtool_http_message_header_value_valid(
            this, value, value_length) ||
        this->header_count >= PKGTOOL_HTTP_MESSAGE_MAX_HEADERS ||
        name_length >=
            sizeof(this->header_name[this->header_count]) ||
        value_length >=
            sizeof(this->header_value[this->header_count]))
        return -1;
    memcpy(this->header_name[this->header_count], name, name_length);
    this->header_name[this->header_count][name_length] = '\0';
    memcpy(this->header_value[this->header_count], value, value_length);
    this->header_value[this->header_count][value_length] = '\0';
    this->header_count += 1U;
    return 0;
}

/**
 * @brief Attaches one structured body view to a message.
 *
 * @param this Message.
 * @param source Body bytes; borrowed.
 * @param body_length Body length.
 * @return 0 on success; -1 for invalid input.
 */
static inline int pkgtool_http_message_set_body_view(
    struct pkgtool_http_message *this, const char *source,
    size_t body_length) {
    if (this == NULL || (source == NULL && body_length != 0U))
        return -1;
    this->source = source;
    this->source_length = body_length;
    this->body_offset = 0U;
    this->body_length = body_length;
    return 0;
}

/**
 * @brief Parses one bounded HTTP/1.x request.
 *
 * @param this HTTP message.
 * @param source Request bytes.
 * @param length Byte count.
 *
 * @return COMPLETE, INCOMPLETE or INVALID.
 */
static inline int pkgtool_http_message_parse(struct pkgtool_http_message *this,
                                             const char *source, size_t length) {
    size_t line_start;
    size_t line_end;
    size_t first_space;
    size_t second_space;
    size_t cursor;
    size_t header_size = 0U;
    int content_length_seen = 0;
    int transfer_encoding_seen = 0;
    if (this == NULL || source == NULL)
        return PKGTOOL_HTTP_MESSAGE_INVALID;
    (void)pkgtool_http_message_init(this);
    this->source = source;
    this->source_length = length;
    line_end = SIZE_MAX;
    for (cursor = 0U; cursor + 1U < length; ++cursor) {
        if (source[cursor] == '\r' && source[cursor + 1U] == '\n') {
            line_end = cursor;
            break;
        }
    }
    if (line_end == SIZE_MAX) {
        this->state = PKGTOOL_HTTP_MESSAGE_INCOMPLETE;
        return this->state;
    }
    first_space = SIZE_MAX;
    second_space = SIZE_MAX;
    for (cursor = 0U; cursor < line_end; ++cursor) {
        if (source[cursor] != ' ')
            continue;
        if (first_space == SIZE_MAX)
            first_space = cursor;
        else {
            second_space = cursor;
            break;
        }
    }
    if (first_space == SIZE_MAX || second_space == SIZE_MAX ||
        first_space == 0U || second_space <= first_space + 1U ||
        second_space + 1U >= line_end ||
        !pkgtool_http_message_request_target_valid(
            this, source + first_space + 1U,
            second_space - first_space - 1U) ||
        pkgtool_http_message_copy_range(this, this->method, sizeof(this->method),
                                        0U, first_space) != 0 ||
        pkgtool_http_message_copy_range(this, this->target, sizeof(this->target),
                                        first_space + 1U, second_space) != 0 ||
        pkgtool_http_message_copy_range(this, this->version, sizeof(this->version),
                                        second_space + 1U, line_end) != 0 ||
        (strcmp(this->version, "HTTP/1.0") != 0 &&
         strcmp(this->version, "HTTP/1.1") != 0) ||
        (strcmp(this->method, "GET") != 0 && strcmp(this->method, "HEAD") != 0 &&
         strcmp(this->method, "POST") != 0 && strcmp(this->method, "PUT") != 0 &&
         strcmp(this->method, "PATCH") != 0 && strcmp(this->method, "DELETE") != 0 &&
         strcmp(this->method, "OPTIONS") != 0)) {
        this->state = PKGTOOL_HTTP_MESSAGE_INVALID;
        this->error_offset = first_space == SIZE_MAX ? 0U : first_space;
        return this->state;
    }
    {
        char *question = strchr(this->target, '?');
        if (question == NULL) {
            memcpy(this->path, this->target, strlen(this->target) + 1U);
            this->query[0] = '\0';
        } else {
            size_t path_length = (size_t)(question - this->target);
            memcpy(this->path, this->target, path_length);
            this->path[path_length] = '\0';
            memcpy(this->query, question + 1, strlen(question + 1) + 1U);
        }
    }
    line_start = line_end + 2U;
    for (;;) {
        size_t colon;
        size_t name_start;
        size_t name_end;
        size_t value_start;
        size_t value_end;
        line_end = SIZE_MAX;
        for (cursor = line_start; cursor + 1U < length; ++cursor) {
            if (source[cursor] == '\r' && source[cursor + 1U] == '\n') {
                line_end = cursor;
                break;
            }
        }
        if (line_end == SIZE_MAX) {
            this->state = PKGTOOL_HTTP_MESSAGE_INCOMPLETE;
            return this->state;
        }
        if (line_end == line_start)
            break;
        if (this->header_count >= PKGTOOL_HTTP_MESSAGE_MAX_HEADERS) {
            this->state = PKGTOOL_HTTP_MESSAGE_INVALID;
            this->error_offset = line_start;
            return this->state;
        }
        colon = SIZE_MAX;
        for (cursor = line_start; cursor < line_end; ++cursor) {
            if (source[cursor] == ':') {
                colon = cursor;
                break;
            }
        }
        if (colon == SIZE_MAX || colon == line_start) {
            this->state = PKGTOOL_HTTP_MESSAGE_INVALID;
            this->error_offset = line_start;
            return this->state;
        }
        name_start = line_start;
        name_end = colon;
        while (name_end > name_start &&
               (source[name_end - 1U] == ' ' || source[name_end - 1U] == '\t'))
            --name_end;
        value_start = colon + 1U;
        while (value_start < line_end &&
               (source[value_start] == ' ' || source[value_start] == '\t'))
            ++value_start;
        value_end = line_end;
        while (value_end > value_start &&
               (source[value_end - 1U] == ' ' || source[value_end - 1U] == '\t'))
            --value_end;
        if (name_end != colon ||
            !pkgtool_http_message_header_name_valid(
                this, source + name_start, name_end - name_start) ||
            !pkgtool_http_message_header_value_valid(
                this, source + value_start, value_end - value_start) ||
            pkgtool_http_message_copy_range(
                this, this->header_name[this->header_count],
                sizeof(this->header_name[this->header_count]),
                name_start, name_end) != 0 ||
            pkgtool_http_message_copy_range(
                this, this->header_value[this->header_count],
                sizeof(this->header_value[this->header_count]),
                value_start, value_end) != 0) {
            this->state = PKGTOOL_HTTP_MESSAGE_INVALID;
            this->error_offset = line_start;
            return this->state;
        }
        ++this->header_count;
        line_start = line_end + 2U;
    }
    header_size = line_start + 2U;
    for (cursor = 0U; cursor < this->header_count; ++cursor) {
        if (pkgtool_http_message_case_equal(
                this, this->header_name[cursor],
                strlen(this->header_name[cursor]), "Transfer-Encoding", 17U)) {
            if (transfer_encoding_seen ||
                !pkgtool_http_message_case_equal(
                    this, this->header_value[cursor],
                    strlen(this->header_value[cursor]), "chunked", 7U)) {
                this->state = PKGTOOL_HTTP_MESSAGE_INVALID;
                return this->state;
            }
            transfer_encoding_seen = 1;
            this->transfer_chunked = 1;
        }
        if (pkgtool_http_message_case_equal(
                this, this->header_name[cursor],
                strlen(this->header_name[cursor]), "Content-Length", 14U)) {
            char *end = NULL;
            const char *value = this->header_value[cursor];
            unsigned long long parsed;
            if (content_length_seen || value[0] < '0' || value[0] > '9') {
                this->state = PKGTOOL_HTTP_MESSAGE_INVALID;
                return this->state;
            }
            content_length_seen = 1;
            errno = 0;
            parsed = strtoull(value, &end, 10);
            if (errno == ERANGE || end == value || *end != '\0') {
                this->state = PKGTOOL_HTTP_MESSAGE_INVALID;
                return this->state;
            }
            this->body_length = (size_t)parsed;
            if ((unsigned long long)this->body_length != parsed) {
                this->state = PKGTOOL_HTTP_MESSAGE_INVALID;
                return this->state;
            }
        }
    }
    if (this->transfer_chunked && content_length_seen) {
        this->state = PKGTOOL_HTTP_MESSAGE_INVALID;
        return this->state;
    }
    this->body_offset = header_size;
    if (this->transfer_chunked) {
        this->body_length = 0U;
        this->consumed_length = header_size;
        this->state = PKGTOOL_HTTP_MESSAGE_INCOMPLETE;
        return this->state;
    }
    if (header_size > SIZE_MAX - this->body_length) {
        this->state = PKGTOOL_HTTP_MESSAGE_INVALID;
        return this->state;
    }
    this->consumed_length = header_size + this->body_length;
    if (this->consumed_length > length) {
        this->state = PKGTOOL_HTTP_MESSAGE_INCOMPLETE;
        return this->state;
    }
    this->state = PKGTOOL_HTTP_MESSAGE_COMPLETE;
    return this->state;
}

/**
 * @brief Decodes one URL/form component byte.
 *
 * @return Returns encoded bytes consumed and appends one decoded byte.
 */
static inline int pkgtool_http_message_url_next(
    struct pkgtool_http_message *this,
    const char *text, size_t length, size_t *position, char *output) {
    unsigned int value;
    size_t index;
    (void)this;
    if (text == NULL || position == NULL || output == NULL ||
        *position >= length)
        return -1;
    if (text[*position] == '+') {
        *output = ' ';
        ++*position;
        return 1;
    }
    if (text[*position] != '%') {
        *output = text[*position];
        ++*position;
        return 1;
    }
    if (*position + 2U >= length)
        return -1;
    value = 0U;
    for (index = 1U; index <= 2U; ++index) {
        int digit;
        char ch = text[*position + index];
        if (ch >= '0' && ch <= '9')
            digit = ch - '0';
        else if (ch >= 'a' && ch <= 'f')
            digit = 10 + ch - 'a';
        else if (ch >= 'A' && ch <= 'F')
            digit = 10 + ch - 'A';
        else
            return -1;
        value = (value << 4U) | (unsigned int)digit;
    }
    *output = (char)value;
    *position += 3U;
    return 3;
}

/**
 * @brief Tests one percent-decoded component against a key.
 *
 * @param text Source bytes.
 * @param start Component start.
 * @param end Component exclusive end.
 * @param key Expected decoded C string.
 *
 * @return Returns 1 when equal; otherwise 0.
 */
static inline int pkgtool_http_message_parameter_key_equal(
    struct pkgtool_http_message *this,
    const char *text, size_t start, size_t end, const char *key) {
    size_t position = start;
    size_t key_position = 0U;
    size_t key_length;
    if (text == NULL || key == NULL)
        return 0;
    key_length = strlen(key);
    while (position < end) {
        char decoded;
        if (pkgtool_http_message_url_next(
                this, text, end, &position, &decoded) < 0 ||
            decoded == '\0' || key_position >= key_length ||
            decoded != key[key_position])
            return 0;
        ++key_position;
    }
    return key_position == key_length;
}

/**
 * @brief Finds a bounded URL-encoded/form parameter value slice.
 *
 * @param text Source bytes.
 * @param length Source byte count.
 * @param key Decoded parameter key.
 * @param start Output value start.
 * @param end Output value exclusive end.
 *
 * @return Returns 0 when found; -1 otherwise.
 */
static inline int pkgtool_http_message_parameter_find(
    struct pkgtool_http_message *this,
    const char *text, size_t length, const char *key, size_t *start,
    size_t *end) {
    size_t cursor = 0U;
    if (text == NULL || key == NULL || start == NULL || end == NULL)
        return -1;
    while (cursor < length) {
        size_t item_end = cursor;
        size_t equals;
        while (item_end < length && text[item_end] != '&')
            ++item_end;
        equals = cursor;
        while (equals < item_end && text[equals] != '=')
            ++equals;
        if (pkgtool_http_message_parameter_key_equal(
                this, text, cursor, equals, key)) {
            *start = equals < item_end ? equals + 1U : item_end;
            *end = item_end;
            return 0;
        }
        if (item_end == length)
            break;
        cursor = item_end + 1U;
    }
    return -1;
}

/**
 * @brief Resolves a scalar or string source value.
 *
 * @return Returns 0 with source bytes or -1 when absent.
 */
static inline int pkgtool_http_message_resolve(
    struct pkgtool_http_message *this, const char *request_type,
    const char *key, const char **value, size_t *length, int *mode) {
    size_t start;
    size_t end;
    size_t header;
    if (this == NULL || this->state != PKGTOOL_HTTP_MESSAGE_COMPLETE ||
        request_type == NULL || key == NULL || value == NULL || length == NULL ||
        mode == NULL)
        return -1;
    *mode = PKGTOOL_HTTP_MESSAGE_SOURCE_RAW;
    if (pkgtool_http_message_case_equal(
            this, request_type, strlen(request_type), "AUTO", 4U)) {
        if (this->body_length > 0U &&
            strcmp(this->method, "GET") != 0 &&
            strcmp(this->method, "HEAD") != 0)
            request_type = "BODY";
        else
            request_type = "GET";
    }
    if (pkgtool_http_message_case_equal(
            this, request_type, strlen(request_type), "GET", 3U) ||
        pkgtool_http_message_case_equal(
            this, request_type, strlen(request_type), "QUERY", 5U)) {
        if (pkgtool_http_message_parameter_find(
                this, this->query, strlen(this->query), key, &start, &end) != 0)
            return -1;
        *value = this->query + start;
        *length = end - start;
        *mode = PKGTOOL_HTTP_MESSAGE_SOURCE_URL;
        return 0;
    }
    if (pkgtool_http_message_case_equal(
            this, request_type, strlen(request_type), "HEADER", 6U)) {
        header = pkgtool_http_message_header_find(this, key);
        if (header == SIZE_MAX)
            return -1;
        *value = this->header_value[header];
        *length = strlen(this->header_value[header]);
        return 0;
    }
    if (pkgtool_http_message_case_equal(
            this, request_type, strlen(request_type), "RAW_BODY", 8U)) {
        *value = this->source + this->body_offset;
        *length = this->body_length;
        return 0;
    }
    if (pkgtool_http_message_case_equal(
            this, request_type, strlen(request_type), "POST", 4U) ||
        pkgtool_http_message_case_equal(
            this, request_type, strlen(request_type), "PUT", 3U) ||
        pkgtool_http_message_case_equal(
            this, request_type, strlen(request_type), "PATCH", 5U) ||
        pkgtool_http_message_case_equal(
            this, request_type, strlen(request_type), "DELETE", 6U) ||
        pkgtool_http_message_case_equal(
            this, request_type, strlen(request_type), "BODY", 4U) ||
        pkgtool_http_message_case_equal(
            this, request_type, strlen(request_type), "JSON", 4U) ||
        pkgtool_http_message_case_equal(
            this, request_type, strlen(request_type), "FORM", 4U)) {
        int wants_json = pkgtool_http_message_case_equal(
            this, request_type, strlen(request_type), "JSON", 4U);
        int wants_form = pkgtool_http_message_case_equal(
            this, request_type, strlen(request_type), "FORM", 4U);
        header = pkgtool_http_message_header_find(this, "Content-Type");
        if (!wants_json && !wants_form && header != SIZE_MAX &&
            (pkgtool_http_message_token_find(
                 this, this->header_value[header],
                 strlen(this->header_value[header]), "application/json") ||
             pkgtool_http_message_token_find(
                 this, this->header_value[header],
                 strlen(this->header_value[header]), "+json")))
            wants_json = 1;
        if (wants_json) {
            *value = this->source + this->body_offset;
            *length = this->body_length;
            *mode = PKGTOOL_HTTP_MESSAGE_SOURCE_JSON;
            return 0;
        }
        if (pkgtool_http_message_parameter_find(
                this, this->source + this->body_offset, this->body_length, key,
                &start, &end) != 0)
            return -1;
        *value = this->source + this->body_offset + start;
        *length = end - start;
        *mode = PKGTOOL_HTTP_MESSAGE_SOURCE_URL;
        return 0;
    }
    return -1;
}

/**
 * @brief Parses one JSON scalar using the requested data type.
 *
 * @param this HTTP message.
 * @param json_message Parsed JSON request body.
 * @param member JSON member token.
 * @param data_type Requested data type.
 * @param output Typed output.
 *
 * @return Returns 0 on success; -1 on type mismatch or conversion failure.
 */
static inline int pkgtool_http_message_json_scalar(
    struct pkgtool_http_message *this, struct pkgtool_json *json_message,
    size_t member, const char *data_type,
    union pkgtool_http_message_value *output) {
    int token_type = pkgtool_json_token_type(json_message, member);
    if (pkgtool_http_message_case_equal(
            this, data_type, strlen(data_type), "bool", 4U) ||
        pkgtool_http_message_case_equal(
            this, data_type, strlen(data_type), "boolean", 7U)) {
        return pkgtool_json_boolean(json_message, member, &output->boolean);
    }
    if (token_type != PKGTOOL_JSON_TYPE_NUMBER)
        return -1;
    {
        char buffer[128];
        char *end = NULL;
        size_t start = pkgtool_json_token_start(json_message, member);
        size_t finish = pkgtool_json_token_end(json_message, member);
        if (finish <= start || finish - start >= sizeof(buffer))
            return -1;
        memcpy(buffer, json_message->source + start, finish - start);
        buffer[finish - start] = '\0';
        if (pkgtool_http_message_case_equal(
                this, data_type, strlen(data_type), "int", 3U) ||
            pkgtool_http_message_case_equal(
                this, data_type, strlen(data_type), "integer", 7U) ||
            pkgtool_http_message_case_equal(
                this, data_type, strlen(data_type), "int64", 5U)) {
            long long parsed;
            errno = 0;
            parsed = strtoll(buffer, &end, 10);
            if (errno == ERANGE || end == buffer || *end != '\0')
                return -1;
            output->integer = (int64_t)parsed;
            return 0;
        }
        if (pkgtool_http_message_case_equal(
                this, data_type, strlen(data_type), "uint", 4U) ||
            pkgtool_http_message_case_equal(
                this, data_type, strlen(data_type), "unsigned", 8U) ||
            pkgtool_http_message_case_equal(
                this, data_type, strlen(data_type), "uint64", 6U)) {
            unsigned long long parsed;
            if (buffer[0] < '0' || buffer[0] > '9')
                return -1;
            errno = 0;
            parsed = strtoull(buffer, &end, 10);
            if (errno == ERANGE || end == buffer || *end != '\0')
                return -1;
            output->unsigned_integer = (uint64_t)parsed;
            return 0;
        }
        if (pkgtool_http_message_case_equal(
                this, data_type, strlen(data_type), "double", 6U) ||
            pkgtool_http_message_case_equal(
                this, data_type, strlen(data_type), "number", 6U)) {
            double parsed;
            errno = 0;
            parsed = strtod(buffer, &end);
            if (errno == ERANGE || end == buffer || *end != '\0')
                return -1;
            output->number = parsed;
            return 0;
        }
        if (pkgtool_http_message_case_equal(
                this, data_type, strlen(data_type), "float", 5U)) {
            float parsed;
            errno = 0;
            parsed = strtof(buffer, &end);
            if (errno == ERANGE || end == buffer || *end != '\0')
                return -1;
            output->single = parsed;
            return 0;
        }
    }
    return -1;
}

/**
 * @brief Copies and, when required, URL-decodes one scalar source.
 *
 * @param value Source bytes.
 * @param length Source byte count.
 * @param mode Raw or URL source mode.
 * @param output NUL-terminated output.
 * @param capacity Output capacity including NUL.
 *
 * @return Returns 0 on success; -1 on malformed input or insufficient capacity.
 */
static inline int pkgtool_http_message_scalar_text(
    struct pkgtool_http_message *this,
    const char *value, size_t length, int mode, char *output,
    size_t capacity) {
    size_t position = 0U;
    size_t written = 0U;
    if (value == NULL || output == NULL || capacity == 0U)
        return -1;
    if (mode == PKGTOOL_HTTP_MESSAGE_SOURCE_RAW) {
        if (length >= capacity)
            return -1;
        memcpy(output, value, length);
        output[length] = '\0';
        return 0;
    }
    if (mode != PKGTOOL_HTTP_MESSAGE_SOURCE_URL)
        return -1;
    while (position < length) {
        char decoded;
        if (pkgtool_http_message_url_next(
                this, value, length, &position, &decoded) < 0 ||
            decoded == '\0' || written + 1U >= capacity)
            return -1;
        output[written++] = decoded;
    }
    output[written] = '\0';
    return 0;
}

/**
 * @brief Parses one URL/form or header scalar using the requested type.
 *
 * @param this HTTP message.
 * @param value Source bytes.
 * @param length Source byte count.
 * @param mode Raw or URL source mode.
 * @param data_type Requested data type.
 * @param output Typed output.
 *
 * @return Returns 0 on success; -1 on type mismatch or conversion failure.
 */
static inline int pkgtool_http_message_text_scalar(
    struct pkgtool_http_message *this, const char *value, size_t length,
    int mode, const char *data_type,
    union pkgtool_http_message_value *output) {
    char buffer[128];
    char *end = NULL;
    if (pkgtool_http_message_scalar_text(
            this, value, length, mode, buffer, sizeof(buffer)) != 0)
        return -1;
    if (pkgtool_http_message_case_equal(
            this, data_type, strlen(data_type), "bool", 4U) ||
        pkgtool_http_message_case_equal(
            this, data_type, strlen(data_type), "boolean", 7U)) {
        if (strcmp(buffer, "true") == 0 || strcmp(buffer, "1") == 0) {
            output->boolean = 1;
            return 0;
        }
        if (strcmp(buffer, "false") == 0 || strcmp(buffer, "0") == 0) {
            output->boolean = 0;
            return 0;
        }
        return -1;
    }
    if (pkgtool_http_message_case_equal(
            this, data_type, strlen(data_type), "uint", 4U) ||
        pkgtool_http_message_case_equal(
            this, data_type, strlen(data_type), "unsigned", 8U) ||
        pkgtool_http_message_case_equal(
            this, data_type, strlen(data_type), "uint64", 6U)) {
        unsigned long long parsed;
        if (buffer[0] < '0' || buffer[0] > '9')
            return -1;
        errno = 0;
        parsed = strtoull(buffer, &end, 10);
        if (errno == ERANGE || end == buffer || *end != '\0')
            return -1;
        output->unsigned_integer = (uint64_t)parsed;
        return 0;
    }
    if (pkgtool_http_message_case_equal(
            this, data_type, strlen(data_type), "double", 6U) ||
        pkgtool_http_message_case_equal(
            this, data_type, strlen(data_type), "number", 6U)) {
        double parsed;
        errno = 0;
        parsed = strtod(buffer, &end);
        if (errno == ERANGE || end == buffer || *end != '\0')
            return -1;
        output->number = parsed;
        return 0;
    }
    if (pkgtool_http_message_case_equal(
            this, data_type, strlen(data_type), "float", 5U)) {
        float parsed;
        errno = 0;
        parsed = strtof(buffer, &end);
        if (errno == ERANGE || end == buffer || *end != '\0')
            return -1;
        output->single = parsed;
        return 0;
    }
    if (pkgtool_http_message_case_equal(
            this, data_type, strlen(data_type), "int", 3U) ||
        pkgtool_http_message_case_equal(
            this, data_type, strlen(data_type), "integer", 7U) ||
        pkgtool_http_message_case_equal(
            this, data_type, strlen(data_type), "int64", 5U)) {
        long long parsed;
        errno = 0;
        parsed = strtoll(buffer, &end, 10);
        if (errno == ERANGE || end == buffer || *end != '\0')
            return -1;
        output->integer = (int64_t)parsed;
        return 0;
    }
    return -1;
}

/**
 * @brief Returns a cached typed pointer for one scalar field.
 *
 * @param this HTTP message.
 * @param request_type AUTO/GET/QUERY/POST/PUT/PATCH/DELETE/BODY/JSON/FORM/HEADER.
 * @param key Field key.
 * @param data_type int/uint/double/float/bool.
 *
 * @return Returns pointer into message-owned cache or NULL.
 */
static inline void *pkgtool_http_message_get(
    struct pkgtool_http_message *this, const char *request_type,
    const char *key, const char *data_type) {
    const char *value;
    size_t length;
    size_t slot;
    int mode;
    if (this == NULL || request_type == NULL || key == NULL ||
        data_type == NULL ||
        strlen(request_type) >= PKGTOOL_HTTP_MESSAGE_TYPE_CAPACITY ||
        strlen(data_type) >= PKGTOOL_HTTP_MESSAGE_TYPE_CAPACITY ||
        strlen(key) >= PKGTOOL_HTTP_MESSAGE_KEY_CAPACITY ||
        pkgtool_http_message_case_equal(
            this, data_type, strlen(data_type), "string", 6U))
        return NULL;
    if (pkgtool_http_message_resolve(
            this, request_type, key, &value, &length, &mode) != 0)
        return NULL;
    for (slot = 0U; slot < this->value_slot_count; ++slot) {
        if (pkgtool_http_message_case_equal(
                this, this->value_source[slot],
                strlen(this->value_source[slot]), request_type,
                strlen(request_type)) &&
            strcmp(this->value_key[slot], key) == 0 &&
            pkgtool_http_message_case_equal(
                this, this->value_type[slot],
                strlen(this->value_type[slot]), data_type,
                strlen(data_type)))
            return &this->value[slot];
    }
    if (this->value_slot_count >= PKGTOOL_HTTP_MESSAGE_MAX_VALUE_SLOTS)
        return NULL;
    if (mode == PKGTOOL_HTTP_MESSAGE_SOURCE_JSON) {
        struct pkgtool_json parsed;
        size_t root;
        size_t member;
        if (pkgtool_json_init(&parsed, value, length) != 0 ||
            pkgtool_json_parse(&parsed) != 0)
            return NULL;
        root = 0U;
        if (pkgtool_json_object_get(&parsed, root, key, &member) != 0)
            return NULL;
        if (pkgtool_http_message_json_scalar(
                this, &parsed, member, data_type,
                &this->value[this->value_slot_count]) != 0)
            return NULL;
    } else if (pkgtool_http_message_text_scalar(
                   this, value, length, mode, data_type,
                   &this->value[this->value_slot_count]) != 0) {
        return NULL;
    }
    memcpy(this->value_source[this->value_slot_count], request_type,
           strlen(request_type) + 1U);
    memcpy(this->value_key[this->value_slot_count], key, strlen(key) + 1U);
    memcpy(this->value_type[this->value_slot_count], data_type,
           strlen(data_type) + 1U);
    ++this->value_slot_count;
    return &this->value[this->value_slot_count - 1U];
}

/**
 * @brief Resolves, decodes and measures one string field.
 *
 * @return Returns 0 with decoded length; -1 when absent or malformed.
 */
static inline int pkgtool_http_message_string_length(
    struct pkgtool_http_message *this, const char *request_type,
    const char *key, size_t *output_length) {
    const char *value;
    size_t length;
    int mode;
    if (output_length != NULL)
        *output_length = 0U;
    if (this == NULL || request_type == NULL || key == NULL ||
        output_length == NULL ||
        pkgtool_http_message_resolve(
            this, request_type, key, &value, &length, &mode) != 0)
        return -1;
    if (mode == PKGTOOL_HTTP_MESSAGE_SOURCE_JSON) {
        struct pkgtool_json parsed;
        size_t root;
        size_t member;
        size_t json_position = 0U;
        size_t decoded_length = 0U;
        if (pkgtool_json_init(&parsed, value, length) != 0 ||
            pkgtool_json_parse(&parsed) != 0)
            return -1;
        root = 0U;
        if (pkgtool_json_object_get(&parsed, root, key, &member) != 0 ||
            pkgtool_json_token_type(&parsed, member) != PKGTOOL_JSON_TYPE_STRING)
            return -1;
        for (;;) {
            char decoded[4];
            size_t decoded_size;
            size_t index;
            int result = pkgtool_json_decode_next(
                &parsed, member, &json_position, decoded, &decoded_size);
            if (result == 1)
                break;
            if (result != 0)
                return -1;
            for (index = 0U; index < decoded_size; ++index) {
                if (decoded[index] == '\0')
                    return -1;
            }
            decoded_length += decoded_size;
        }
        *output_length = decoded_length;
    } else {
        size_t position = 0U;
        char ignored;
        size_t decoded_length = 0U;
        if (mode == PKGTOOL_HTTP_MESSAGE_SOURCE_RAW) {
            *output_length = length;
            return 0;
        }
        if (mode != PKGTOOL_HTTP_MESSAGE_SOURCE_URL)
            return -1;
        while (position < length) {
            if (pkgtool_http_message_url_next(
                    this, value, length, &position, &ignored) < 0 ||
                ignored == '\0')
                return -1;
            ++decoded_length;
        }
        *output_length = decoded_length;
    }
    return 0;
}

/**
 * @brief Extracts and decodes one string field into a caller buffer.
 *
 * @return Returns 0 on success; -1 when absent, malformed or undersized.
 */
static inline int pkgtool_http_message_string_copy(
    struct pkgtool_http_message *this, const char *request_type,
    const char *key, char *output, size_t capacity) {
    const char *value;
    size_t length;
    size_t required;
    size_t written = 0U;
    int mode;
    if (this == NULL || request_type == NULL || key == NULL ||
        output == NULL || capacity == 0U ||
        pkgtool_http_message_string_length(
            this, request_type, key, &required) != 0 ||
        required >= capacity ||
        pkgtool_http_message_resolve(
            this, request_type, key, &value, &length, &mode) != 0)
        return -1;
    if (mode == PKGTOOL_HTTP_MESSAGE_SOURCE_JSON) {
        struct pkgtool_json parsed;
        size_t root;
        size_t member;
        size_t json_position = 0U;
        if (pkgtool_json_init(&parsed, value, length) != 0 ||
            pkgtool_json_parse(&parsed) != 0)
            return -1;
        root = 0U;
        if (pkgtool_json_object_get(&parsed, root, key, &member) != 0 ||
            pkgtool_json_token_type(&parsed, member) != PKGTOOL_JSON_TYPE_STRING)
            return -1;
        for (;;) {
            char decoded[4];
            size_t decoded_size;
            size_t index;
            int result = pkgtool_json_decode_next(
                &parsed, member, &json_position, decoded, &decoded_size);
            if (result == 1)
                break;
            if (result != 0 || written + decoded_size >= capacity)
                return -1;
            for (index = 0U; index < decoded_size; ++index) {
                if (decoded[index] == '\0')
                    return -1;
            }
            memcpy(output + written, decoded, decoded_size);
            written += decoded_size;
        }
    } else {
        if (pkgtool_http_message_scalar_text(
                this, value, length, mode, output, capacity) != 0)
            return -1;
        return 0;
    }
    output[written] = '\0';
    return 0;
}

/**
 * @brief Tests whether a data type names a caller-buffer string.
 *
 * @param this HTTP message.
 * @param data_type Data type name.
 *
 * @return Returns 1 for string; otherwise 0.
 */
static inline int pkgtool_http_message_type_is_string(
    struct pkgtool_http_message *this, const char *data_type) {
    return data_type != NULL &&
        pkgtool_http_message_case_equal(
            this, data_type, strlen(data_type), "string", 6U);
}

/**
 * @brief Tests whether a data type has a supported scalar cache.
 *
 * @param this HTTP message.
 * @param data_type Data type name.
 *
 * @return Returns 1 when supported; otherwise 0.
 */
static inline int pkgtool_http_message_type_is_scalar(
    struct pkgtool_http_message *this, const char *data_type) {
    if (data_type == NULL)
        return 0;
    return pkgtool_http_message_case_equal(
               this, data_type, strlen(data_type), "int", 3U) ||
           pkgtool_http_message_case_equal(
               this, data_type, strlen(data_type), "integer", 7U) ||
           pkgtool_http_message_case_equal(
               this, data_type, strlen(data_type), "int64", 5U) ||
           pkgtool_http_message_case_equal(
               this, data_type, strlen(data_type), "uint", 4U) ||
           pkgtool_http_message_case_equal(
               this, data_type, strlen(data_type), "unsigned", 8U) ||
           pkgtool_http_message_case_equal(
               this, data_type, strlen(data_type), "uint64", 6U) ||
           pkgtool_http_message_case_equal(
               this, data_type, strlen(data_type), "double", 6U) ||
           pkgtool_http_message_case_equal(
               this, data_type, strlen(data_type), "number", 6U) ||
           pkgtool_http_message_case_equal(
               this, data_type, strlen(data_type), "float", 5U) ||
           pkgtool_http_message_case_equal(
               this, data_type, strlen(data_type), "bool", 4U) ||
           pkgtool_http_message_case_equal(
               this, data_type, strlen(data_type), "boolean", 7U);
}

/**
 * @brief Writes one cached scalar into its declared caller storage.
 *
 * @param this HTTP message.
 * @param data_type Data type name.
 * @param value Cached scalar.
 * @param output Caller output.
 *
 * @return Returns 0 on success; -1 for an unsupported type.
 */
static inline int pkgtool_http_message_write_scalar(
    struct pkgtool_http_message *this, const char *data_type,
    union pkgtool_http_message_value *value, void *output) {
    if (value == NULL || output == NULL)
        return -1;
    if (pkgtool_http_message_case_equal(
            this, data_type, strlen(data_type), "bool", 4U) ||
        pkgtool_http_message_case_equal(
            this, data_type, strlen(data_type), "boolean", 7U)) {
        *(int *)output = value->boolean;
        return 0;
    }
    if (pkgtool_http_message_case_equal(
            this, data_type, strlen(data_type), "uint", 4U) ||
        pkgtool_http_message_case_equal(
            this, data_type, strlen(data_type), "unsigned", 8U) ||
        pkgtool_http_message_case_equal(
            this, data_type, strlen(data_type), "uint64", 6U)) {
        *(uint64_t *)output = value->unsigned_integer;
        return 0;
    }
    if (pkgtool_http_message_case_equal(
            this, data_type, strlen(data_type), "double", 6U) ||
        pkgtool_http_message_case_equal(
            this, data_type, strlen(data_type), "number", 6U)) {
        *(double *)output = value->number;
        return 0;
    }
    if (pkgtool_http_message_case_equal(
            this, data_type, strlen(data_type), "float", 5U)) {
        *(float *)output = value->single;
        return 0;
    }
    if (pkgtool_http_message_case_equal(
            this, data_type, strlen(data_type), "int", 3U) ||
        pkgtool_http_message_case_equal(
            this, data_type, strlen(data_type), "integer", 7U) ||
        pkgtool_http_message_case_equal(
            this, data_type, strlen(data_type), "int64", 5U)) {
        *(int64_t *)output = value->integer;
        return 0;
    }
    return -1;
}

/**
 * @brief Validates and atomically binds a declarative field set.
 *
 * @param this HTTP message.
 * @param fields Field descriptors.
 * @param field_count Descriptor count; zero is valid.
 * @param error_index Optional failing descriptor index.
 *
 * @return Returns BIND_OK, BIND_ARGUMENT, BIND_MISSING,
 *         BIND_INVALID_VALUE, BIND_CAPACITY or BIND_UNSUPPORTED_TYPE.
 *
 * @note All fields are validated and converted before any caller output is
 *       written. Optional missing fields retain their preexisting output value.
 */
static inline int pkgtool_http_message_bind(
    struct pkgtool_http_message *this,
    const struct pkgtool_http_message_field *fields, size_t field_count,
    size_t *error_index) {
    size_t index;
    if (error_index != NULL)
        *error_index = SIZE_MAX;
    if (this == NULL || (field_count != 0U && fields == NULL))
        return PKGTOOL_HTTP_MESSAGE_BIND_ARGUMENT;
    for (index = 0U; index < field_count; ++index) {
        const char *request_type = fields[index].request_type == NULL
            ? "AUTO" : fields[index].request_type;
        const char *value;
        size_t length;
        size_t string_length;
        int mode;
        if (fields[index].key == NULL || fields[index].data_type == NULL ||
            fields[index].output == NULL ||
            strlen(request_type) >= PKGTOOL_HTTP_MESSAGE_TYPE_CAPACITY ||
            strlen(fields[index].data_type) >=
                PKGTOOL_HTTP_MESSAGE_TYPE_CAPACITY ||
            strlen(fields[index].key) >= PKGTOOL_HTTP_MESSAGE_KEY_CAPACITY ||
            (fields[index].flags &
             ~(PKGTOOL_HTTP_MESSAGE_FIELD_REQUIRED)) != 0U) {
            if (error_index != NULL)
                *error_index = index;
            return PKGTOOL_HTTP_MESSAGE_BIND_ARGUMENT;
        }
        if (!pkgtool_http_message_type_is_string(
                this, fields[index].data_type) &&
            !pkgtool_http_message_type_is_scalar(
                this, fields[index].data_type)) {
            if (error_index != NULL)
                *error_index = index;
            return PKGTOOL_HTTP_MESSAGE_BIND_UNSUPPORTED_TYPE;
        }
        if (pkgtool_http_message_type_is_string(
                this, fields[index].data_type) &&
            fields[index].output_capacity == 0U) {
            if (error_index != NULL)
                *error_index = index;
            return PKGTOOL_HTTP_MESSAGE_BIND_ARGUMENT;
        }
        if (pkgtool_http_message_resolve(
                this, request_type, fields[index].key, &value, &length,
                &mode) != 0) {
            if ((fields[index].flags &
                 PKGTOOL_HTTP_MESSAGE_FIELD_REQUIRED) == 0U)
                continue;
            if (error_index != NULL)
                *error_index = index;
            return PKGTOOL_HTTP_MESSAGE_BIND_MISSING;
        }
        if (pkgtool_http_message_type_is_string(
                this, fields[index].data_type)) {
            if (pkgtool_http_message_string_length(
                    this, request_type, fields[index].key,
                    &string_length) != 0) {
                if (error_index != NULL)
                    *error_index = index;
                return PKGTOOL_HTTP_MESSAGE_BIND_INVALID_VALUE;
            }
            if (string_length >= fields[index].output_capacity) {
                if (error_index != NULL)
                    *error_index = index;
                return PKGTOOL_HTTP_MESSAGE_BIND_CAPACITY;
            }
        } else if (pkgtool_http_message_get(
                       this, request_type, fields[index].key,
                       fields[index].data_type) == NULL) {
            if (error_index != NULL)
                *error_index = index;
            return PKGTOOL_HTTP_MESSAGE_BIND_INVALID_VALUE;
        }
    }
    for (index = 0U; index < field_count; ++index) {
        const char *request_type = fields[index].request_type == NULL
            ? "AUTO" : fields[index].request_type;
        const char *value;
        size_t length;
        int mode;
        if (pkgtool_http_message_resolve(
                this, request_type, fields[index].key, &value, &length,
                &mode) != 0)
            continue;
        if (pkgtool_http_message_type_is_string(
                this, fields[index].data_type)) {
            if (pkgtool_http_message_string_copy(
                    this, request_type, fields[index].key,
                    (char *)fields[index].output,
                    fields[index].output_capacity) != 0) {
                if (error_index != NULL)
                    *error_index = index;
                return PKGTOOL_HTTP_MESSAGE_BIND_INVALID_VALUE;
            }
        } else {
            void *cached = pkgtool_http_message_get(
                this, request_type, fields[index].key,
                fields[index].data_type);
            if (cached == NULL ||
                pkgtool_http_message_write_scalar(
                    this, fields[index].data_type,
                    (union pkgtool_http_message_value *)cached,
                    fields[index].output) != 0) {
                if (error_index != NULL)
                    *error_index = index;
                return PKGTOOL_HTTP_MESSAGE_BIND_INVALID_VALUE;
            }
        }
    }
    return PKGTOOL_HTTP_MESSAGE_BIND_OK;
}

#endif
