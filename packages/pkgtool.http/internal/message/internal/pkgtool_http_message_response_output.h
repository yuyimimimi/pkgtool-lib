/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file pkgtool_http_message_response_output.h
 * @brief Defines the growable byte output used during response serialization.
 */
#ifndef PKGTOOL_HTTP_MESSAGE_RESPONSE_OUTPUT_H
#define PKGTOOL_HTTP_MESSAGE_RESPONSE_OUTPUT_H

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pkgtool_http_message_response_entry.h"
#include "pkgtool_http_message_type_info.h"

/**
 * @brief One temporary serialization buffer.
 */
struct pkgtool_http_message_response_output {
    char *data;
    size_t length;
    size_t capacity;
};

/** @brief Reads output data. @param this Output. @return Borrowed data. */
static inline char *pkgtool_http_message_response_output_get_data(
    const struct pkgtool_http_message_response_output *this) { return this->data; }
/** @brief Sets output data. @param this Output. @param value Owned data. @return 0. */
static inline int pkgtool_http_message_response_output_set_data(
    struct pkgtool_http_message_response_output *this, char *value) { this->data = value; return 0; }
/** @brief Reads output length. @param this Output. @return Byte count. */
static inline size_t pkgtool_http_message_response_output_get_length(
    const struct pkgtool_http_message_response_output *this) { return this->length; }
/** @brief Sets output length. @param this Output. @param value Byte count. @return 0. */
static inline int pkgtool_http_message_response_output_set_length(
    struct pkgtool_http_message_response_output *this, size_t value) { this->length = value; return 0; }
/** @brief Reads output capacity. @param this Output. @return Capacity. */
static inline size_t pkgtool_http_message_response_output_get_capacity(
    const struct pkgtool_http_message_response_output *this) { return this->capacity; }
/** @brief Sets output capacity. @param this Output. @param value Capacity. @return 0. */
static inline int pkgtool_http_message_response_output_set_capacity(
    struct pkgtool_http_message_response_output *this, size_t value) { this->capacity = value; return 0; }
/** @brief Initializes an empty output. @param this Output. @return 0. */
static inline int pkgtool_http_message_response_output_init(
    struct pkgtool_http_message_response_output *this) {
    if (this == NULL) return -1;
    memset(this, 0, sizeof(*this));
    return 0;
}
/** @brief Releases owned output storage. @param this Output. @return 0. */
static inline int pkgtool_http_message_response_output_release(
    struct pkgtool_http_message_response_output *this) {
    if (this == NULL) return -1;
    free(this->data);
    memset(this, 0, sizeof(*this));
    return 0;
}


/* METHODS:response_output */

/**
 * @brief Ensures one dynamic output buffer has room for more bytes.
 *
 * @param output Output buffer.
 * @param extra Additional byte count.
 *
 * @return Returns 0 on success; -1 on overflow/allocation failure.
 */
static inline int pkgtool_http_message_response_output_reserve(
    struct pkgtool_http_message_response_output *output, size_t extra) {
    size_t required;
    size_t capacity;
    char *resized;
    if (output == NULL || extra > SIZE_MAX - output->length - 1U)
        return -1;
    required = output->length + extra + 1U;
    if (required <= output->capacity)
        return 0;
    capacity = output->capacity == 0U ? 128U : output->capacity;
    while (capacity < required) {
        if (capacity > SIZE_MAX / 2U) {
            capacity = required;
            break;
        }
        capacity *= 2U;
    }
    resized = (char *)realloc(output->data, capacity);
    if (resized == NULL)
        return -1;
    output->data = resized;
    output->capacity = capacity;
    return 0;
}

/**
 * @brief Appends bounded bytes to one dynamic output buffer.
 *
 * @param output Output buffer.
 * @param data Bytes.
 * @param length Byte count.
 *
 * @return Returns 0 on success; -1 on allocation failure.
 */
static inline int pkgtool_http_message_response_output_append(
    struct pkgtool_http_message_response_output *output, const char *data,
    size_t length) {
    if (output == NULL || (length != 0U && data == NULL) ||
        pkgtool_http_message_response_output_reserve(output, length) != 0)
        return -1;
    if (length != 0U)
        memcpy(output->data + output->length, data, length);
    output->length += length;
    output->data[output->length] = '\0';
    return 0;
}

