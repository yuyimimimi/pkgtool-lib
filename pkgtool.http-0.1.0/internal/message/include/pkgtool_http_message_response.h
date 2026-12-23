/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file pkgtool_http_message_response.h
 * @brief Defines a caller-owned auto-growing key-value HTTP response builder.
 * @note The serialization format is inferred from request or selected explicitly.
 */
#ifndef PKGTOOL_HTTP_MESSAGE_RESPONSE_H
#define PKGTOOL_HTTP_MESSAGE_RESPONSE_H

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "pkgtool_http_message_request.h"
#include "pkgtool_http_message_response_entry.h"
#include "pkgtool_http_message_response_output.h"

#define PKGTOOL_HTTP_RESPONSE_FORMAT_JSON 1
#define PKGTOOL_HTTP_RESPONSE_FORMAT_FORM 2

/**
 * @brief One owned response builder and its serialized output cache.
 */
struct pkgtool_http_message_response {
    struct pkgtool_http_message_response_entry *first;
    struct pkgtool_http_message_response_entry *last;
    size_t count;
    int format;
    char *buffer;
    size_t buffer_length;
    size_t buffer_capacity;
};

/** @brief Reads first entry. @param this Response. @return First entry. */
static inline struct pkgtool_http_message_response_entry *
pkgtool_http_message_response_get_first(
    const struct pkgtool_http_message_response *this) { return this->first; }
/** @brief Sets first entry. @param this Response. @param value Entry. @return 0. */
static inline int pkgtool_http_message_response_set_first(
    struct pkgtool_http_message_response *this,
    struct pkgtool_http_message_response_entry *value) { this->first = value; return 0; }
/** @brief Reads last entry. @param this Response. @return Last entry. */
static inline struct pkgtool_http_message_response_entry *
pkgtool_http_message_response_get_last(
    const struct pkgtool_http_message_response *this) { return this->last; }
/** @brief Sets last entry. @param this Response. @param value Entry. @return 0. */
static inline int pkgtool_http_message_response_set_last(
    struct pkgtool_http_message_response *this,
    struct pkgtool_http_message_response_entry *value) { this->last = value; return 0; }
/** @brief Reads entry count. @param this Response. @return Count. */
static inline size_t pkgtool_http_message_response_get_entry_count(
    const struct pkgtool_http_message_response *this) { return this->count; }
/** @brief Sets entry count. @param this Response. @param value Count. @return 0. */
static inline int pkgtool_http_message_response_set_entry_count(
    struct pkgtool_http_message_response *this, size_t value) { this->count = value; return 0; }
/** @brief Reads format. @param this Response. @return Format. */
static inline int pkgtool_http_message_response_get_format(
    const struct pkgtool_http_message_response *this) { return this->format; }
/** @brief Sets format. @param this Response. @param value Format. @return 0. */
static inline int pkgtool_http_message_response_set_format(
    struct pkgtool_http_message_response *this, int value) { this->format = value; return 0; }
/** @brief Reads serialized buffer. @param this Response. @return Buffer. */
static inline char *pkgtool_http_message_response_get_buffer(
    const struct pkgtool_http_message_response *this) { return this->buffer; }
/** @brief Sets serialized buffer. @param this Response. @param value Buffer. @return 0. */
static inline int pkgtool_http_message_response_set_buffer(
    struct pkgtool_http_message_response *this, char *value) { this->buffer = value; return 0; }
/** @brief Reads buffer length. @param this Response. @return Length. */
static inline size_t pkgtool_http_message_response_get_buffer_length(
    const struct pkgtool_http_message_response *this) { return this->buffer_length; }
/** @brief Sets buffer length. @param this Response. @param value Length. @return 0. */
static inline int pkgtool_http_message_response_set_buffer_length(
    struct pkgtool_http_message_response *this, size_t value) { this->buffer_length = value; return 0; }
/** @brief Reads buffer capacity. @param this Response. @return Capacity. */
static inline size_t pkgtool_http_message_response_get_buffer_capacity(
    const struct pkgtool_http_message_response *this) { return this->buffer_capacity; }
