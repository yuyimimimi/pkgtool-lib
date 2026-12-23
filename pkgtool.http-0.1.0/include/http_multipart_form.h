/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http_multipart_form.h
 * @brief Defines one parsed multipart/form-data collection.
 * @note The form owns every http_part and each part's content http_file.
 */
#ifndef HTTP_MULTIPART_FORM_H
#define HTTP_MULTIPART_FORM_H

#include <ctype.h>
#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "http_file.h"
#include "http_file_pool.h"
#include "http_part.h"
#include "../internal/server/config/pkgtool_http_server_config.h"

#define HTTP_MULTIPART_BOUNDARY_CAPACITY 72U
#define HTTP_MULTIPART_BUFFER_CAPACITY (64U * 1024U)

/**
 * @brief One multipart form and its ordered part list.
 */
struct http_multipart_form {
    struct http_file_pool *pool;
    struct http_part *head;
    struct http_part *tail;
    size_t count;
    char boundary[HTTP_MULTIPART_BOUNDARY_CAPACITY];
    int initialized;
};

/**
 * @brief Initializes an empty form.
 *
 * @param this Form.
 * @param pool Server file pool used for all part content.
 * @return 0 on success; -1 for invalid input.
 */
static inline int http_multipart_form_init(
    struct http_multipart_form *this, struct http_file_pool *pool) {
    if (this == NULL || pool == NULL)
        return -1;
    memset(this, 0, sizeof(*this));
    this->pool = pool;
    this->initialized = 1;
    return 0;
}

/** @brief Reads the first part. @param this Form. @return Part or NULL. */
static inline struct http_part *http_multipart_form_get_head(
    struct http_multipart_form *this) {
    return this == NULL ? NULL : this->head;
}

/** @brief Reads the part count. @param this Form. @return Part count. */
static inline size_t http_multipart_form_get_count(
    struct http_multipart_form *this) {
    return this == NULL ? 0U : this->count;
}

/** @brief Reads the validated boundary. @param this Form. @return Boundary text. */
static inline const char *http_multipart_form_get_boundary(
    struct http_multipart_form *this) {
    return this == NULL ? "" : this->boundary;
}

/**
 * @brief Finds one part by form field name.
 *
 * @param this Form.
 * @param name Field name.
 * @return Borrowed part or NULL.
 */
static inline struct http_part *http_multipart_form_find(
    struct http_multipart_form *this, const char *name) {
    struct http_part *part;
    if (this == NULL || name == NULL)
        return NULL;
    for (part = this->head; part != NULL;
         part = http_part_get_next(part)) {
        if (strcmp(http_part_get_name(part), name) == 0)
            return part;
    }
    return NULL;
}

/**
 * @brief Appends one part and rejects duplicate names.
 *
 * @param this Form.
 * @param part Caller-owned part body; ownership transfers on success.
 * @return 0 on success; -1 for duplicate/invalid input.
 */
static inline int http_multipart_form_add(
    struct http_multipart_form *this, struct http_part *part) {
    if (this == NULL || !this->initialized || part == NULL ||
        http_part_get_name(part)[0] == '\0' ||
        http_multipart_form_find(this, http_part_get_name(part)) != NULL)
        return -1;
    (void)http_part_set_next(part, NULL);
    if (this->tail == NULL)
        this->head = part;
    else
        (void)http_part_set_next(this->tail, part);
    this->tail = part;
    ++this->count;
    return 0;
}

/**
 * @brief Releases every part and its content.
 *
 * @param this Form.
 * @return 0 on success; -1 on invalid input or content ownership mismatch.
 */
static inline int http_multipart_form_release(
    struct http_multipart_form *this) {
    struct http_part *part;
    int result = 0;
    if (this == NULL)
        return -1;
    part = this->head;
    while (part != NULL) {
        struct http_part *next = http_part_get_next(part);
        if (http_part_release(part, this->pool) != 0)
            result = -1;
        free(part);
        part = next;
    }
    memset(this, 0, sizeof(*this));
    return result;
}

/**
 * @brief Extracts the boundary parameter from multipart Content-Type.
 *
 * @param this Form.
 * @param content_type Header value.
 * @return 0 on success; -1 for missing/invalid boundary.
 */