/**
 * @brief Appends one character to a dynamic output buffer.
 *
 * @param output Output buffer.
 * @param value Character.
 *
 * @return Returns 0 on success; -1 on allocation failure.
 */
static inline int pkgtool_http_message_response_output_char(
    struct pkgtool_http_message_response_output *output, char value) {
    if (output == NULL ||
        pkgtool_http_message_response_output_reserve(output, 1U) != 0)
        return -1;
    output->data[output->length++] = value;
    output->data[output->length] = '\0';
    return 0;
}

/**
 * @brief Formats one signed integer directly into an output buffer.
 *
 * @param output Output buffer.
 * @param value Integer value.
 *
 * @return Returns 0 on success; -1 on allocation/formatting failure.
 */
static inline int pkgtool_http_message_response_output_signed(
    struct pkgtool_http_message_response_output *output, int64_t value) {
    int length;
    if (output == NULL ||
        pkgtool_http_message_response_output_reserve(output, 32U) != 0)
        return -1;
    length = snprintf(
        output->data + output->length, output->capacity - output->length,
        "%lld", (long long)value);
    if (length < 0 ||
        (size_t)length >= output->capacity - output->length)
        return -1;
    output->length += (size_t)length;
    return 0;
}

/**
 * @brief Formats one unsigned integer directly into an output buffer.
 *
 * @param output Output buffer.
 * @param value Unsigned integer value.
 *
 * @return Returns 0 on success; -1 on allocation/formatting failure.
 */
static inline int pkgtool_http_message_response_output_unsigned(
    struct pkgtool_http_message_response_output *output, uint64_t value) {
    int length;
    if (output == NULL ||
        pkgtool_http_message_response_output_reserve(output, 32U) != 0)
        return -1;
    length = snprintf(
        output->data + output->length, output->capacity - output->length,
        "%llu", (unsigned long long)value);
    if (length < 0 ||
        (size_t)length >= output->capacity - output->length)
        return -1;
    output->length += (size_t)length;
    return 0;
}

/**
 * @brief Formats one finite double directly into an output buffer.
 *
 * @param output Output buffer.
 * @param value Double value.
 *
 * @return Returns 0 on success; -1 on allocation/formatting failure.
 */
static inline int pkgtool_http_message_response_output_double(
    struct pkgtool_http_message_response_output *output, double value) {
    int length;
    if (output == NULL || !isfinite(value) ||
        pkgtool_http_message_response_output_reserve(output, 64U) != 0)
        return -1;
    length = snprintf(
        output->data + output->length, output->capacity - output->length,
        "%.17g", value);
    if (length < 0 ||
        (size_t)length >= output->capacity - output->length)
        return -1;
    output->length += (size_t)length;
    return 0;
}

/**
 * @brief Appends a JSON-escaped string without surrounding quotes.
 *
 * @param output Output buffer.
 * @param text Source string.
 *
 * @return Returns 0 on success; -1 on allocation failure.
 */
static inline int pkgtool_http_message_response_output_json_escape(
    struct pkgtool_http_message_response_output *output, const char *text) {
    size_t index;
    if (output == NULL || text == NULL)
        return -1;
    for (index = 0U; text[index] != '\0'; ++index) {
        unsigned char value = (unsigned char)text[index];
        if (value == '"') {
            if (pkgtool_http_message_response_output_append(output, "\\\"", 2U) != 0)
                return -1;
        } else if (value == '\\') {
            if (pkgtool_http_message_response_output_append(output, "\\\\", 2U) != 0)
                return -1;
        } else if (value == '\b') {
            if (pkgtool_http_message_response_output_append(output, "\\b", 2U) != 0)
                return -1;
        } else if (value == '\f') {
            if (pkgtool_http_message_response_output_append(output, "\\f", 2U) != 0)
                return -1;
        } else if (value == '\n') {
            if (pkgtool_http_message_response_output_append(output, "\\n", 2U) != 0)
                return -1;
        } else if (value == '\r') {
            if (pkgtool_http_message_response_output_append(output, "\\r", 2U) != 0)
                return -1;
        } else if (value == '\t') {
            if (pkgtool_http_message_response_output_append(output, "\\t", 2U) != 0)
                return -1;
        } else if (value < 0x20U) {
            char escaped[6] = {'\\', 'u', '0', '0', '\0', '\0'};
            escaped[4] = "0123456789ABCDEF"[value >> 4U];
            escaped[5] = "0123456789ABCDEF"[value & 0x0fU];
            if (pkgtool_http_message_response_output_append(
                    output, escaped, sizeof(escaped)) != 0)
                return -1;
        } else if (pkgtool_http_message_response_output_char(
                       output, (char)value) != 0) {
            return -1;
        }
    }
    return 0;
}