/** @brief Sets buffer capacity. @param this Response. @param value Capacity. @return 0. */
static inline int pkgtool_http_message_response_set_buffer_capacity(
    struct pkgtool_http_message_response *this, size_t value) { this->buffer_capacity = value; return 0; }

/**
 * @brief Initializes a caller-owned response and chooses its output format.
 *
 * @param this Caller-owned response object.
 * @param request Optional parsed request used for Accept/Content-Type recognition.
 * @param request_type Optional explicit JSON/FORM or media type; used when
 *        request is NULL.
 *
 * @return 0 success; -1 for invalid input.
 *
 * @note Recognized formats are JSON and application/x-www-form-urlencoded.
 *       GET-like requests and unrecognized formats fall back to JSON.
 */
static inline int pkgtool_http_message_response_init(
    struct pkgtool_http_message_response *this,
    const struct pkgtool_http_message_request *request,
    const char *request_type);

/**
 * @brief Releases one caller-owned response builder.
 *
 * @param this Response builder; NULL is accepted.
 *
 * @return 0 success; -1 for invalid input.
 */
static inline int pkgtool_http_message_response_release(
    struct pkgtool_http_message_response *this);

/**
 * @brief Removes every response key-value pair.
 *
 * @param this Response builder.
 *
 * @return Returns 0 on success; -1 for NULL input.
 */
static inline int pkgtool_http_message_response_clear(
    struct pkgtool_http_message_response *this);

/**
 * @brief Removes one response key.
 *
 * @param this Response builder.
 * @param key Key to remove.
 *
 * @return Returns 1 when removed; 0 when absent; -1 on invalid input.
 */
static inline int pkgtool_http_message_response_remove(
    struct pkgtool_http_message_response *this, const char *key);

/**
 * @brief Returns the current key-value count.
 *
 * @param this Response builder.
 *
 * @return Entry count or 0.
 */
static inline size_t pkgtool_http_message_response_count(
    const struct pkgtool_http_message_response *this);

/**
 * @brief Returns the selected serialization format.
 *
 * @param this Response builder.
 *
 * @return 1 JSON, 2 form or 0 for invalid input.
 */
static inline int pkgtool_http_message_response_format(
    const struct pkgtool_http_message_response *this);

/**
 * @brief Returns the selected response Content-Type.
 *
 * @param this Response builder.
 *
 * @return Borrowed media type or NULL.
 */
static inline const char *pkgtool_http_message_response_content_type(
    const struct pkgtool_http_message_response *this);

/**
 * @brief Sets one signed integer value.
 *
 * @param this Response builder.
 * @param key Object/member key.
 * @param value Signed integer.
 *
 * @return Returns 0 on success; -1 on allocation or invalid input.
 */
static inline int pkgtool_http_message_response_set_int(
    struct pkgtool_http_message_response *this, const char *key, int64_t value);

/**
 * @brief Sets one unsigned integer value.
 *
 * @param this Response builder.
 * @param key Object/member key.
 * @param value Unsigned integer.
 *
 * @return Returns 0 on success; -1 on allocation or invalid input.
 */
static inline int pkgtool_http_message_response_set_uint(
    struct pkgtool_http_message_response *this, const char *key, uint64_t value);

/**
 * @brief Sets one double value.
 *
 * @param this Response builder.
 * @param key Object/member key.
 * @param value Double value.
 *
 * @return Returns 0 on success; -1 on allocation, invalid input or non-finite.
 */
static inline int pkgtool_http_message_response_set_double(
    struct pkgtool_http_message_response *this, const char *key, double value);

/**
 * @brief Sets one boolean value.
 *
 * @param this Response builder.
 * @param key Object/member key.
 * @param value Boolean value.
 *
 * @return Returns 0 on success; -1 on allocation or invalid input.
 */
static inline int pkgtool_http_message_response_set_bool(
    struct pkgtool_http_message_response *this, const char *key, int value);

/**
 * @brief Sets one UTF-8 string value.
 *
 * @param this Response builder.
 * @param key Object/member key.
 * @param value NUL-terminated string.
 *
 * @return Returns 0 on success; -1 on allocation or invalid input.
 */
