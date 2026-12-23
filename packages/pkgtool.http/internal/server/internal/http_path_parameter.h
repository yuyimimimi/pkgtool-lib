/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http_path_parameter.h
 * @brief Defines path-template matching and captured route parameters.
 */
#ifndef HTTP_PATH_PARAMETER_H
#define HTTP_PATH_PARAMETER_H

#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define HTTP_PATH_SEGMENT_LITERAL 0
#define HTTP_PATH_SEGMENT_CAPTURE 1
#define HTTP_PATH_SEGMENT_REST 2

/**
 * @brief Binary NUL-safe collection of captured path parameters.
 */
struct http_path_parameter {
    char *data;
    size_t data_size;
    size_t count;
};

/**
 * @brief Classifies one path-pattern segment.
 *
 * @param this Path parameter object used for object-style call.
 * @param segment Segment bytes.
 * @param length Segment length.
 * @param name Output capture name for capture/rest segments.
 * @param name_length Output capture-name length.
 * @return Literal, capture or rest shape; -1 for malformed syntax.
 */
static inline int http_path_parameter_segment_shape(
    const struct http_path_parameter *this, const char *segment,
    size_t length, const char **name, size_t *name_length) {
    size_t colon;
    if (this == NULL || segment == NULL || length == 0U)
        return -1;
    if (name != NULL)
        *name = NULL;
    if (name_length != NULL)
        *name_length = 0U;
    if (length == 1U && segment[0] == '*') {
        if (name != NULL)
            *name = segment;
        if (name_length != NULL)
            *name_length = 1U;
        return HTTP_PATH_SEGMENT_CAPTURE;
    }
    if (length == 2U && segment[0] == '*' && segment[1] == '*') {
        if (name != NULL)
            *name = segment;
        if (name_length != NULL)
            *name_length = 2U;
        return HTTP_PATH_SEGMENT_REST;
    }
    if (segment[0] != '{' || segment[length - 1U] != '}') {
        size_t index;
        for (index = 0U; index < length; ++index) {
            if (segment[index] == '{' || segment[index] == '}')
                return -1;
        }
        return HTTP_PATH_SEGMENT_LITERAL;
    }
    if (length < 3U)
        return -1;
    colon = SIZE_MAX;
    {
        size_t index;
        for (index = 1U; index + 1U < length; ++index) {
            if (segment[index] == '{' || segment[index] == '}' ||
                segment[index] == '/')
                return -1;
            if (segment[index] == ':') {
                if (colon != SIZE_MAX)
                    return -1;
                colon = index;
            }
        }
    }
    if (colon == SIZE_MAX) {
        if (name != NULL)
            *name = segment + 1U;
        if (name_length != NULL)
            *name_length = length - 2U;
        return HTTP_PATH_SEGMENT_CAPTURE;
    }
    if (colon == 1U || colon + 2U >= length)
        return -1;
    if (name != NULL)
        *name = segment + 1U;
    if (name_length != NULL)
        *name_length = colon - 1U;
    if (length - colon == 3U && segment[colon + 1U] == '*' &&
        segment[colon + 2U] == '}')
        return HTTP_PATH_SEGMENT_CAPTURE;
    if (length - colon == 4U &&
        segment[colon + 1U] == '*' && segment[colon + 2U] == '*' &&
        segment[colon + 3U] == '}')
        return HTTP_PATH_SEGMENT_REST;
    return -1;
}

/**
 * @brief Tests whether one full path segment captures path bytes.
 *
 * @param this Path parameter object used for object-style call.
 * @param segment Segment bytes.
 * @param length Segment length.
 * @return Non-zero for a valid capture or rest segment.
 */
static inline int http_path_parameter_segment_is_parameter(
    const struct http_path_parameter *this, const char *segment,
    size_t length) {
    int shape = http_path_parameter_segment_shape(
        this, segment, length, NULL, NULL);
    return shape == HTTP_PATH_SEGMENT_CAPTURE ||
        shape == HTTP_PATH_SEGMENT_REST;
}

/**
 * @brief Validates one route path template.
 *
 * @param this Path parameter object.
 * @param pattern Route pattern.
 * @param parameter_count Output parameter count.
 * @return 0 valid; -1 malformed.
 */