static inline int http_multipart_form_parse_boundary(
    struct http_multipart_form *this, const char *content_type) {
    const char *cursor;
    if (this == NULL || content_type == NULL ||
        strncasecmp(content_type, "multipart/form-data", 19U) != 0)
        return -1;
    cursor = content_type + 19U;
    while ((cursor = strchr(cursor, ';')) != NULL) {
        const char *name;
        size_t name_length;
        const char *value;
        size_t value_length;
        ++cursor;
        while (*cursor == ' ' || *cursor == '\t')
            ++cursor;
        name = cursor;
        while (isalnum((unsigned char)*cursor) || *cursor == '-' ||
               *cursor == '_')
            ++cursor;
        name_length = (size_t)(cursor - name);
        while (*cursor == ' ' || *cursor == '\t')
            ++cursor;
        if (*cursor != '=')
            continue;
        ++cursor;
        while (*cursor == ' ' || *cursor == '\t')
            ++cursor;
        if (*cursor == '"') {
            ++cursor;
            value = cursor;
            while (*cursor != '\0' && *cursor != '"') {
                if (*cursor == '\\' && cursor[1] != '\0')
                    ++cursor;
                ++cursor;
            }
            if (*cursor != '"')
                return -1;
            value_length = (size_t)(cursor - value);
            ++cursor;
        } else {
            value = cursor;
            while (*cursor != '\0' && *cursor != ';' &&
                   *cursor != ' ' && *cursor != '\t')
                ++cursor;
            value_length = (size_t)(cursor - value);
        }
        if (name_length == 8U &&
            strncasecmp(name, "boundary", 8U) == 0) {
            size_t index;
            if (value_length == 0U ||
                value_length >= sizeof(this->boundary))
                return -1;
            for (index = 0U; index < value_length; ++index) {
                unsigned char byte = (unsigned char)value[index];
                if (byte < 0x21U || byte > 0x7eU)
                    return -1;
            }
            memcpy(this->boundary, value, value_length);
            this->boundary[value_length] = '\0';
            return 0;
        }
    }
    return -1;
}

/**
 * @brief Reads one quoted or token header parameter.
 *
 * @param this Form used for object-style dispatch.
 * @param source Parameter text.
 * @param name Parameter name.
 * @param output Output buffer.
 * @param capacity Output capacity including NUL.
 * @param present Optional presence output.
 * @return 0 on success; 1 for absent; -1 for malformed input.
 */
static inline int http_multipart_form_header_parameter(
    struct http_multipart_form *this, const char *source,
    const char *name, char *output, size_t capacity, int *present) {
    const char *cursor = source;
    size_t name_length = strlen(name);
    if (present != NULL)
        *present = 0;
    if (this == NULL || source == NULL || name == NULL ||
        output == NULL || capacity == 0U)
        return -1;
    while (*cursor != '\0') {
        const char *key;
        const char *value;
        size_t value_length;
        while (*cursor == ' ' || *cursor == '\t' || *cursor == ';')
            ++cursor;
        key = cursor;
        while (isalnum((unsigned char)*cursor) || *cursor == '-' ||
               *cursor == '_')
            ++cursor;
        if ((size_t)(cursor - key) != name_length ||
            strncasecmp(key, name, name_length) != 0) {
            while (*cursor != '\0' && *cursor != ';')
                ++cursor;
            continue;
        }
        while (*cursor == ' ' || *cursor == '\t')
            ++cursor;
        if (*cursor != '=')
            return -1;
        ++cursor;
        while (*cursor == ' ' || *cursor == '\t')
            ++cursor;
        if (*cursor == '"') {
            size_t written = 0U;
            ++cursor;
            while (*cursor != '\0' && *cursor != '"') {
                char byte = *cursor++;
                if (byte == '\\' && *cursor != '\0')
                    byte = *cursor++;
                if (written + 1U >= capacity)
                    return -1;
                output[written++] = byte;
            }
            if (*cursor != '"')
                return -1;
            ++cursor;
            value = output;
            value_length = written;
        } else {
            size_t written = 0U;
            value = cursor;
            while (*cursor != '\0' && *cursor != ';')
                ++cursor;
            value_length = (size_t)(cursor - value);
            while (value_length != 0U &&
                   (value[value_length - 1U] == ' ' ||
                    value[value_length - 1U] == '\t'))
                --value_length;
            if (value_length + 1U > capacity)
                return -1;
            memcpy(output, value, value_length);
            output[value_length] = '\0';
            written = value_length;
            value_length = written;
        }
        output[value_length] = '\0';
        if (present != NULL)
            *present = 1;
        return 0;
    }
    return 1;
}