static inline int pkgtool_http_message_response_set_string(
    struct pkgtool_http_message_response *this, const char *key, const char *value);

/**
 * @brief Sets one JSON null value.
 *
 * @param this Response builder.
 * @param key Object/member key.
 *
 * @return Returns 0 on success; -1 on allocation or invalid input.
 */
static inline int pkgtool_http_message_response_set_null(
    struct pkgtool_http_message_response *this, const char *key);

/**
 * @brief Sets one already validated JSON value.
 *
 * @param this Response builder.
 * @param key Object/member key.
 * @param json JSON value text.
 * @param length JSON byte count.
 *
 * @return Returns 0 on success; -1 for invalid/unsupported/invalid JSON input.
 */
static inline int pkgtool_http_message_response_set_json(
    struct pkgtool_http_message_response *this, const char *key, const char *json, size_t length);

/**
 * @brief Returns the auto-expanded serialized response body.
 *
 * @param this Response builder.
 * @param size Optional serialized byte count.
 *
 * @return Borrowed NUL-terminated serialization or NULL on failure.
 */
static inline const char *pkgtool_http_message_response_body(
    struct pkgtool_http_message_response *this, size_t *size);

/**
 * @brief Copies the serialized response body into a caller buffer.
 *
 * @param this Response builder.
 * @param output Caller buffer.
 * @param capacity Capacity including NUL.
 *
 * @return Returns 0 on success; -1 on invalid input or insufficient capacity.
 */
static inline int pkgtool_http_message_response_body_copy(
    struct pkgtool_http_message_response *this, char *output, size_t capacity);


/* METHODS:response */

/**
 * @brief Duplicates a bounded byte string with terminating NUL.
 *
 * @param source Source bytes.
 * @param length Byte count.
 *
 * @return Allocated copy or NULL.
 */
static inline char *pkgtool_http_message_response_duplicate(
    struct pkgtool_http_message_response *this,
    const char *source, size_t length) {
    char *copy;
    (void)this;
    if (source == NULL || length == SIZE_MAX)
        return NULL;
    copy = (char *)malloc(length + 1U);
    if (copy == NULL)
        return NULL;
    memcpy(copy, source, length);
    copy[length] = '\0';
    return copy;
}

/**
 * @brief Finds one response entry by exact key.
 *
 * @param response Response builder.
 * @param key Key.
 *
 * @return Entry pointer or NULL.
 */
static inline struct pkgtool_http_message_response_entry *pkgtool_http_message_response_find(
    struct pkgtool_http_message_response *response, const char *key) {
    struct pkgtool_http_message_response_entry *entry;
    if (response == NULL || key == NULL)
        return NULL;
    for (entry = response->first; entry != NULL;
         entry = pkgtool_http_message_response_entry_get_next(entry)) {
        if (strcmp(
                pkgtool_http_message_response_entry_get_key(entry), key) == 0)
            return entry;
    }
    return NULL;
}

/**
 * @brief Stores one key and typed value, replacing an existing key transactionally.
 *
 * @param response Response builder.
 * @param key Non-empty key.
 * @param kind Value kind.
 * @param value Typed scalar value.
 * @param text Optional text payload.
 * @param text_length Text byte count.
 *
 * @return Returns 0 on success; -1 on invalid input or allocation failure.
 */
