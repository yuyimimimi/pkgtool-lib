/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http_cookie.h
 * @brief Defines one self-owning cookie key/value string collection.
 */
#ifndef HTTP_COOKIE_H
#define HTTP_COOKIE_H

#include <ctype.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

/**
 * @brief Cookie collection stored as `key=value; key=value`.
 */
struct http_cookie {
    char *value;
};

/**
 * @brief Initializes an empty cookie collection.
 *
 * @param this Caller-owned cookie object.
 * @return 0 on success; -1 for NULL input.
 */
static inline int http_cookie_init(struct http_cookie *this) {
    if (this == NULL)
        return -1;
    this->value = NULL;
    return 0;
}

/**
 * @brief Releases the cookie's owned string.
 *
 * @param this Cookie object.
 * @return 0 on success; -1 for NULL input.
 */
static inline int http_cookie_release(struct http_cookie *this) {
    if (this == NULL)
        return -1;
    free(this->value);
    this->value = NULL;
    return 0;
}

/**
 * @brief Returns the directly mutable complete cookie string.
 *
 * @param this Cookie object.
 * @return Owned `key=value; ...` string, or NULL when empty.
 */
static inline char *http_cookie_get_value(struct http_cookie *this) {
    return this == NULL ? NULL : this->value;
}

/**
 * @brief Validates one cookie key token.
 *
 * @param this Cookie object used for the object-style call.
 * @param key Key bytes.
 * @param length Key length.
 * @return 1 when non-empty and free of separators/control characters.
 */
static inline int http_cookie_key_valid(
    const struct http_cookie *this, const char *key, size_t length) {
    size_t index;
    (void)this;
    if (key == NULL || length == 0U)
        return 0;
    for (index = 0U; index < length; ++index) {
        unsigned char value = (unsigned char)key[index];
        if (value <= 0x20U || value >= 0x7fU ||
            value == '=' || value == ';' || value == ',')
            return 0;
    }
    return 1;
}

/**
 * @brief Locates one key in the owned cookie string.
 *
 * @param this Cookie object.
 * @param key NUL-terminated key.
 * @param value Output borrowed value bytes.
 * @param length Output value byte count.
 * @return 1 found, 0 missing, -1 invalid key.
 */
static inline int http_cookie_find(
    const struct http_cookie *this, const char *key,
    const char **value, size_t *length) {
    size_t key_length;
    size_t cursor = 0U;
    size_t text_length;
    if (value != NULL)
        *value = NULL;
    if (length != NULL)
        *length = 0U;
    if (this == NULL || this->value == NULL || key == NULL)
        return 0;
    key_length = strlen(key);
    if (!http_cookie_key_valid(this, key, key_length))
        return -1;
    text_length = strlen(this->value);
    while (cursor < text_length) {
        size_t name_start;
        size_t name_end;
        size_t value_start;
        size_t value_end;
        while (cursor < text_length &&
               isspace((unsigned char)this->value[cursor]))
            ++cursor;
        name_start = cursor;
        while (cursor < text_length && this->value[cursor] != '=' &&
               this->value[cursor] != ';')
            ++cursor;
        name_end = cursor;
        while (name_end > name_start &&
               isspace((unsigned char)this->value[name_end - 1U]))
            --name_end;
        if (cursor < text_length && this->value[cursor] == '=') {
            value_start = ++cursor;
            while (cursor < text_length && this->value[cursor] != ';')
                ++cursor;
            value_end = cursor;
            while (value_end > value_start &&
                   isspace((unsigned char)this->value[value_end - 1U]))
                --value_end;
            if (name_end - name_start == key_length &&
                memcmp(this->value + name_start, key, key_length) == 0) {
                if (value != NULL)
                    *value = this->value + value_start;
                if (length != NULL)
                    *length = value_end - value_start;
                return 1;
            }
        }
        while (cursor < text_length && this->value[cursor] != ';')
            ++cursor;
        if (cursor < text_length && this->value[cursor] == ';')
            ++cursor;
    }
    return 0;
}

/**
 * @brief Reads one cookie key without copying its value.
 *
 * @param this Cookie object.
 * @param key Key.
 * @param value Output borrowed value bytes.
 * @param length Output value length.
 * @return 1 found, 0 missing, -1 invalid input.
 */
static inline int http_cookie_get(
    struct http_cookie *this, const char *key,
    const char **value, size_t *length) {
    return http_cookie_find(this, key, value, length);
}

/**
 * @brief Tests whether one key exists.
 *
 * @param this Cookie object.
 * @param key Key.
 * @return 1 found, 0 missing, -1 invalid input.
 */
static inline int http_cookie_has(struct http_cookie *this, const char *key) {
    return http_cookie_find(this, key, NULL, NULL);
}

