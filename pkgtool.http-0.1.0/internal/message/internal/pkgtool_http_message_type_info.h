/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file pkgtool_http_message_type_info.h
 * @brief Defines the normalized description of one supported C-like field type.
 */
#ifndef PKGTOOL_HTTP_MESSAGE_TYPE_INFO_H
#define PKGTOOL_HTTP_MESSAGE_TYPE_INFO_H

#include <errno.h>
#include <limits.h>
#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "pkgtool_json.h"

#define PKGTOOL_HTTP_MESSAGE_TYPE_SIGNED 1
#define PKGTOOL_HTTP_MESSAGE_TYPE_UNSIGNED 2
#define PKGTOOL_HTTP_MESSAGE_TYPE_FLOAT 3
#define PKGTOOL_HTTP_MESSAGE_TYPE_DOUBLE 4
#define PKGTOOL_HTTP_MESSAGE_TYPE_BOOL 5
#define PKGTOOL_HTTP_MESSAGE_TYPE_CHAR 6
#define PKGTOOL_HTTP_MESSAGE_TYPE_STRING 7
#define PKGTOOL_HTTP_MESSAGE_TYPE_FILE 8
#define PKGTOOL_HTTP_MESSAGE_TYPE_COOKIE 9
#define PKGTOOL_HTTP_MESSAGE_TYPE_HEADER 10
#define PKGTOOL_HTTP_MESSAGE_TYPE_TRAILER 11
#define PKGTOOL_HTTP_MESSAGE_TYPE_PART 12

/**
 * @brief One normalized scalar, array or char-pointer field type.
 */
struct pkgtool_http_message_type_info {
    int kind;
    size_t size;
    int is_array;
    int is_string;
    int64_t signed_min;
    int64_t signed_max;
    uint64_t unsigned_max;
};

/** @brief Reads the normalized type kind. @param this Type info. @return Kind. */
static inline int pkgtool_http_message_type_info_get_kind(
    const struct pkgtool_http_message_type_info *this) { return this->kind; }
/** @brief Sets the normalized type kind. @param this Type info. @param value Kind. @return 0. */
static inline int pkgtool_http_message_type_info_set_kind(
    struct pkgtool_http_message_type_info *this, int value) { this->kind = value; return 0; }
/** @brief Reads element size. @param this Type info. @return Size. */
static inline size_t pkgtool_http_message_type_info_get_size(
    const struct pkgtool_http_message_type_info *this) { return this->size; }
/** @brief Sets element size. @param this Type info. @param value Size. @return 0. */
static inline int pkgtool_http_message_type_info_set_size(
    struct pkgtool_http_message_type_info *this, size_t value) { this->size = value; return 0; }
/** @brief Reads array flag. @param this Type info. @return Non-zero when array. */
static inline int pkgtool_http_message_type_info_get_is_array(
    const struct pkgtool_http_message_type_info *this) { return this->is_array; }
/** @brief Sets array flag. @param this Type info. @param value Flag. @return 0. */
static inline int pkgtool_http_message_type_info_set_is_array(
    struct pkgtool_http_message_type_info *this, int value) { this->is_array = value != 0; return 0; }
/** @brief Reads string flag. @param this Type info. @return Non-zero when string. */
static inline int pkgtool_http_message_type_info_get_is_string(
    const struct pkgtool_http_message_type_info *this) { return this->is_string; }
/** @brief Sets string flag. @param this Type info. @param value Flag. @return 0. */
static inline int pkgtool_http_message_type_info_set_is_string(
    struct pkgtool_http_message_type_info *this, int value) { this->is_string = value != 0; return 0; }
/** @brief Reads signed minimum. @param this Type info. @return Minimum. */
static inline int64_t pkgtool_http_message_type_info_get_signed_min(
    const struct pkgtool_http_message_type_info *this) { return this->signed_min; }
/** @brief Sets signed minimum. @param this Type info. @param value Minimum. @return 0. */
static inline int pkgtool_http_message_type_info_set_signed_min(
    struct pkgtool_http_message_type_info *this, int64_t value) { this->signed_min = value; return 0; }
/** @brief Reads signed maximum. @param this Type info. @return Maximum. */
static inline int64_t pkgtool_http_message_type_info_get_signed_max(
    const struct pkgtool_http_message_type_info *this) { return this->signed_max; }