static inline int pkgtool_http_message_response_store(
    struct pkgtool_http_message_response *response, const char *key, int kind,
    const union pkgtool_http_message_response_value *value, const char *text,
    size_t text_length) {
    struct pkgtool_http_message_response_entry *entry;
    char *text_copy = NULL;
    if (response == NULL || key == NULL || key[0] == '\0' || value == NULL ||
        (kind == PKGTOOL_HTTP_RESPONSE_VALUE_JSON &&
         response->format != PKGTOOL_HTTP_RESPONSE_FORMAT_JSON))
        return -1;
    if (kind == PKGTOOL_HTTP_RESPONSE_VALUE_STRING ||
        kind == PKGTOOL_HTTP_RESPONSE_VALUE_JSON) {
        if (text == NULL)
            return -1;
        text_copy = pkgtool_http_message_response_duplicate(
            response, text, text_length);
        if (text_copy == NULL)
            return -1;
    }
    entry = pkgtool_http_message_response_find(response, key);
    if (entry != NULL) {
        free(pkgtool_http_message_response_entry_get_text(entry));
        (void)pkgtool_http_message_response_entry_set_kind(entry, kind);
        (void)pkgtool_http_message_response_entry_set_value(entry, value);
        (void)pkgtool_http_message_response_entry_set_text(entry, text_copy);
        (void)pkgtool_http_message_response_entry_set_text_length(
            entry, text_length);
        return 0;
    }
    entry = (struct pkgtool_http_message_response_entry *)calloc(1U, sizeof(*entry));
    if (entry == NULL) {
        free(text_copy);
        return -1;
    }
    (void)pkgtool_http_message_response_entry_set_key(
        entry, pkgtool_http_message_response_duplicate(
            response, key, strlen(key)));
    if (pkgtool_http_message_response_entry_get_key(entry) == NULL) {
        free(text_copy);
        free(entry);
        return -1;
    }
    (void)pkgtool_http_message_response_entry_set_kind(entry, kind);
    (void)pkgtool_http_message_response_entry_set_value(entry, value);
    (void)pkgtool_http_message_response_entry_set_text(entry, text_copy);
    (void)pkgtool_http_message_response_entry_set_text_length(
        entry, text_length);
    if (response->last == NULL)
        response->first = entry;
    else
        (void)pkgtool_http_message_response_entry_set_next(
            response->last, entry);
    response->last = entry;
    ++response->count;
    response->buffer_length = 0U;
    return 0;
}

/**
 * @brief Rebuilds the serialized response body in the selected format.
 *
 * @param response Response builder.
 *
 * @return Returns 0 on success; -1 on allocation failure.
 */
static inline int pkgtool_http_message_response_rebuild(struct pkgtool_http_message_response *response) {
    struct pkgtool_http_message_response_output output = {NULL, 0U, 0U};
    struct pkgtool_http_message_response_entry *entry;
    int first = 1;
    if (response == NULL)
        return -1;
    if (response->format == PKGTOOL_HTTP_RESPONSE_FORMAT_JSON) {
        if (pkgtool_http_message_response_output_char(&output, '{') != 0)
            goto failure;
        for (entry = response->first; entry != NULL;
             entry = pkgtool_http_message_response_entry_get_next(entry)) {
            if ((!first && pkgtool_http_message_response_output_char(
                              &output, ',') != 0) ||
                pkgtool_http_message_response_output_char(&output, '"') != 0 ||
                pkgtool_http_message_response_output_json_escape(
                    &output,
                    pkgtool_http_message_response_entry_get_key(entry)) != 0 ||
                pkgtool_http_message_response_output_append(
                    &output, "\":", 2U) != 0 ||
                pkgtool_http_message_response_output_append_json_value(
                    &output, entry) != 0)
                goto failure;
            first = 0;
        }
        if (pkgtool_http_message_response_output_char(&output, '}') != 0)
            goto failure;
    } else {
        for (entry = response->first; entry != NULL;
             entry = pkgtool_http_message_response_entry_get_next(entry)) {
            if ((!first && pkgtool_http_message_response_output_char(
                              &output, '&') != 0) ||
                pkgtool_http_message_response_output_url_encode(
                    &output,
                    pkgtool_http_message_response_entry_get_key(entry)) != 0 ||
                pkgtool_http_message_response_output_char(&output, '=') != 0 ||
                pkgtool_http_message_response_output_append_form_value(
                    &output, entry) != 0)
                goto failure;
            first = 0;
        }
    }
    free(response->buffer);
    response->buffer =
        pkgtool_http_message_response_output_get_data(&output);
    response->buffer_length =
        pkgtool_http_message_response_output_get_length(&output);
    response->buffer_capacity =
        pkgtool_http_message_response_output_get_capacity(&output);
    return 0;
failure:
    free(pkgtool_http_message_response_output_get_data(&output));
    return -1;
}

/**
 * @brief Recognizes one media type at the beginning of a bounded header value.
 *
 * @param text Header value.
 * @param length Byte count.
 * @param media Expected media type.
 *
 * @return Returns 1 on match; otherwise 0.
 */