/**
 * @brief Replaces the complete owned cookie string.
 *
 * The string is stored directly. Pairs remain parsed lazily by key operations.
 *
 * @param this Cookie object.
 * @param text `key=value; key=value` text; NULL clears.
 * @return 0 on success; -1 on allocation or CR/LF input.
 */
static inline int http_cookie_set_value(
    struct http_cookie *this, const char *text) {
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
    if (strchr(text, '\r') != NULL || strchr(text, '\n') != NULL)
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
 * @brief Validates one cookie value.
 *
 * @param this Cookie object used for the object-style call.
 * @param value Value bytes.
 * @param length Value length.
 * @return 1 when free of NUL, CR, LF and unquoted semicolon.
 */
static inline int http_cookie_value_valid(
    const struct http_cookie *this, const char *value, size_t length) {
    size_t index;
    (void)this;
    if (value == NULL && length != 0U)
        return 0;
    for (index = 0U; index < length; ++index) {
        unsigned char byte = (unsigned char)value[index];
        if (byte == '\0' || byte == '\r' || byte == '\n' || byte == ';')
            return 0;
    }
    return 1;
}

/**
 * @brief Adds or replaces one key in the owned cookie string.
 *
 * @param this Cookie object.
 * @param key Cookie key.
 * @param value Cookie value; NULL is treated as empty.
 * @return 0 on success; -1 on invalid key/value or allocation failure.
 */
static inline int http_cookie_set(
    struct http_cookie *this, const char *key, const char *value) {
    size_t key_length;
    size_t value_length;
    size_t current_length;
    size_t output_length = 0U;
    size_t cursor = 0U;
    char *output;
    if (this == NULL || key == NULL)
        return -1;
    key_length = strlen(key);
    if (!http_cookie_key_valid(this, key, key_length))
        return -1;
    value = value == NULL ? "" : value;
    value_length = strlen(value);
    if (!http_cookie_value_valid(this, value, value_length))
        return -1;
    if (http_cookie_find(this, key, NULL, NULL) < 0)
        return -1;
    current_length = this->value == NULL ? 0U : strlen(this->value);
    if (key_length > SIZE_MAX - value_length - 4U ||
        current_length > SIZE_MAX - key_length - value_length - 4U)
        return -1;
    output = (char *)malloc(
        current_length + key_length + value_length + 4U);
    if (output == NULL)
        return -1;
    while (cursor < current_length) {
        size_t item_start = cursor;
        size_t item_end;
        size_t name_start;
        size_t name_end;
        while (item_start < current_length &&
               isspace((unsigned char)this->value[item_start]))
            ++item_start;
        cursor = item_start;
        while (cursor < current_length && this->value[cursor] != ';')
            ++cursor;
        item_end = cursor;
        name_start = item_start;
        name_end = name_start;
        while (name_end < item_end && this->value[name_end] != '=')
            ++name_end;
        {
            size_t trimmed_end = name_end;
            while (trimmed_end > name_start &&
                   isspace((unsigned char)this->value[trimmed_end - 1U]))
                --trimmed_end;
            if (!(trimmed_end - name_start == key_length &&
                  memcmp(this->value + name_start, key, key_length) == 0)) {
                size_t copy_start = item_start;
                size_t copy_end = item_end;
                while (copy_end > copy_start &&
                       isspace((unsigned char)this->value[copy_end - 1U]))
                    --copy_end;
                if (copy_end > copy_start) {
                    if (output_length != 0U) {
                        output[output_length++] = ';';
                        output[output_length++] = ' ';
                    }
                    memcpy(
                        output + output_length,
                        this->value + copy_start,
                        copy_end - copy_start);
                    output_length += copy_end - copy_start;
                }
            }
        }
        if (cursor < current_length && this->value[cursor] == ';')
            ++cursor;
    }
    if (output_length != 0U) {
        output[output_length++] = ';';
        output[output_length++] = ' ';
    }
    memcpy(output + output_length, key, key_length);
    output_length += key_length;
    output[output_length++] = '=';
    memcpy(output + output_length, value, value_length);
    output_length += value_length;
    output[output_length] = '\0';
    free(this->value);
    this->value = output;
    return 0;
}

/**
 * @brief Removes one key from the owned cookie string.
 *
 * @param this Cookie object.
 * @param key Cookie key.
 * @return 0 on success or missing key; -1 on invalid input.
 */
static inline int http_cookie_remove(
    struct http_cookie *this, const char *key) {
    size_t key_length;
    size_t current_length;
    size_t cursor = 0U;
    size_t output_length = 0U;
    char *output;
    if (this == NULL || key == NULL)
        return -1;
    key_length = strlen(key);
    if (!http_cookie_key_valid(this, key, key_length))
        return -1;
    if (this->value == NULL)
        return 0;
    current_length = strlen(this->value);
    output = (char *)malloc(current_length + 1U);
    if (output == NULL)
        return -1;
    while (cursor < current_length) {
        size_t item_start;
        size_t item_end;
        size_t name_start;
        size_t name_end;
        while (cursor < current_length &&
               isspace((unsigned char)this->value[cursor]))
            ++cursor;
        item_start = cursor;
        while (cursor < current_length && this->value[cursor] != ';')
            ++cursor;
        item_end = cursor;
        name_start = item_start;
        name_end = name_start;
        while (name_end < item_end && this->value[name_end] != '=')
            ++name_end;
        {
            size_t trimmed_end = name_end;
            while (trimmed_end > name_start &&
                   isspace((unsigned char)this->value[trimmed_end - 1U]))
                --trimmed_end;
            if (!(trimmed_end - name_start == key_length &&
                  memcmp(this->value + name_start, key, key_length) == 0)) {
                size_t copy_end = item_end;
                while (copy_end > item_start &&
                       isspace((unsigned char)this->value[copy_end - 1U]))
                    --copy_end;
                if (copy_end > item_start) {
                    if (output_length != 0U) {
                        output[output_length++] = ';';
                        output[output_length++] = ' ';
                    }
                    memcpy(
                        output + output_length,
                        this->value + item_start,
                        copy_end - item_start);
                    output_length += copy_end - item_start;
                }
            }
        }
        if (cursor < current_length && this->value[cursor] == ';')
            ++cursor;
    }
    output[output_length] = '\0';
    free(this->value);
    this->value = output_length == 0U ? NULL : output;
    if (output_length == 0U)
        free(output);
    return 0;
}

/**
 * @brief Counts non-empty key/value pairs lazily.
 *
 * @param this Cookie object.
 * @return Pair count.
 */
static inline size_t http_cookie_count(struct http_cookie *this) {
    size_t cursor = 0U;
    size_t text_length;
    size_t count = 0U;
    if (this == NULL || this->value == NULL)
        return 0U;
    text_length = strlen(this->value);
    while (cursor < text_length) {
        size_t start;
        size_t end;
        while (cursor < text_length &&
               isspace((unsigned char)this->value[cursor]))
            ++cursor;
        start = cursor;
        while (cursor < text_length && this->value[cursor] != ';')
            ++cursor;
        end = cursor;
        while (end > start &&
               isspace((unsigned char)this->value[end - 1U]))
            --end;
        if (end > start)
            ++count;
        if (cursor < text_length && this->value[cursor] == ';')
            ++cursor;
    }
    return count;
}

/**
 * @brief Reads one pair by ordinal without copying.
 *
 * @param this Cookie object.
 * @param index Zero-based pair index.
 * @param key Output borrowed key bytes.
 * @param key_length Output key length.
 * @param value Output borrowed value bytes.
 * @param value_length Output value length.
 * @return 0 found, 1 index absent, -1 invalid input.
 */
static inline int http_cookie_get_at(
    struct http_cookie *this, size_t index, const char **key,
    size_t *key_length, const char **value, size_t *value_length) {
    size_t cursor = 0U;
    size_t text_length;
    size_t current = 0U;
    if (key != NULL)
        *key = NULL;
    if (key_length != NULL)
        *key_length = 0U;
    if (value != NULL)
        *value = NULL;
    if (value_length != NULL)
        *value_length = 0U;
    if (this == NULL || this->value == NULL)
        return 1;
    text_length = strlen(this->value);
    while (cursor < text_length) {
        size_t start;
        size_t end;
        size_t equals;
        while (cursor < text_length &&
               isspace((unsigned char)this->value[cursor]))
            ++cursor;
        start = cursor;
        while (cursor < text_length && this->value[cursor] != ';')
            ++cursor;
        end = cursor;
        while (end > start &&
               isspace((unsigned char)this->value[end - 1U]))
            --end;
        equals = start;
        while (equals < end && this->value[equals] != '=')
            ++equals;
        if (equals < end) {
            size_t trimmed_key_end = equals;
            size_t trimmed_value_end = end;
            while (trimmed_key_end > start &&
                   isspace((unsigned char)
                               this->value[trimmed_key_end - 1U]))
                --trimmed_key_end;
            if (current == index) {
                if (key != NULL)
                    *key = this->value + start;
                if (key_length != NULL)
                    *key_length = trimmed_key_end - start;
                if (value != NULL)
                    *value = this->value + equals + 1U;
                if (value_length != NULL)
                    *value_length = trimmed_value_end - equals - 1U;
                return 0;
            }
            ++current;
        }
        if (cursor < text_length && this->value[cursor] == ';')
            ++cursor;
    }
    return 1;
}

/**
 * @brief Clears all cookie pairs.
 *
 * @param this Cookie object.
 * @return 0 on success; -1 for NULL input.
 */
static inline int http_cookie_clear(struct http_cookie *this) {
    return this == NULL ? -1 : http_cookie_set_value(this, NULL);
}

#endif