/** @brief Sets signed maximum. @param this Type info. @param value Maximum. @return 0. */
static inline int pkgtool_http_message_type_info_set_signed_max(
    struct pkgtool_http_message_type_info *this, int64_t value) { this->signed_max = value; return 0; }
/** @brief Reads unsigned maximum. @param this Type info. @return Maximum. */
static inline uint64_t pkgtool_http_message_type_info_get_unsigned_max(
    const struct pkgtool_http_message_type_info *this) { return this->unsigned_max; }
/** @brief Sets unsigned maximum. @param this Type info. @param value Maximum. @return 0. */
static inline int pkgtool_http_message_type_info_set_unsigned_max(
    struct pkgtool_http_message_type_info *this, uint64_t value) { this->unsigned_max = value; return 0; }
/** @brief Initializes empty type info. @param this Type info. @return 0. */
static inline int pkgtool_http_message_type_info_init(
    struct pkgtool_http_message_type_info *this) {
    if (this == NULL) return -1;
    memset(this, 0, sizeof(*this));
    return 0;
}
/** @brief Releases type info. @param this Type info. @return 0. */
static inline int pkgtool_http_message_type_info_release(
    struct pkgtool_http_message_type_info *this) {
    return pkgtool_http_message_type_info_init(this);
}


/* METHODS:type_info */

/**
 * @brief Resolves one C-like scalar or array type.
 *
 * @param data_type Type text.
 * @param info Output type information.
 *
 * @return Returns 0 on success; -1 for unsupported input.
 */