static inline int pkgtool_http_message_response_media_match(
    const struct pkgtool_http_message_response *this,
    const char *text, size_t length, const char *media) {
    size_t start = 0U;
    size_t end;
    (void)this;
    size_t media_length;
    if (text == NULL || media == NULL)
        return 0;
    while (start < length && isspace((unsigned char)text[start]))
        ++start;
    end = start;
    while (end < length && text[end] != ';' && text[end] != ',')
        ++end;
    while (end > start && isspace((unsigned char)text[end - 1U]))
        --end;
    media_length = strlen(media);
    return end - start == media_length &&
        pkgtool_http_message_case_equal(
            NULL, text + start, end - start, media, media_length);
}

/**
 * @brief Recognizes one request format from Content-Type or Accept.
 *
 * @param value Header value.
 * @param accept Non-zero for Accept negotiation.
 *
 * @return JSON, FORM or 0 when unrecognized.
 */
static inline int pkgtool_http_message_response_recognize_format(
    const struct pkgtool_http_message_response *this,
    const char *value, int accept) {
    size_t length;
    size_t cursor;
    int best_format = 0;
    double best_quality = -1.0;
    if (this == NULL || value == NULL)
        return 0;
    length = strlen(value);
    if (!accept) {
        if (pkgtool_http_message_response_media_match(
                this, value, length, "application/json"))
            return PKGTOOL_HTTP_RESPONSE_FORMAT_JSON;
        if (pkgtool_http_message_token_find(NULL, value, length, "+json"))
            return PKGTOOL_HTTP_RESPONSE_FORMAT_JSON;
        if (pkgtool_http_message_response_media_match(
                this, value, length, "application/x-www-form-urlencoded"))
            return PKGTOOL_HTTP_RESPONSE_FORMAT_FORM;
        return 0;
    }
    cursor = 0U;
    while (cursor < length) {
        size_t item_start = cursor;
        size_t item_end;
        size_t parameter;
        int format;
        double quality = 1.0;
        item_end = cursor;
        while (item_end < length && value[item_end] != ',')
            ++item_end;
        parameter = item_start;
        while (parameter < item_end && value[parameter] != ';')
            ++parameter;
        format = pkgtool_http_message_response_recognize_format(
            this, value + item_start, 0);
        if (format == 0) {
            if (pkgtool_http_message_response_media_match(
                    this, value + item_start, item_end - item_start, "*/*") ||
                pkgtool_http_message_response_media_match(
                    this, value + item_start, item_end - item_start,
                    "application/*"))
                format = PKGTOOL_HTTP_RESPONSE_FORMAT_JSON;
        }
        while (parameter < item_end) {
            size_t next = parameter + 1U;
            while (next < item_end && value[next] != ';')
                ++next;
            if (next - parameter >= 3U &&
                (value[parameter] == ';' ||
                 isspace((unsigned char)value[parameter]))) {
                size_t q = parameter + 1U;
                while (q < next && isspace((unsigned char)value[q]))
                    ++q;
                if (q + 1U < next &&
                    (value[q] == 'q' || value[q] == 'Q') &&
                    value[q + 1U] == '=') {
                    char buffer[32];
                    char *end = NULL;
                    size_t q_value = q + 2U;
                    size_t copy_length = next - q_value;
                    while (copy_length > 0U &&
                           isspace((unsigned char)value[q_value]))
                        ++q_value, --copy_length;
                    while (copy_length > 0U &&
                           isspace((unsigned char)
                               value[q_value + copy_length - 1U]))
                        --copy_length;
                    if (copy_length < sizeof(buffer)) {
                        memcpy(buffer, value + q_value, copy_length);
                        buffer[copy_length] = '\0';
                        quality = strtod(buffer, &end);
                        if (end == buffer || *end != '\0')
                            quality = 0.0;
                    } else {
                        quality = 0.0;
                    }
                }
            }
            parameter = next;
        }
        if (format != 0 && quality > 0.0 && quality > best_quality) {
            best_quality = quality;
            best_format = format;
        }
        cursor = item_end < length ? item_end + 1U : item_end;
    }
    return best_format;
}