static inline int http_path_parameter_pattern_validate(
    struct http_path_parameter *this, const char *pattern,
    size_t *parameter_count) {
    size_t cursor = 0U;
    size_t count = 0U;
    char names[64][64];
    size_t lengths[64];
    if (parameter_count != NULL)
        *parameter_count = 0U;
    if (this == NULL || pattern == NULL || pattern[0] != '/')
        return -1;
    if (pattern[1] == '\0')
        return 0;
    while (pattern[cursor] != '\0') {
        size_t start;
        size_t end;
        size_t index;
        const char *name;
        size_t name_length;
        int shape;
        if (pattern[cursor] != '/')
            return -1;
        ++cursor;
        start = cursor;
        while (pattern[cursor] != '\0' && pattern[cursor] != '/')
            ++cursor;
        end = cursor;
        if (end == start)
            return -1;
        shape = http_path_parameter_segment_shape(
            this, pattern + start, end - start, &name, &name_length);
        if (shape < 0)
            return -1;
        if (shape == HTTP_PATH_SEGMENT_REST &&
            pattern[end] != '\0')
            return -1;
        if (shape != HTTP_PATH_SEGMENT_LITERAL) {
            if (count >= 64U || name_length >= sizeof(names[0]))
                return -1;
            for (index = 0U; index < count; ++index) {
                if (lengths[index] == name_length &&
                    memcmp(names[index], name, name_length) == 0)
                    return -1;
            }
            memcpy(names[count], name, name_length);
            names[count][name_length] = '\0';
            lengths[count] = name_length;
            ++count;
        }
    }
    if (parameter_count != NULL)
        *parameter_count = count;
    return 0;
}

/**
 * @brief Compares two templates ignoring parameter names.
 *
 * @param this Path parameter object.
 * @param left Left template.
 * @param right Right template.
 * @return 1 equivalent, 0 different, -1 invalid input.
 */
static inline int http_path_parameter_pattern_equal(
    struct http_path_parameter *this, const char *left, const char *right) {
    size_t left_cursor = 0U;
    size_t right_cursor = 0U;
    if (this == NULL || left == NULL || right == NULL ||
        http_path_parameter_pattern_validate(this, left, NULL) != 0 ||
        http_path_parameter_pattern_validate(this, right, NULL) != 0)
        return -1;
    while (left[left_cursor] != '\0' || right[right_cursor] != '\0') {
        size_t left_start;
        size_t left_end;
        size_t right_start;
        size_t right_end;
        int left_shape;
        int right_shape;
        if (left[left_cursor] != '/' || right[right_cursor] != '/')
            return 0;
        ++left_cursor;
        ++right_cursor;
        left_start = left_cursor;
        right_start = right_cursor;
        while (left[left_cursor] != '\0' && left[left_cursor] != '/')
            ++left_cursor;
        while (right[right_cursor] != '\0' && right[right_cursor] != '/')
            ++right_cursor;
        left_end = left_cursor;
        right_end = right_cursor;
        left_shape = http_path_parameter_segment_shape(
            this, left + left_start, left_end - left_start, NULL, NULL);
        right_shape = http_path_parameter_segment_shape(
            this, right + right_start, right_end - right_start, NULL, NULL);
        if (left_shape < 0 || right_shape < 0)
            return -1;
        if (left_shape != right_shape)
            return 0;
        if (left_shape == HTTP_PATH_SEGMENT_LITERAL &&
            (left_end - left_start != right_end - right_start ||
             memcmp(
                 left + left_start, right + right_start,
                 left_end - left_start) != 0))
            return 0;
    }
    return 1;
}

/**
 * @brief Initializes an empty parameter collection.
 *
 * @param this Parameter collection.
 * @return 0 on success; -1 for NULL input.
 */
static inline int http_path_parameter_init(
    struct http_path_parameter *this) {
    if (this == NULL)
        return -1;
    memset(this, 0, sizeof(*this));
    return 0;
}

/**
 * @brief Releases captured parameter storage.
 *
 * @param this Parameter collection.
 * @return 0 on success; -1 for NULL input.
 */