static inline int pkgtool_http_message_type_info_parse(
    struct pkgtool_http_message_type_info *this, const char *data_type) {
    size_t length;
    size_t base_length;
    int array = 0;
    if (data_type == NULL || this == NULL)
        return -1;
    length = strlen(data_type);
    if (length >= 2U && data_type[length - 2U] == '[' &&
        data_type[length - 1U] == ']') {
        array = 1;
        base_length = length - 2U;
    } else {
        base_length = length;
    }
    memset(this, 0, sizeof(*this));
    this->is_array = array;
#define PKGTOOL_HTTP_MESSAGE_TYPE_IS(text) \
    (base_length == sizeof(text) - 1U && \
     memcmp(data_type, text, sizeof(text) - 1U) == 0)
    if (PKGTOOL_HTTP_MESSAGE_TYPE_IS("http_header") ||
        PKGTOOL_HTTP_MESSAGE_TYPE_IS("http_header*")) {
        if (array)
            return -1;
        this->kind = PKGTOOL_HTTP_MESSAGE_TYPE_HEADER;
        this->size = sizeof(void *);
        return 0;
    }
    if (PKGTOOL_HTTP_MESSAGE_TYPE_IS("http_trailer") ||
        PKGTOOL_HTTP_MESSAGE_TYPE_IS("http_trailer*")) {
        if (array)
            return -1;
        this->kind = PKGTOOL_HTTP_MESSAGE_TYPE_TRAILER;
        this->size = sizeof(void *);
        return 0;
    }
    if (PKGTOOL_HTTP_MESSAGE_TYPE_IS("cookie") ||
        PKGTOOL_HTTP_MESSAGE_TYPE_IS("cookie*")) {
        if (array)
            return -1;
        this->kind = PKGTOOL_HTTP_MESSAGE_TYPE_COOKIE;
        this->size = sizeof(void *);
        return 0;
    }
    if (PKGTOOL_HTTP_MESSAGE_TYPE_IS("http_file") ||
        PKGTOOL_HTTP_MESSAGE_TYPE_IS("http_file*")) {
        if (array)
            return -1;
        this->kind = PKGTOOL_HTTP_MESSAGE_TYPE_FILE;
        this->size = sizeof(void *);
        return 0;
    }
    if (PKGTOOL_HTTP_MESSAGE_TYPE_IS("http_part") ||
        PKGTOOL_HTTP_MESSAGE_TYPE_IS("http_part*")) {
        if (array)
            return -1;
        this->kind = PKGTOOL_HTTP_MESSAGE_TYPE_PART;
        this->size = sizeof(void *);
        return 0;
    }
    if (PKGTOOL_HTTP_MESSAGE_TYPE_IS("char*")) {
        if (array)
            return -1;
        this->kind = PKGTOOL_HTTP_MESSAGE_TYPE_STRING;
        this->size = sizeof(char *);
        this->is_string = 1;
        return 0;
    }
#undef PKGTOOL_HTTP_MESSAGE_TYPE_IS
#define PKGTOOL_HTTP_MESSAGE_TYPE_SET(kind_value, type) \
    do { \
        this->kind = (kind_value); \
        this->size = sizeof(type); \
    } while (0)
    if (base_length == 4U && memcmp(data_type, "char", 4U) == 0) {
        PKGTOOL_HTTP_MESSAGE_TYPE_SET(PKGTOOL_HTTP_MESSAGE_TYPE_CHAR, char);
        this->signed_min = CHAR_MIN;
        this->signed_max = CHAR_MAX;
        this->is_string = array;
    } else if (base_length == 11U &&
               memcmp(data_type, "signed char", 11U) == 0) {
        PKGTOOL_HTTP_MESSAGE_TYPE_SET(
            PKGTOOL_HTTP_MESSAGE_TYPE_SIGNED, signed char);
        this->signed_min = SCHAR_MIN;
        this->signed_max = SCHAR_MAX;
    } else if (base_length == 13U &&
               memcmp(data_type, "unsigned char", 13U) == 0) {
        PKGTOOL_HTTP_MESSAGE_TYPE_SET(
            PKGTOOL_HTTP_MESSAGE_TYPE_UNSIGNED, unsigned char);
        this->unsigned_max = UCHAR_MAX;
    } else if (base_length == 5U &&
               memcmp(data_type, "short", 5U) == 0) {
        PKGTOOL_HTTP_MESSAGE_TYPE_SET(
            PKGTOOL_HTTP_MESSAGE_TYPE_SIGNED, short);
        this->signed_min = SHRT_MIN;
        this->signed_max = SHRT_MAX;
    } else if (base_length == 14U &&
               memcmp(data_type, "unsigned short", 14U) == 0) {
        PKGTOOL_HTTP_MESSAGE_TYPE_SET(
            PKGTOOL_HTTP_MESSAGE_TYPE_UNSIGNED, unsigned short);
        this->unsigned_max = USHRT_MAX;
    } else if (base_length == 3U &&
               memcmp(data_type, "int", 3U) == 0) {
        PKGTOOL_HTTP_MESSAGE_TYPE_SET(
            PKGTOOL_HTTP_MESSAGE_TYPE_SIGNED, int);
        this->signed_min = INT_MIN;
        this->signed_max = INT_MAX;
    } else if (base_length == 12U &&
               memcmp(data_type, "unsigned int", 12U) == 0) {
        PKGTOOL_HTTP_MESSAGE_TYPE_SET(
            PKGTOOL_HTTP_MESSAGE_TYPE_UNSIGNED, unsigned int);
        this->unsigned_max = UINT_MAX;
    } else if (base_length == 4U &&
               memcmp(data_type, "long", 4U) == 0) {
        PKGTOOL_HTTP_MESSAGE_TYPE_SET(
            PKGTOOL_HTTP_MESSAGE_TYPE_SIGNED, long);
        this->signed_min = LONG_MIN;
        this->signed_max = LONG_MAX;
    } else if (base_length == 13U &&
               memcmp(data_type, "unsigned long", 13U) == 0) {
        PKGTOOL_HTTP_MESSAGE_TYPE_SET(
            PKGTOOL_HTTP_MESSAGE_TYPE_UNSIGNED, unsigned long);
        this->unsigned_max = ULONG_MAX;
    } else if (base_length == 9U &&
               memcmp(data_type, "long long", 9U) == 0) {
        PKGTOOL_HTTP_MESSAGE_TYPE_SET(
            PKGTOOL_HTTP_MESSAGE_TYPE_SIGNED, long long);
        this->signed_min = LLONG_MIN;
        this->signed_max = LLONG_MAX;
    } else if (base_length == 18U &&
               memcmp(data_type, "unsigned long long", 18U) == 0) {
        PKGTOOL_HTTP_MESSAGE_TYPE_SET(
            PKGTOOL_HTTP_MESSAGE_TYPE_UNSIGNED, unsigned long long);
        this->unsigned_max = ULLONG_MAX;
    } else if (base_length == 5U &&
               memcmp(data_type, "float", 5U) == 0) {
        PKGTOOL_HTTP_MESSAGE_TYPE_SET(
            PKGTOOL_HTTP_MESSAGE_TYPE_FLOAT, float);
    } else if (base_length == 6U &&
               memcmp(data_type, "double", 6U) == 0) {
        PKGTOOL_HTTP_MESSAGE_TYPE_SET(
            PKGTOOL_HTTP_MESSAGE_TYPE_DOUBLE, double);
    } else if (base_length == 4U &&
               memcmp(data_type, "bool", 4U) == 0) {
        PKGTOOL_HTTP_MESSAGE_TYPE_SET(
            PKGTOOL_HTTP_MESSAGE_TYPE_BOOL, bool);
    } else {
        return -1;
    }
#undef PKGTOOL_HTTP_MESSAGE_TYPE_SET
    return 0;
}