/**
 * @brief Recognizes a response format from request headers and body shape.
 *
 * @param request Parsed request or NULL.
 *
 * @return JSON, FORM or 0 when no evidence exists.
 */
static inline int pkgtool_http_message_response_recognize_request(
    struct pkgtool_http_message_response *this,
    const struct pkgtool_http_message_request *request) {
    const char *accept;
    const char *content_type;
    const void *body;
    const char *text;
    size_t length;
    size_t index;
    int format;
    const struct pkgtool_http_message *message;
    if (this == NULL || request == NULL)
        return 0;
    accept = pkgtool_http_message_request_header(request, "Accept");
    content_type =
        pkgtool_http_message_request_header(request, "Content-Type");
    format = pkgtool_http_message_response_recognize_format(this, accept, 1);
    if (format != 0)
        return format;
    format = pkgtool_http_message_response_recognize_format(
        this, content_type, 0);
    if (format != 0)
        return format;
    message = pkgtool_http_message_request_get_const_message(request);
    if (pkgtool_http_message_get_state(message) !=
        PKGTOOL_HTTP_MESSAGE_COMPLETE)
        return 0;
    body = pkgtool_http_message_get_source(message) +
        pkgtool_http_message_get_body_offset(message);
    length = pkgtool_http_message_get_body_length(message);
    text = (const char *)body;
    index = 0U;
    while (index < length && isspace((unsigned char)text[index]))
        ++index;
    if (index < length && (text[index] == '{' || text[index] == '['))
        return PKGTOOL_HTTP_RESPONSE_FORMAT_JSON;
    for (; index < length; ++index) {
        if (text[index] == '=')
            return PKGTOOL_HTTP_RESPONSE_FORMAT_FORM;
    }
    return 0;
}

/**
 * @brief Initializes a caller-owned response and chooses its output format.
 *
 * @param this Caller-owned response storage.
 * @param request Optional parsed request.
 * @param request_type Optional explicit format selector.
 *
 * @return 0 success; -1 for invalid input.
 */
static inline int pkgtool_http_message_response_init(
    struct pkgtool_http_message_response *this,
    const struct pkgtool_http_message_request *request,
    const char *request_type) {
    int format;
    if (this == NULL)
        return -1;
    memset(this, 0, sizeof(*this));
    if (request != NULL) {
        format = pkgtool_http_message_response_recognize_request(this, request);
    } else {
        format = pkgtool_http_message_response_recognize_format(
            this, request_type, 0);
    }
    if (request == NULL && format == 0 && request_type != NULL &&
        pkgtool_http_message_case_equal(
            NULL, request_type, strlen(request_type), "JSON", 4U))
        format = PKGTOOL_HTTP_RESPONSE_FORMAT_JSON;
    if (request == NULL && format == 0 && request_type != NULL &&
        pkgtool_http_message_case_equal(
            NULL, request_type, strlen(request_type), "FORM", 4U))
        format = PKGTOOL_HTTP_RESPONSE_FORMAT_FORM;
    this->format = format == 0
        ? PKGTOOL_HTTP_RESPONSE_FORMAT_JSON : format;
    return 0;
}

/**
 * @brief Releases one caller-owned response builder.
 *
 * @param this Response builder.
 *
 * @return 0 success; -1 for invalid input.
 */
static inline int pkgtool_http_message_response_release(
    struct pkgtool_http_message_response *this) {
    if (this == NULL)
        return -1;
    (void)pkgtool_http_message_response_clear(this);
    free(this->buffer);
    memset(this, 0, sizeof(*this));
    return 0;
}

/**
 * @brief Removes every response entry.
 *
 * @param this Response builder.
 *
 * @return Returns 0 on success; -1 for NULL input.
 */
static inline int pkgtool_http_message_response_clear(
    struct pkgtool_http_message_response *this) {
    struct pkgtool_http_message_response_entry *entry;
    if (this == NULL)
        return -1;
    entry = this->first;
    while (entry != NULL) {
        struct pkgtool_http_message_response_entry *next =
            pkgtool_http_message_response_entry_get_next(entry);
        (void)pkgtool_http_message_response_entry_release(entry);
        free(entry);
        entry = next;
    }
    this->first = NULL;
    this->last = NULL;
    this->count = 0U;
    this->buffer_length = 0U;
    return 0;
}