/**
 * @brief Finds one CRLF-terminated header value.
 *
 * @param this Form used for object-style dispatch.
 * @param headers Header block.
 * @param headers_length Header byte count.
 * @param name Case-insensitive header name.
 * @param output Output buffer.
 * @param capacity Output capacity.
 * @return 0 found; 1 absent; -1 malformed/oversized.
 */
static inline int http_multipart_form_find_header(
    struct http_multipart_form *this, const char *headers,
    size_t headers_length, const char *name,
    char *output, size_t capacity) {
    size_t cursor = 0U;
    size_t name_length = strlen(name);
    (void)this;
    while (cursor < headers_length) {
        size_t end = cursor;
        size_t colon = cursor;
        size_t start;
        size_t value_end;
        while (end < headers_length) {
            if (end + 1U < headers_length &&
                headers[end] == '\r' && headers[end + 1U] == '\n')
                break;
            ++end;
        }
        while (colon < end && headers[colon] != ':')
            ++colon;
        if (colon == end)
            return -1;
        if (colon - cursor == name_length &&
            strncasecmp(headers + cursor, name, name_length) == 0) {
            start = colon + 1U;
            while (start < end &&
                   (headers[start] == ' ' || headers[start] == '\t'))
                ++start;
            value_end = end;
            while (value_end > start &&
                   (headers[value_end - 1U] == ' ' ||
                    headers[value_end - 1U] == '\t'))
                --value_end;
            if (value_end - start + 1U > capacity)
                return -1;
            memcpy(output, headers + start, value_end - start);
            output[value_end - start] = '\0';
            return 0;
        }
        cursor = end + 2U;
    }
    return 1;
}

/**
 * @brief Finds one byte sequence in a bounded buffer.
 *
 * @param this Form used for object-style dispatch.
 * @param data Buffer bytes.
 * @param length Buffer size.
 * @param needle Needle bytes.
 * @param needle_length Needle size.
 * @return Byte offset or SIZE_MAX.
 */
static inline size_t http_multipart_form_find_bytes(
    struct http_multipart_form *this, const unsigned char *data,
    size_t length, const void *needle, size_t needle_length) {
    size_t index;
    (void)this;
    if (data == NULL || needle == NULL || needle_length == 0U ||
        length < needle_length)
        return SIZE_MAX;
    for (index = 0U; index <= length - needle_length; ++index) {
        if (memcmp(data + index, needle, needle_length) == 0)
            return index;
    }
    return SIZE_MAX;
}

/**
 * @brief Refills a multipart parsing buffer from memory or one http_file.
 *
 * @param this Form.
 * @param memory Memory source or NULL.
 * @param memory_length Memory source length.
 * @param file File source or NULL.
 * @param source_offset Source read offset.
 * @param buffer Work buffer.
 * @param buffer_size Current valid bytes.
 * @param capacity Buffer capacity.
 * @param eof Output source-end flag.
 * @return 0 on success; -1 on read failure.
 */
static inline int http_multipart_form_refill(
    struct http_multipart_form *this, const unsigned char *memory,
    size_t memory_length, struct http_file *file, size_t *source_offset,
    unsigned char *buffer, size_t *buffer_size, size_t capacity,
    int *eof) {
    size_t available;
    size_t copied = 0U;
    if (this == NULL || source_offset == NULL || buffer == NULL ||
        buffer_size == NULL || eof == NULL || *buffer_size >= capacity)
        return -1;
    if (*eof)
        return 0;
    available = capacity - *buffer_size;
    if (memory != NULL) {
        if (*source_offset >= memory_length) {
            *eof = 1;
            return 0;
        }
        copied = memory_length - *source_offset;
        if (copied > available)
            copied = available;
        memcpy(buffer + *buffer_size, memory + *source_offset, copied);
        *source_offset += copied;
        if (*source_offset == memory_length)
            *eof = 1;
    } else if (file != NULL) {
        uint64_t size = http_file_get_size(file);
        if ((uint64_t)*source_offset >= size) {
            *eof = 1;
            return 0;
        }
        if ((uint64_t)(size - *source_offset) < available)
            available = (size_t)(size - *source_offset);
        if (http_file_read(
                file, *source_offset, buffer + *buffer_size,
                available, &copied) != 0)
            return -1;
        *source_offset += copied;
        if ((uint64_t)*source_offset == size)
            *eof = 1;
    } else {
        *eof = 1;
        return 0;
    }
    *buffer_size += copied;
    return 0;
}