static inline int http_path_parameter_release(
    struct http_path_parameter *this) {
    if (this == NULL)
        return -1;
    free(this->data);
    memset(this, 0, sizeof(*this));
    return 0;
}

/**
 * @brief Reads parameter count.
 *
 * @param this Parameter collection.
 * @return Pair count.
 */
static inline size_t http_path_parameter_count(
    const struct http_path_parameter *this) {
    return this == NULL ? 0U : this->count;
}

/**
 * @brief Appends one captured name/value pair.
 *
 * @param this Parameter collection.
 * @param name Name bytes.
 * @param name_length Name length.
 * @param value Value bytes.
 * @param value_length Value length.
 * @return 0 on success; -1 on overflow/allocation failure.
 */
static inline int http_path_parameter_set(
    struct http_path_parameter *this, const char *name, size_t name_length,
    const char *value, size_t value_length) {
    size_t extra;
    char *resized;
    uint32_t lengths[2];
    if (this == NULL || name == NULL || value == NULL ||
        name_length == 0U || name_length > UINT32_MAX ||
        value_length > UINT32_MAX)
        return -1;
    if (name_length > SIZE_MAX - value_length - sizeof(lengths) ||
        this->data_size >
            SIZE_MAX - name_length - value_length - sizeof(lengths))
        return -1;
    extra = sizeof(lengths) + name_length + value_length;
    resized = (char *)realloc(this->data, this->data_size + extra);
    if (resized == NULL)
        return -1;
    this->data = resized;
    lengths[0] = (uint32_t)name_length;
    lengths[1] = (uint32_t)value_length;
    memcpy(this->data + this->data_size, lengths, sizeof(lengths));
    this->data_size += sizeof(lengths);
    memcpy(this->data + this->data_size, name, name_length);
    this->data_size += name_length;
    memcpy(this->data + this->data_size, value, value_length);
    this->data_size += value_length;
    ++this->count;
    return 0;
}

/**
 * @brief Finds one captured parameter by name.
 *
 * @param this Parameter collection.
 * @param name Name.
 * @param value Output borrowed value bytes.
 * @param value_length Output value length.
 * @return 1 found, 0 missing, -1 invalid input.
 */
static inline int http_path_parameter_get(
    const struct http_path_parameter *this, const char *name,
    const char **value, size_t *value_length) {
    size_t name_length;
    size_t cursor = 0U;
    if (value != NULL)
        *value = NULL;
    if (value_length != NULL)
        *value_length = 0U;
    if (this == NULL || name == NULL)
        return 0;
    name_length = strlen(name);
    while (cursor + sizeof(uint32_t) * 2U <= this->data_size) {
        uint32_t lengths[2];
        size_t record_name;
        size_t record_value;
        memcpy(lengths, this->data + cursor, sizeof(lengths));
        cursor += sizeof(lengths);
        record_name = lengths[0];
        record_value = lengths[1];
        if (record_name > this->data_size - cursor ||
            record_value > this->data_size - cursor - record_name) {
            errno = EINVAL;
            return -1;
        }
        if (record_name == name_length &&
            memcmp(this->data + cursor, name, name_length) == 0) {
            if (value != NULL)
                *value = this->data + cursor + record_name;
            if (value_length != NULL)
                *value_length = record_value;
            return 1;
        }
        cursor += record_name + record_value;
    }
    return 0;
}

/**
 * @brief Reads one parameter by ordinal.
 *
 * @param this Parameter collection.
 * @param index Pair index.
 * @param name Output borrowed name.
 * @param name_length Output name length.
 * @param value Output borrowed value.
 * @param value_length Output value length.
 * @return 0 found, 1 absent, -1 invalid input.
 */