/**
 * @brief Removes one response key.
 *
 * @param this Response builder.
 * @param key Key.
 *
 * @return Returns 1 when removed; 0 when absent; -1 on invalid input.
 */
static inline int pkgtool_http_message_response_remove(
    struct pkgtool_http_message_response *this, const char *key) {
    struct pkgtool_http_message_response_entry *entry;
    struct pkgtool_http_message_response_entry *previous = NULL;
    if (this == NULL || key == NULL)
        return -1;
    for (entry = this->first; entry != NULL;
         entry = pkgtool_http_message_response_entry_get_next(entry)) {
        if (strcmp(
                pkgtool_http_message_response_entry_get_key(entry), key) == 0)
            break;
        previous = entry;
    }
    if (entry == NULL)
        return 0;
    if (previous == NULL)
        this->first = pkgtool_http_message_response_entry_get_next(entry);
    else
        (void)pkgtool_http_message_response_entry_set_next(
            previous, pkgtool_http_message_response_entry_get_next(entry));
    if (this->last == entry)
        this->last = previous;
    (void)pkgtool_http_message_response_entry_release(entry);
    free(entry);
    --this->count;
    this->buffer_length = 0U;
    return 1;
}

/**
 * @brief Returns the current response entry count.
 *
 * @param this Response builder.
 *
 * @return Entry count or 0.
 */
static inline size_t pkgtool_http_message_response_count(
    const struct pkgtool_http_message_response *this) {
    return this == NULL ? 0U : this->count;
}

/**
 * @brief Returns the selected response format.
 *
 * @param this Response builder.
 *
 * @return Format identifier or 0.
 */
static inline int pkgtool_http_message_response_format(
    const struct pkgtool_http_message_response *this) {
    return this == NULL ? 0 : this->format;
}

/**
 * @brief Returns the response Content-Type.
 *
 * @param this Response builder.
 *
 * @return Borrowed media type or NULL.
 */
static inline const char *pkgtool_http_message_response_content_type(
    const struct pkgtool_http_message_response *this) {
    if (this == NULL)
        return NULL;
    return this->format == PKGTOOL_HTTP_RESPONSE_FORMAT_FORM
        ? "application/x-www-form-urlencoded" : "application/json";
}

/**
 * @brief Sets one signed integer response value.
 *
 * @param this Response builder.
 * @param key Key.
 * @param value Value.
 *
 * @return Returns 0 on success; -1 on invalid input/allocation failure.
 */
static inline int pkgtool_http_message_response_set_int(
    struct pkgtool_http_message_response *this, const char *key, int64_t value) {
    union pkgtool_http_message_response_value stored = {0};
    stored.integer = value;
    return pkgtool_http_message_response_store(
        this, key, PKGTOOL_HTTP_RESPONSE_VALUE_INT, &stored, NULL, 0U);
}

/**
 * @brief Sets one unsigned integer response value.
 *
 * @param this Response builder.
 * @param key Key.
 * @param value Value.
 *
 * @return Returns 0 on success; -1 on invalid input/allocation failure.
 */
static inline int pkgtool_http_message_response_set_uint(
    struct pkgtool_http_message_response *this, const char *key, uint64_t value) {
    union pkgtool_http_message_response_value stored = {0};
    stored.unsigned_integer = value;
    return pkgtool_http_message_response_store(
        this, key, PKGTOOL_HTTP_RESPONSE_VALUE_UINT, &stored, NULL, 0U);
}

/**
 * @brief Sets one finite double response value.
 *
 * @param this Response builder.
 * @param key Key.
 * @param value Value.
 *
 * @return Returns 0 on success; -1 on invalid input/allocation failure.
 */
static inline int pkgtool_http_message_response_set_double(
    struct pkgtool_http_message_response *this, const char *key, double value) {
    union pkgtool_http_message_response_value stored = {0};
    if (!isfinite(value)) {
        errno = EDOM;
        return -1;
    }
    stored.number = value;
    return pkgtool_http_message_response_store(
        this, key, PKGTOOL_HTTP_RESPONSE_VALUE_DOUBLE, &stored, NULL, 0U);
}