/**
 * @brief Parses one multipart message from memory or one streamed body file.
 *
 * @param this Initialized form.
 * @param content_type Multipart Content-Type header.
 * @param memory Memory body, or NULL when using a file.
 * @param memory_length Memory body length.
 * @param body_file Whole multipart body file, or NULL for memory.
 * @return 0 on success; -1 on malformed/oversized/parser failure.
 */
static inline int http_multipart_form_parse(
    struct http_multipart_form *this, const char *content_type,
    const unsigned char *memory, size_t memory_length,
    struct http_file *body_file) {
    unsigned char *buffer = NULL;
    unsigned char *needle = NULL;
    char *headers = NULL;
    size_t buffer_size = 0U;
    size_t source_offset = 0U;
    size_t boundary_length;
    size_t needle_length;
    int eof = 0;
    int result = -1;
    if (this == NULL || !this->initialized || content_type == NULL ||
        (memory == NULL && body_file == NULL))
        return -1;
    if (http_multipart_form_parse_boundary(this, content_type) != 0)
        return -1;
    boundary_length = strlen(this->boundary);
    needle_length = boundary_length + 4U;
    buffer = (unsigned char *)malloc(HTTP_MULTIPART_BUFFER_CAPACITY);
    needle = (unsigned char *)malloc(needle_length);
    headers = (char *)malloc(CONFIG_PKGTOOL_HTTP_SERVER_HEADER_CAPACITY + 1U);
    if (buffer == NULL || needle == NULL || headers == NULL)
        goto cleanup;
    needle[0] = '\r';
    needle[1] = '\n';
    needle[2] = '-';
    needle[3] = '-';
    memcpy(needle + 4U, this->boundary, boundary_length);
    while (buffer_size < boundary_length + 2U && !eof) {
        if (http_multipart_form_refill(
                this, memory, memory_length, body_file, &source_offset,
                buffer, &buffer_size, HTTP_MULTIPART_BUFFER_CAPACITY,
                &eof) != 0)
            goto cleanup;
    }
    if (buffer_size < boundary_length + 2U ||
        buffer[0] != '-' || buffer[1] != '-' ||
        memcmp(buffer + 2U, this->boundary, boundary_length) != 0)
        goto cleanup;
    buffer_size -= boundary_length + 2U;
    memmove(
        buffer, buffer + boundary_length + 2U, buffer_size);
    for (;;) {
        struct http_part *part = NULL;
        struct http_file *content = NULL;
        char disposition[512];
        char part_name[256];
        char filename[256];
        char part_type[128];
        size_t header_end;
        size_t delimiter;
        size_t content_offset = 0U;
        int present_name;
        int present_filename;
        int present_type;
        while (buffer_size < 2U && !eof) {
            if (http_multipart_form_refill(
                    this, memory, memory_length, body_file, &source_offset,
                    buffer, &buffer_size, HTTP_MULTIPART_BUFFER_CAPACITY,
                    &eof) != 0)
                goto part_fail;
        }
        if (buffer_size >= 2U && buffer[0] == '-' && buffer[1] == '-') {
            result = 0;
            goto cleanup;
        }
        if (buffer_size < 2U || buffer[0] != '\r' || buffer[1] != '\n')
            goto part_fail;
        buffer_size -= 2U;
        memmove(buffer, buffer + 2U, buffer_size);
        header_end = SIZE_MAX;
        while (header_end == SIZE_MAX) {
            header_end = http_multipart_form_find_bytes(
                this, buffer, buffer_size, "\r\n\r\n", 4U);
            if (header_end == SIZE_MAX) {
                if (eof)
                    break;
                if (buffer_size > CONFIG_PKGTOOL_HTTP_SERVER_HEADER_CAPACITY)
                    goto part_fail;
                if (http_multipart_form_refill(
                        this, memory, memory_length, body_file,
                        &source_offset, buffer, &buffer_size,
                        HTTP_MULTIPART_BUFFER_CAPACITY, &eof) != 0)
                    goto part_fail;
            }
        }
        if (header_end == SIZE_MAX ||
            header_end > CONFIG_PKGTOOL_HTTP_SERVER_HEADER_CAPACITY)
            goto part_fail;
        memcpy(headers, buffer, header_end);
        headers[header_end] = '\0';
        buffer_size -= header_end + 4U;
        memmove(buffer, buffer + header_end + 4U, buffer_size);
        if (http_multipart_form_find_header(
                this, headers, header_end, "Content-Disposition",
                disposition, sizeof(disposition)) != 0 ||
            http_multipart_form_header_parameter(
                this, disposition, "name", part_name,
                sizeof(part_name), &present_name) != 0 ||
            !present_name)
            goto part_fail;
        present_filename = 0;
        filename[0] = '\0';
        (void)http_multipart_form_header_parameter(
            this, disposition, "filename", filename,
            sizeof(filename), &present_filename);
        present_type = http_multipart_form_find_header(
            this, headers, header_end, "Content-Type",
            part_type, sizeof(part_type)) == 0;
        part = (struct http_part *)calloc(1U, sizeof(*part));
        if (part == NULL || http_part_init(part) != 0 ||
            http_part_set_name(part, part_name) != 0 ||
            (present_filename &&
             http_part_set_filename(part, filename) != 0) ||
            (present_type &&
             http_part_set_content_type(part, part_type) != 0) ||
            http_part_set_file(part, present_filename) != 0)
            goto part_fail;
        content = http_file_pool_request_file_auto(this->pool);
        if (content == NULL ||
            http_part_set_content(part, content) != 0)
            goto part_fail;
        content = NULL;
        for (;;) {
            delimiter = http_multipart_form_find_bytes(
                this, buffer, buffer_size, needle, needle_length);
            if (delimiter != SIZE_MAX) {
                if (delimiter != 0U &&
                    http_file_write(
                        http_part_get_content(part), content_offset,
                        buffer, delimiter, NULL) != 0)
                    goto part_fail;
                content_offset += delimiter;
                buffer_size -= delimiter + needle_length;
                memmove(
                    buffer, buffer + delimiter + needle_length,
                    buffer_size);
                if (http_file_set_read_only(
                        http_part_get_content(part), 1) != 0)
                    goto part_fail;
                if (http_multipart_form_add(this, part) != 0)
                    goto part_fail;
                part = NULL;
                break;
            }
            if (buffer_size > needle_length - 1U) {
                size_t write_size = buffer_size - (needle_length - 1U);
                if (http_file_write(
                        http_part_get_content(part), content_offset,
                        buffer, write_size, NULL) != 0)
                    goto part_fail;
                content_offset += write_size;
                buffer_size -= write_size;
                memmove(buffer, buffer + write_size, buffer_size);
            }
            if (eof)
                goto part_fail;
            if (http_multipart_form_refill(
                    this, memory, memory_length, body_file, &source_offset,
                    buffer, &buffer_size, HTTP_MULTIPART_BUFFER_CAPACITY,
                    &eof) != 0)
                goto part_fail;
        }
        continue;

part_fail:
        if (content != NULL)
            (void)http_file_pool_release_file(this->pool, content);
        if (part != NULL) {
            (void)http_part_release(part, this->pool);
            free(part);
        }
        goto cleanup;
    }

cleanup:
    if (result != 0) {
        struct http_part *part = this->head;
        while (part != NULL) {
            struct http_part *next = http_part_get_next(part);
            (void)http_part_release(part, this->pool);
            free(part);
            part = next;
        }
        this->head = NULL;
        this->tail = NULL;
        this->count = 0U;
    }
    free(headers);
    free(needle);
    free(buffer);
    return result;
}

#endif