/**
 * @brief Appends one URL/form-encoded string.
 *
 * @param output Output buffer.
 * @param text Source string.
 *
 * @return Returns 0 on success; -1 on allocation failure.
 */
static inline int pkgtool_http_message_response_output_url_encode(
    struct pkgtool_http_message_response_output *output, const char *text) {
    size_t index;
    if (output == NULL || text == NULL)
        return -1;
    for (index = 0U; text[index] != '\0'; ++index) {
        unsigned char value = (unsigned char)text[index];
        if ((value >= 'A' && value <= 'Z') ||
            (value >= 'a' && value <= 'z') ||
            (value >= '0' && value <= '9') ||
            value == '-' || value == '_' || value == '.' || value == '~') {
            if (pkgtool_http_message_response_output_char(
                    output, (char)value) != 0)
                return -1;
        } else if (value == ' ') {
            if (pkgtool_http_message_response_output_char(output, '+') != 0)
                return -1;
        } else {
            char encoded[3] = {'%', '\0', '\0'};
            encoded[1] = "0123456789ABCDEF"[value >> 4U];
            encoded[2] = "0123456789ABCDEF"[value & 0x0fU];
            if (pkgtool_http_message_response_output_append(
                    output, encoded, sizeof(encoded)) != 0)
                return -1;
        }
    }
    return 0;
}

/**
 * @brief Appends one response value using JSON syntax.
 *
 * @param output Output buffer.
 * @param entry Response entry.
 *
 * @return Returns 0 on success; -1 on unsupported value/allocation failure.
 */
static inline int pkgtool_http_message_response_output_append_json_value(
    struct pkgtool_http_message_response_output *output,
    const struct pkgtool_http_message_response_entry *entry) {
    switch (pkgtool_http_message_response_entry_get_kind(entry)) {
    case PKGTOOL_HTTP_RESPONSE_VALUE_NULL:
        return pkgtool_http_message_response_output_append(output, "null", 4U);
    case PKGTOOL_HTTP_RESPONSE_VALUE_INT:
        return pkgtool_http_message_response_output_signed(
            output, pkgtool_http_message_response_entry_get_integer(entry));
    case PKGTOOL_HTTP_RESPONSE_VALUE_UINT:
        return pkgtool_http_message_response_output_unsigned(
            output, pkgtool_http_message_response_entry_get_unsigned_integer(entry));
    case PKGTOOL_HTTP_RESPONSE_VALUE_DOUBLE:
        return pkgtool_http_message_response_output_double(
            output, pkgtool_http_message_response_entry_get_number(entry));
    case PKGTOOL_HTTP_RESPONSE_VALUE_BOOL:
        return pkgtool_http_message_response_output_append(
            output, pkgtool_http_message_response_entry_get_boolean(entry) ? "true" : "false",
            pkgtool_http_message_response_entry_get_boolean(entry) ? 4U : 5U);
    case PKGTOOL_HTTP_RESPONSE_VALUE_STRING:
        if (pkgtool_http_message_response_output_char(output, '"') != 0 ||
            pkgtool_http_message_response_output_json_escape(output, pkgtool_http_message_response_entry_get_text(entry)) != 0)
            return -1;
        return pkgtool_http_message_response_output_char(output, '"');
    case PKGTOOL_HTTP_RESPONSE_VALUE_JSON:
        return pkgtool_http_message_response_output_append(
            output, pkgtool_http_message_response_entry_get_text(entry), pkgtool_http_message_response_entry_get_text_length(entry));
    default:
        return -1;
    }
}

/**
 * @brief Appends one response value using form encoding.
 *
 * @param output Output buffer.
 * @param entry Response entry.
 *
 * @return Returns 0 on success; -1 on unsupported value/allocation failure.
 */