/**
 * @brief Sets one boolean response value.
 *
 * @param this Response builder.
 * @param key Key.
 * @param value Boolean.
 *
 * @return Returns 0 on success; -1 on invalid input/allocation failure.
 */
static inline int pkgtool_http_message_response_set_bool(
    struct pkgtool_http_message_response *this, const char *key, int value) {
    union pkgtool_http_message_response_value stored = {0};
    stored.boolean = value != 0;
    return pkgtool_http_message_response_store(
        this, key, PKGTOOL_HTTP_RESPONSE_VALUE_BOOL, &stored, NULL, 0U);
}

/**
 * @brief Sets one string response value.
 *
 * @param this Response builder.
 * @param key Key.
 * @param value String.
 *
 * @return Returns 0 on success; -1 on invalid input/allocation failure.
 */
static inline int pkgtool_http_message_response_set_string(
    struct pkgtool_http_message_response *this, const char *key, const char *value) {
    union pkgtool_http_message_response_value stored = {0};
    return value == NULL ? -1 : pkgtool_http_message_response_store(
        this, key, PKGTOOL_HTTP_RESPONSE_VALUE_STRING, &stored, value,
        strlen(value));
}

/**
 * @brief Sets one JSON null response value.
 *
 * @param this Response builder.
 * @param key Key.
 *
 * @return Returns 0 on success; -1 on invalid input/allocation failure.
 */
static inline int pkgtool_http_message_response_set_null(
    struct pkgtool_http_message_response *this, const char *key) {
    union pkgtool_http_message_response_value stored = {0};
    return pkgtool_http_message_response_store(
        this, key, PKGTOOL_HTTP_RESPONSE_VALUE_NULL, &stored, NULL, 0U);
}

/**
 * @brief Sets one validated raw JSON response value.
 *
 * @param this Response builder.
 * @param key Key.
 * @param json JSON text.
 * @param length Byte count.
 *
 * @return Returns 0 on success; -1 on invalid/unsupported/invalid JSON input.
 */
static inline int pkgtool_http_message_response_set_json(
    struct pkgtool_http_message_response *this, const char *key, const char *json, size_t length) {
    struct pkgtool_json parsed;
    union pkgtool_http_message_response_value stored = {0};
    if (this == NULL || key == NULL || json == NULL ||
        this->format != PKGTOOL_HTTP_RESPONSE_FORMAT_JSON ||
        pkgtool_json_init(&parsed, json, length) != 0 ||
        pkgtool_json_parse(&parsed) != 0) {
        errno = EINVAL;
        return -1;
    }
    return pkgtool_http_message_response_store(
        this, key, PKGTOOL_HTTP_RESPONSE_VALUE_JSON, &stored, json, length);
}

/**
 * @brief Rebuilds and returns the serialized response body.
 *
 * @param this Response builder.
 * @param size Optional serialized byte count.
 *
 * @return Borrowed NUL-terminated body or NULL on failure.
 */
static inline const char *pkgtool_http_message_response_body(
    struct pkgtool_http_message_response *this, size_t *size) {
    if (size != NULL)
        *size = 0U;
    if (this == NULL || pkgtool_http_message_response_rebuild(this) != 0)
        return NULL;
    if (size != NULL)
        *size = this->buffer_length;
    return this->buffer;
}

/**
 * @brief Copies the serialized response body.
 *
 * @param this Response builder.
 * @param output Caller buffer.
 * @param capacity Capacity including NUL.
 *
 * @return Returns 0 on success; -1 on invalid input/insufficient capacity.
 */
static inline int pkgtool_http_message_response_body_copy(
    struct pkgtool_http_message_response *this, char *output, size_t capacity) {
    size_t length;
    const char *body;
    if (output == NULL || capacity == 0U)
        return -1;
    body = pkgtool_http_message_response_body(this, &length);
    if (body == NULL || length >= capacity)
        return -1;
    memcpy(output, body, length + 1U);
    return 0;
}

#endif