/**
 * @brief Tests whether a parsed type is a request string.
 *
 * @param info Parsed type.
 *
 * @return Returns 1 for char* or char[]; otherwise 0.
 */
static inline int pkgtool_http_message_type_info_is_input_string(
    const struct pkgtool_http_message_type_info *this) {
    return this != NULL &&
        (this->kind == PKGTOOL_HTTP_MESSAGE_TYPE_STRING ||
         (this->kind == PKGTOOL_HTTP_MESSAGE_TYPE_CHAR && this->is_array));
}

/**
 * @brief Writes one signed integer into an exact-width array element.
 *
 * @param size Element size.
 * @param value Signed value.
 * @param output Element destination.
 *
 * @return Returns 0 on success; -1 for unsupported size.
 */
static inline int pkgtool_http_message_type_info_write_signed(
    const struct pkgtool_http_message_type_info *this, size_t size,
    int64_t value, void *output) {
    (void)this;
    if (output == NULL)
        return -1;
    switch (size) {
    case 1U: *(signed char *)output = (signed char)value; return 0;
    case 2U: *(short *)output = (short)value; return 0;
    case 4U: *(int *)output = (int)value; return 0;
    case 8U: *(long long *)output = (long long)value; return 0;
    default: return -1;
    }
}

/**
 * @brief Writes one unsigned integer into an exact-width array element.
 *
 * @param size Element size.
 * @param value Unsigned value.
 * @param output Element destination.
 *
 * @return Returns 0 on success; -1 for unsupported size.
 */
static inline int pkgtool_http_message_type_info_write_unsigned(
    const struct pkgtool_http_message_type_info *this, size_t size,
    uint64_t value, void *output) {
    (void)this;
    if (output == NULL)
        return -1;
    switch (size) {
    case 1U: *(unsigned char *)output = (unsigned char)value; return 0;
    case 2U: *(unsigned short *)output = (unsigned short)value; return 0;
    case 4U: *(unsigned int *)output = (unsigned int)value; return 0;
    case 8U:
        *(unsigned long long *)output = (unsigned long long)value;
        return 0;
    default:
        return -1;
    }
}

/**
 * @brief Parses one scalar text value into one exact C array element.
 *
 * @param type Parsed type.
 * @param text Text bytes.
 * @param length Text byte count.
 * @param output Element destination.
 *
 * @return Returns 0 on success; -1 on malformed/range/type failure.
 */
static inline int pkgtool_http_message_type_info_parse_text_value(
    const struct pkgtool_http_message_type_info *this, const char *text,
    size_t length, void *output) {
    char buffer[128];
    char *end = NULL;
    if (this == NULL || text == NULL || output == NULL ||
        length >= sizeof(buffer))
        return -1;
    memcpy(buffer, text, length);
    buffer[length] = '\0';
    if (this->kind == PKGTOOL_HTTP_MESSAGE_TYPE_SIGNED ||
        this->kind == PKGTOOL_HTTP_MESSAGE_TYPE_CHAR) {
        long long parsed;
        errno = 0;
        parsed = strtoll(buffer, &end, 10);
        if (errno == ERANGE || end == buffer || *end != '\0' ||
            parsed < this->signed_min || parsed > this->signed_max)
            return -1;
        return pkgtool_http_message_type_info_write_signed(
            this, this->size, (int64_t)parsed, output);
    }
    if (this->kind == PKGTOOL_HTTP_MESSAGE_TYPE_UNSIGNED) {
        unsigned long long parsed;
        if (buffer[0] < '0' || buffer[0] > '9')
            return -1;
        errno = 0;
        parsed = strtoull(buffer, &end, 10);
        if (errno == ERANGE || end == buffer || *end != '\0' ||
            parsed > this->unsigned_max)
            return -1;
        return pkgtool_http_message_type_info_write_unsigned(
            this, this->size, (uint64_t)parsed, output);
    }
    if (this->kind == PKGTOOL_HTTP_MESSAGE_TYPE_FLOAT) {
        float parsed;
        errno = 0;
        parsed = strtof(buffer, &end);
        if (errno == ERANGE || end == buffer || *end != '\0' ||
            !isfinite(parsed))
            return -1;
        *(float *)output = parsed;
        return 0;
    }
    if (this->kind == PKGTOOL_HTTP_MESSAGE_TYPE_DOUBLE) {
        double parsed;
        errno = 0;
        parsed = strtod(buffer, &end);
        if (errno == ERANGE || end == buffer || *end != '\0' ||
            !isfinite(parsed))
            return -1;
        *(double *)output = parsed;
        return 0;
    }
    if (this->kind == PKGTOOL_HTTP_MESSAGE_TYPE_BOOL) {
        if (strcmp(buffer, "true") == 0 || strcmp(buffer, "1") == 0) {
            *(bool *)output = true;
            return 0;
        }
        if (strcmp(buffer, "false") == 0 || strcmp(buffer, "0") == 0) {
            *(bool *)output = false;
            return 0;
        }
    }
    return -1;
}