static inline int pkgtool_http_message_response_output_append_form_value(
    struct pkgtool_http_message_response_output *output,
    const struct pkgtool_http_message_response_entry *entry) {
    switch (pkgtool_http_message_response_entry_get_kind(entry)) {
    case PKGTOOL_HTTP_RESPONSE_VALUE_NULL:
        return 0;
    case PKGTOOL_HTTP_RESPONSE_VALUE_INT:
        return pkgtool_http_message_response_output_signed(
            output, pkgtool_http_message_response_entry_get_integer(entry));
    case PKGTOOL_HTTP_RESPONSE_VALUE_UINT:
        return pkgtool_http_message_response_output_unsigned(
            output, pkgtool_http_message_response_entry_get_unsigned_integer(entry));
    case PKGTOOL_HTTP_RESPONSE_VALUE_DOUBLE:
        return pkgtool_http_message_response_output_double(
            output, pkgtool_http_message_response_entry_get_number(entry));
    case PKGTOOL_HTTP_RESPONSE_VALUE_BOOL:
        return pkgtool_http_message_response_output_append(
            output, pkgtool_http_message_response_entry_get_boolean(entry) ? "true" : "false",
            pkgtool_http_message_response_entry_get_boolean(entry) ? 4U : 5U);
    case PKGTOOL_HTTP_RESPONSE_VALUE_STRING:
        return pkgtool_http_message_response_output_url_encode(output, pkgtool_http_message_response_entry_get_text(entry));
    default:
        return -1;
    }
}

/**
 * @brief Appends one scalar response value as JSON.
 *
 * @param output JSON output.
 * @param type Parsed scalar type.
 * @param source Structure field bytes.
 *
 * @return Returns 0 on success; -1 on unsupported value/allocation failure.
 */
static inline int pkgtool_http_message_response_output_serialize_scalar(
    struct pkgtool_http_message_response_output *output,
    const struct pkgtool_http_message_type_info *type, const void *source) {
    int64_t signed_value;
    uint64_t unsigned_value;
    if (pkgtool_http_message_type_info_get_kind(type) == PKGTOOL_HTTP_MESSAGE_TYPE_SIGNED ||
        pkgtool_http_message_type_info_get_kind(type) == PKGTOOL_HTTP_MESSAGE_TYPE_CHAR) {
        if (pkgtool_http_message_type_info_read_signed(
                type, pkgtool_http_message_type_info_get_size(type), source, &signed_value) != 0)
            return -1;
        return pkgtool_http_message_response_output_signed(
            output, signed_value);
    }
    if (pkgtool_http_message_type_info_get_kind(type) == PKGTOOL_HTTP_MESSAGE_TYPE_UNSIGNED) {
        if (pkgtool_http_message_type_info_read_unsigned(
                type, pkgtool_http_message_type_info_get_size(type), source, &unsigned_value) != 0)
            return -1;
        return pkgtool_http_message_response_output_unsigned(
            output, unsigned_value);
    }
    if (pkgtool_http_message_type_info_get_kind(type) ==
        PKGTOOL_HTTP_MESSAGE_TYPE_FLOAT) {
        float value;
        memcpy(&value, source, sizeof(value));
        return pkgtool_http_message_response_output_double(output, value);
    }
    if (pkgtool_http_message_type_info_get_kind(type) ==
        PKGTOOL_HTTP_MESSAGE_TYPE_DOUBLE) {
        double value;
        memcpy(&value, source, sizeof(value));
        return pkgtool_http_message_response_output_double(output, value);
    }
    if (pkgtool_http_message_type_info_get_kind(type) ==
        PKGTOOL_HTTP_MESSAGE_TYPE_BOOL) {
        bool value;
        memcpy(&value, source, sizeof(value));
        return pkgtool_http_message_response_output_append(
            output, value ? "true" : "false", value ? 4U : 5U);
    }
    return -1;
}

/**
 * @brief Appends one NUL-terminated response string as JSON.
 *
 * @param output JSON output.
 * @param text Text bytes.
 * @param capacity Maximum bytes including NUL.
 *
 * @return Returns 0 on success; -1 when no terminator fits.
 */
static inline int pkgtool_http_message_response_output_serialize_string(
    struct pkgtool_http_message_response_output *output, const char *text,
    size_t capacity) {
    if (output == NULL || text == NULL || capacity == 0U ||
        memchr(text, '\0', capacity) == NULL)
        return -1;
    if (pkgtool_http_message_response_output_char(output, '"') != 0 ||
        pkgtool_http_message_response_output_json_escape(output, text) != 0)
        return -1;
    return pkgtool_http_message_response_output_char(output, '"');
}

#endif