static inline int http_path_parameter_get_at(
    const struct http_path_parameter *this, size_t index,
    const char **name, size_t *name_length,
    const char **value, size_t *value_length) {
    size_t cursor = 0U;
    size_t current = 0U;
    if (name != NULL)
        *name = NULL;
    if (name_length != NULL)
        *name_length = 0U;
    if (value != NULL)
        *value = NULL;
    if (value_length != NULL)
        *value_length = 0U;
    if (this == NULL)
        return 1;
    while (cursor + sizeof(uint32_t) * 2U <= this->data_size) {
        uint32_t lengths[2];
        size_t record_name;
        size_t record_value;
        memcpy(lengths, this->data + cursor, sizeof(lengths));
        cursor += sizeof(lengths);
        record_name = lengths[0];
        record_value = lengths[1];
        if (record_name > this->data_size - cursor ||
            record_value > this->data_size - cursor - record_name)
            return -1;
        if (current == index) {
            if (name != NULL)
                *name = this->data + cursor;
            if (name_length != NULL)
                *name_length = record_name;
            if (value != NULL)
                *value = this->data + cursor + record_name;
            if (value_length != NULL)
                *value_length = record_value;
            return 0;
        }
        ++current;
        cursor += record_name + record_value;
    }
    return 1;
}

/**
 * @brief Matches one `/users/{id}` style pattern and captures parameters.
 *
 * @param this Output parameter collection.
 * @param pattern Registered path pattern.
 * @param path Request path.
 * @param literal_count Output literal segment count for specificity.
 * @return 1 match, 0 no match, -1 malformed pattern/allocation failure.
 */
static inline int http_path_parameter_match(
    struct http_path_parameter *this, const char *pattern,
    const char *path, size_t *literal_count) {
    size_t pattern_cursor = 0U;
    size_t path_cursor = 0U;
    size_t literals = 0U;
    if (literal_count != NULL)
        *literal_count = 0U;
    if (this == NULL || pattern == NULL || path == NULL ||
        pattern[0] != '/' || path[0] != '/')
        return -1;
    if (http_path_parameter_init(this) != 0)
        return -1;
    while (pattern[pattern_cursor] != '\0') {
        size_t pattern_start = pattern_cursor;
        size_t path_start = path_cursor;
        size_t pattern_end;
        size_t path_end;
        const char *name;
        size_t name_length;
        int shape;
        if (pattern[pattern_cursor] != '/')
            goto no_match;
        ++pattern_cursor;
        pattern_start = pattern_cursor;
        while (pattern[pattern_cursor] != '\0' &&
               pattern[pattern_cursor] != '/')
            ++pattern_cursor;
        pattern_end = pattern_cursor;
        shape = http_path_parameter_segment_shape(
            this, pattern + pattern_start,
            pattern_end - pattern_start, &name, &name_length);
        if (shape < 0)
            goto invalid;
        if (shape == HTTP_PATH_SEGMENT_REST) {
            size_t value_length;
            const char *ignored;
            size_t ignored_length;
            if (path[path_cursor] == '/')
                ++path_cursor;
            value_length = strlen(path + path_cursor);
            if (http_path_parameter_get(
                    this, name, &ignored, &ignored_length) == 1)
                goto invalid;
            if (http_path_parameter_set(
                    this, name, name_length,
                    path + path_cursor, value_length) != 0)
                goto invalid;
            path_cursor += value_length;
            if (literal_count != NULL)
                *literal_count = literals;
            return path[path_cursor] == '\0' ? 1 : 0;
        }
        if (path[path_cursor] != '/')
            goto no_match;
        ++path_cursor;
        path_start = path_cursor;
        while (path[path_cursor] != '\0' && path[path_cursor] != '/')
            ++path_cursor;
        path_end = path_cursor;
        if (shape == HTTP_PATH_SEGMENT_CAPTURE) {
            const char *ignored;
            size_t ignored_length;
            if (path_end - path_start == 0U ||
                http_path_parameter_get(
                    this, name, &ignored,
                    &ignored_length) == 1 ||
                http_path_parameter_set(
                    this, name, name_length,
                    path + path_start, path_end - path_start) != 0)
                goto invalid;
        } else {
            if (pattern_end - pattern_start != path_end - path_start ||
                memcmp(
                    pattern + pattern_start, path + path_start,
                    pattern_end - pattern_start) != 0)
                goto no_match;
            ++literals;
        }
    }
    if (path[path_cursor] != '\0')
        goto no_match;
    if (literal_count != NULL)
        *literal_count = literals;
    return 1;

no_match:
    (void)http_path_parameter_release(this);
    return 0;

invalid:
    (void)http_path_parameter_release(this);
    errno = EINVAL;
    return -1;
}

#endif
