/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http_header.h
 * @brief Defines one self-owning response-header key/value collection.
 */
#ifndef HTTP_HEADER_H
#define HTTP_HEADER_H

#include <ctype.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

/**
 * @brief Header collection stored as CRLF-terminated `Name: value` lines.
 */
struct http_header {
    char *value;
};

/**
 * @brief Initializes an empty header collection.
 *
 * @param this Caller-owned header object.
 * @return 0 on success; -1 for NULL input.
 */
static inline int http_header_init(struct http_header *this) {
    if (this == NULL)
        return -1;
    this->value = NULL;
    return 0;
}

/**
 * @brief Releases the owned header string.
 *
 * @param this Header object.
 * @return 0 on success; -1 for NULL input.
 */
static inline int http_header_release(struct http_header *this) {
    if (this == NULL)
        return -1;
    free(this->value);
    this->value = NULL;
    return 0;
}

/**
 * @brief Returns the directly mutable complete header string.
 *
 * @param this Header object.
 * @return Owned CRLF-delimited string, or NULL when empty.
 */
static inline char *http_header_get_value(struct http_header *this) {
    return this == NULL ? NULL : this->value;
}

/**
 * @brief Validates one HTTP header name token.
 *
 * @param this Header object used for the object-style call.
 * @param name Name bytes.
 * @param length Name length.
 * @return 1 valid; 0 invalid.
 */
static inline int http_header_name_valid(
    const struct http_header *this, const char *name, size_t length) {
    size_t index;
    (void)this;
    if (name == NULL || length == 0U)
        return 0;
    for (index = 0U; index < length; ++index) {
        unsigned char byte = (unsigned char)name[index];
        if (byte <= 0x20U || byte >= 0x7fU || byte == ':' ||
            byte == '(' || byte == ')' || byte == '<' || byte == '>' ||
            byte == '@' || byte == ',' || byte == ';' || byte == '\\' ||
            byte == '"' || byte == '/' || byte == '[' || byte == ']' ||
            byte == '?' || byte == '=' || byte == '{' || byte == '}')
            return 0;
    }
    return 1;
}

/**
 * @brief Validates one header value.
 *
 * @param this Header object used for the object-style call.
 * @param value Value bytes.
 * @param length Value length.
 * @return 1 valid; 0 if CR/LF or NUL is present.
 */
static inline int http_header_value_valid(
    const struct http_header *this, const char *value, size_t length) {
    size_t index;
    (void)this;
    if (value == NULL && length != 0U)
        return 0;
    for (index = 0U; index < length; ++index) {
        unsigned char byte = (unsigned char)value[index];
        if (byte == '\0' || byte == '\r' || byte == '\n')
            return 0;
    }
    return 1;
}

/**
 * @brief Validates complete CRLF-delimited header text.
 *
 * @param this Header object.
 * @param text Header text.
 * @param length Byte count.
 * @return 1 valid; 0 for lone CR/LF.
 */
static inline int http_header_text_valid(
    const struct http_header *this, const char *text, size_t length) {
    size_t cursor = 0U;
    if (text == NULL && length != 0U)
        return 0;
    while (cursor < length) {
        size_t line_end = cursor;
        size_t colon = cursor;
        size_t value_start;
        while (line_end + 1U < length &&
               !(text[line_end] == '\r' &&
                 text[line_end + 1U] == '\n'))
            ++line_end;
        if (line_end + 1U >= length)
            return 0;
        while (colon < line_end && text[colon] != ':')
            ++colon;
        if (colon >= line_end ||
            !http_header_name_valid(this, text + cursor, colon - cursor))
            return 0;
        value_start = colon + 1U;
        while (value_start < line_end &&
               (text[value_start] == ' ' || text[value_start] == '\t'))
            ++value_start;
        if (!http_header_value_valid(
                this, text + value_start, line_end - value_start))
            return 0;
        if ((line_end - cursor == sizeof("Content-Length") - 1U &&
             strncasecmp(
                 text + cursor, "Content-Length",
                 sizeof("Content-Length") - 1U) == 0) ||
            (line_end - cursor == sizeof("Connection") - 1U &&
             strncasecmp(
                 text + cursor, "Connection",
                 sizeof("Connection") - 1U) == 0) ||
            (line_end - cursor == sizeof("Transfer-Encoding") - 1U &&
             strncasecmp(
                 text + cursor, "Transfer-Encoding",
                 sizeof("Transfer-Encoding") - 1U) == 0) ||
            (line_end - cursor == sizeof("X-Request-Id") - 1U &&
             strncasecmp(
                 text + cursor, "X-Request-Id",
                 sizeof("X-Request-Id") - 1U) == 0))
            return 0;
        cursor = line_end + 2U;
    }
    return 1;
}