/**
 * @brief Parses one JSON primitive token into an exact C array element.
 *
 * @param type Parsed type.
 * @param json Parsed JSON document.
 * @param token Token index.
 * @param output Element destination.
 *
 * @return Returns 0 on success; -1 on malformed/type failure.
 */
static inline int pkgtool_http_message_type_info_parse_json_element(
    const struct pkgtool_http_message_type_info *this,
    struct pkgtool_json *json, size_t token, void *output) {
    int token_type = pkgtool_json_token_type(json, token);
    if (this->kind == PKGTOOL_HTTP_MESSAGE_TYPE_BOOL) {
        int value;
        if (pkgtool_json_boolean(json, token, &value) != 0)
            return -1;
        *(bool *)output = value != 0;
        return 0;
    }
    if (token_type != PKGTOOL_JSON_TYPE_NUMBER)
        return -1;
    {
        size_t start = pkgtool_json_token_start(json, token);
        size_t end = pkgtool_json_token_end(json, token);
        if (end <= start)
            return -1;
        return pkgtool_http_message_type_info_parse_text_value(
            this, json->source + start, end - start, output);
    }
}

/**
 * @brief Reads one signed scalar from a byte-addressed structure field.
 *
 * @param size Scalar size.
 * @param source Source bytes.
 * @param output Signed value.
 *
 * @return Returns 0 on success; -1 for unsupported size.
 */
static inline int pkgtool_http_message_type_info_read_signed(
    const struct pkgtool_http_message_type_info *this,
    size_t size, const void *source, int64_t *output) {
    (void)this;
    if (source == NULL || output == NULL)
        return -1;
    switch (size) {
    case 1U: {
        signed char value;
        memcpy(&value, source, sizeof(value));
        *output = value;
        return 0;
    }
    case 2U: {
        short value;
        memcpy(&value, source, sizeof(value));
        *output = value;
        return 0;
    }
    case 4U: {
        int value;
        memcpy(&value, source, sizeof(value));
        *output = value;
        return 0;
    }
    case 8U: {
        long long value;
        memcpy(&value, source, sizeof(value));
        *output = value;
        return 0;
    }
    default: return -1;
    }
}

/**
 * @brief Reads one unsigned scalar from a byte-addressed structure field.
 *
 * @param size Scalar size.
 * @param source Source bytes.
 * @param output Unsigned value.
 *
 * @return Returns 0 on success; -1 for unsupported size.
 */
static inline int pkgtool_http_message_type_info_read_unsigned(
    const struct pkgtool_http_message_type_info *this,
    size_t size, const void *source, uint64_t *output) {
    (void)this;
    if (source == NULL || output == NULL)
        return -1;
    switch (size) {
    case 1U: {
        unsigned char value;
        memcpy(&value, source, sizeof(value));
        *output = value;
        return 0;
    }
    case 2U: {
        unsigned short value;
        memcpy(&value, source, sizeof(value));
        *output = value;
        return 0;
    }
    case 4U: {
        unsigned int value;
        memcpy(&value, source, sizeof(value));
        *output = value;
        return 0;
    }
    case 8U: {
        unsigned long long value;
        memcpy(&value, source, sizeof(value));
        *output = value;
        return 0;
    }
    default: return -1;
    }
}

#endif