/**
 * @brief Tests whether one header name is framework-controlled.
 *
 * @param this Header object.
 * @param name Header name.
 * @return Non-zero for framework-controlled headers.
 */
static inline int http_header_is_protected(
    const struct http_header *this, const char *name) {
    (void)this;
    return name != NULL &&
        (strcasecmp(name, "Content-Length") == 0 ||
         strcasecmp(name, "Connection") == 0 ||
         strcasecmp(name, "Transfer-Encoding") == 0 ||
         strcasecmp(name, "X-Request-Id") == 0);
}

/**
 * @brief Finds one case-insensitive header name.
 *
 * @param this Header collection.
 * @param name Header name.
 * @param value Output borrowed value bytes.
 * @param length Output value length.
 * @return 1 found, 0 missing, -1 invalid input.
 */
static inline int http_header_get(
    struct http_header *this, const char *name,
    const char **value, size_t *length) {
    size_t name_length;
    size_t cursor = 0U;
    size_t total;
    if (value != NULL)
        *value = NULL;
    if (length != NULL)
        *length = 0U;
    if (this == NULL || this->value == NULL || name == NULL)
        return 0;
    name_length = strlen(name);
    if (!http_header_name_valid(this, name, name_length))
        return -1;
    total = strlen(this->value);
    while (cursor < total) {
        size_t line_end = cursor;
        size_t colon = cursor;
        while (line_end + 1U < total &&
               !(this->value[line_end] == '\r' &&
                 this->value[line_end + 1U] == '\n'))
            ++line_end;
        while (colon < line_end && this->value[colon] != ':')
            ++colon;
        if (colon > cursor && colon - cursor == name_length &&
            strncasecmp(this->value + cursor, name, name_length) == 0) {
            size_t start = colon + 1U;
            while (start < line_end &&
                   (this->value[start] == ' ' || this->value[start] == '\t'))
                ++start;
            if (value != NULL)
                *value = this->value + start;
            if (length != NULL)
                *length = line_end - start;
            return 1;
        }
        cursor = line_end + 2U;
    }
    return 0;
}

/**
 * @brief Tests whether one header name exists.
 *
 * @param this Header collection.
 * @param name Header name.
 * @return 1 found, 0 missing, -1 invalid input.
 */
static inline int http_header_has(
    struct http_header *this, const char *name) {
    return http_header_get(this, name, NULL, NULL);
}

/**
 * @brief Replaces the complete owned header string.
 *
 * @param this Header object.
 * @param text CRLF-delimited header text; NULL clears.
 * @return 0 on success; -1 on allocation or invalid text.
 */
static inline int http_header_set_value(
    struct http_header *this, const char *text) {
    char *copy;
    size_t length;
    if (this == NULL)
        return -1;
    if (text == NULL) {
        free(this->value);
        this->value = NULL;
        return 0;
    }
    length = strlen(text);
    if (!http_header_text_valid(this, text, length))
        return -1;
    copy = (char *)malloc(length + 1U);
    if (copy == NULL)
        return -1;
    memcpy(copy, text, length + 1U);
    free(this->value);
    this->value = copy;
    return 0;
}

/**
 * @brief Adds or replaces one header line.
 *
 * @param this Header collection.
 * @param name Header name.
 * @param value Header value.
 * @return 0 on success; -1 on invalid/protected header or allocation failure.
 */
static inline int http_header_set(
    struct http_header *this, const char *name, const char *value) {
    size_t name_length;
    size_t value_length;
    size_t current_length;
    size_t cursor = 0U;
    size_t output_length = 0U;
    char *output;
    if (this == NULL || name == NULL)
        return -1;
    name_length = strlen(name);
    value = value == NULL ? "" : value;
    value_length = strlen(value);
    if (!http_header_name_valid(this, name, name_length) ||
        !http_header_value_valid(this, value, value_length) ||
        http_header_is_protected(this, name))
        return -1;
    current_length = this->value == NULL ? 0U : strlen(this->value);
    if (current_length > SIZE_MAX - name_length - value_length - 6U)
        return -1;
    output = (char *)malloc(
        current_length + name_length + value_length + 6U);
    if (output == NULL)
        return -1;
    while (cursor < current_length) {
        size_t line_end = cursor;
        size_t colon = cursor;
        while (line_end + 1U < current_length &&
               !(this->value[line_end] == '\r' &&
                 this->value[line_end + 1U] == '\n'))
            ++line_end;
        while (colon < line_end && this->value[colon] != ':')
            ++colon;
        if (!(colon > cursor && colon - cursor == name_length &&
              strncasecmp(this->value + cursor, name, name_length) == 0)) {
            size_t copy_length = line_end + 2U - cursor;
            memcpy(output + output_length, this->value + cursor, copy_length);
            output_length += copy_length;
        }
        cursor = line_end + 2U;
    }
    memcpy(output + output_length, name, name_length);
    output_length += name_length;
    output[output_length++] = ':';
    output[output_length++] = ' ';
    memcpy(output + output_length, value, value_length);
    output_length += value_length;
    output[output_length++] = '\r';
    output[output_length++] = '\n';
    output[output_length] = '\0';
    free(this->value);
    this->value = output;
    return 0;
}

/**
 * @brief Removes one case-insensitive header.
 *
 * @param this Header collection.
 * @param name Header name.
 * @return 0 on success or missing; -1 on invalid input.
 */
static inline int http_header_remove(
    struct http_header *this, const char *name) {
    size_t name_length;
    size_t current_length;
    size_t cursor = 0U;
    size_t output_length = 0U;
    char *output;
    if (this == NULL || name == NULL)
        return -1;
    name_length = strlen(name);
    if (!http_header_name_valid(this, name, name_length))
        return -1;
    if (this->value == NULL)
        return 0;
    current_length = strlen(this->value);
    output = (char *)malloc(current_length + 1U);
    if (output == NULL)
        return -1;
    while (cursor < current_length) {
        size_t line_end = cursor;
        size_t colon = cursor;
        while (line_end + 1U < current_length &&
               !(this->value[line_end] == '\r' &&
                 this->value[line_end + 1U] == '\n'))
            ++line_end;
        while (colon < line_end && this->value[colon] != ':')
            ++colon;
        if (!(colon > cursor && colon - cursor == name_length &&
              strncasecmp(this->value + cursor, name, name_length) == 0)) {
            size_t copy_length = line_end + 2U - cursor;
            memcpy(output + output_length, this->value + cursor, copy_length);
            output_length += copy_length;
        }
        cursor = line_end + 2U;
    }
    output[output_length] = '\0';
    free(this->value);
    this->value = output_length == 0U ? NULL : output;
    if (output_length == 0U)
        free(output);
    return 0;
}

/**
 * @brief Counts CRLF-delimited header lines.
 *
 * @param this Header collection.
 * @return Header line count.
 */
static inline size_t http_header_count(struct http_header *this) {
    size_t count = 0U;
    size_t cursor = 0U;
    size_t total;
    if (this == NULL || this->value == NULL)
        return 0U;
    total = strlen(this->value);
    while (cursor < total) {
        size_t line_end = cursor;
        while (line_end + 1U < total &&
               !(this->value[line_end] == '\r' &&
                 this->value[line_end + 1U] == '\n'))
            ++line_end;
        if (line_end > cursor)
            ++count;
        cursor = line_end + 2U;
    }
    return count;
}

/**
 * @brief Reads one header by ordinal.
 *
 * @param this Header collection.
 * @param index Zero-based line index.
 * @param name Output borrowed name.
 * @param name_length Output name length.
 * @param value Output borrowed value.
 * @param value_length Output value length.
 * @return 0 found, 1 absent, -1 invalid input.
 */
static inline int http_header_get_at(
    struct http_header *this, size_t index, const char **name,
    size_t *name_length, const char **value, size_t *value_length) {
    size_t current = 0U;
    size_t cursor = 0U;
    size_t total;
    if (name != NULL)
        *name = NULL;
    if (name_length != NULL)
        *name_length = 0U;
    if (value != NULL)
        *value = NULL;
    if (value_length != NULL)
        *value_length = 0U;
    if (this == NULL || this->value == NULL)
        return 1;
    total = strlen(this->value);
    while (cursor < total) {
        size_t line_end = cursor;
        size_t colon = cursor;
        while (line_end + 1U < total &&
               !(this->value[line_end] == '\r' &&
                 this->value[line_end + 1U] == '\n'))
            ++line_end;
        while (colon < line_end && this->value[colon] != ':')
            ++colon;
        if (colon < line_end) {
            size_t start = colon + 1U;
            if (current == index) {
                while (start < line_end &&
                       (this->value[start] == ' ' ||
                        this->value[start] == '\t'))
                    ++start;
                if (name != NULL)
                    *name = this->value + cursor;
                if (name_length != NULL)
                    *name_length = colon - cursor;
                if (value != NULL)
                    *value = this->value + start;
                if (value_length != NULL)
                    *value_length = line_end - start;
                return 0;
            }
            ++current;
        }
        cursor = line_end + 2U;
    }
    return 1;
}

/**
 * @brief Clears all response headers.
 *
 * @param this Header object.
 * @return 0 on success; -1 for NULL input.
 */
static inline int http_header_clear(struct http_header *this) {
    return this == NULL ? -1 : http_header_set_value(this, NULL);
}

#endif
