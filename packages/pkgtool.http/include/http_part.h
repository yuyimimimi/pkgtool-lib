/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http_part.h
 * @brief Defines one read-only multipart/form-data part exposed to handlers.
 */
#ifndef HTTP_PART_H
#define HTTP_PART_H

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "http_file.h"
#include "http_file_pool.h"

/**
 * @brief One multipart part with metadata and framework-owned content.
 */
struct http_part {
    struct http_part *next;
    struct http_file *content;
    char *name;
    char *filename;
    char *content_type;
    size_t size;
    int file_part;
    int initialized;
};

/** @brief Reads the next multipart part. @param this Part. @return Next part or NULL. */
static inline struct http_part *http_part_get_next(struct http_part *this) {
    return this == NULL ? NULL : this->next;
}

/** @brief Sets the next multipart part. @param this Part. @param value Next. @return 0/-1. */
static inline int http_part_set_next(
    struct http_part *this, struct http_part *value) {
    if (this == NULL)
        return -1;
    this->next = value;
    return 0;
}

/**
 * @brief Initializes an empty part.
 *
 * @param this Part.
 * @return 0 on success; -1 for NULL input.
 */
static inline int http_part_init(struct http_part *this) {
    if (this == NULL)
        return -1;
    memset(this, 0, sizeof(*this));
    this->initialized = 1;
    return 0;
}

/**
 * @brief Replaces one part-owned string.
 *
 * @param this Part used for object-style dispatch.
 * @param target Owned string pointer.
 * @param value New value; NULL clears.
 * @return 0 on success; -1 on allocation failure.
 */
static inline int http_part_replace_string(
    struct http_part *this, char **target, const char *value) {
    char *copy = NULL;
    (void)this;
    if (this == NULL || target == NULL)
        return -1;
    if (value != NULL) {
        size_t length = strlen(value);
        copy = (char *)malloc(length + 1U);
        if (copy == NULL)
            return -1;
        memcpy(copy, value, length + 1U);
    }
    free(*target);
    *target = copy;
    return 0;
}

/** @brief Reads form field name. @param this Part. @return Borrowed name. */
static inline const char *http_part_get_name(struct http_part *this) {
    return this == NULL || this->name == NULL ? "" : this->name;
}

/** @brief Sets form field name. @param this Part. @param value Name. @return 0/-1. */
static inline int http_part_set_name(
    struct http_part *this, const char *value) {
    return this == NULL ? -1 :
        http_part_replace_string(this, &this->name, value);
}

/** @brief Reads client filename. @param this Part. @return Borrowed filename. */
static inline const char *http_part_get_filename(struct http_part *this) {
    return this == NULL || this->filename == NULL ? "" : this->filename;
}

/** @brief Sets client filename. @param this Part. @param value Filename. @return 0/-1. */
static inline int http_part_set_filename(
    struct http_part *this, const char *value) {
    return this == NULL ? -1 :
        http_part_replace_string(this, &this->filename, value);
}

/** @brief Reads part Content-Type. @param this Part. @return Borrowed type. */
static inline const char *http_part_get_content_type(
    struct http_part *this) {
    return this == NULL || this->content_type == NULL
        ? "application/octet-stream" : this->content_type;
}

/** @brief Sets part Content-Type. @param this Part. @param value Type. @return 0/-1. */
static inline int http_part_set_content_type(
    struct http_part *this, const char *value) {
    return this == NULL ? -1 :
        http_part_replace_string(this, &this->content_type, value);
}

/** @brief Reads framework-owned part content. @param this Part. @return File or NULL. */
static inline struct http_file *http_part_get_content(
    struct http_part *this) {
    return this == NULL ? NULL : this->content;
}

/**
 * @brief Attaches one framework-owned content file.
 *
 * @param this Part.
 * @param file File from the same server pool; ownership transfers.
 * @return 0 on success; -1 for invalid input or existing content.
 */
static inline int http_part_set_content(
    struct http_part *this, struct http_file *file) {
    if (this == NULL || file == NULL || this->content != NULL)
        return -1;
    this->content = file;
    this->size = http_file_get_size(file);
    return 0;
}

/** @brief Reads logical content size. @param this Part. @return Byte count. */
static inline size_t http_part_get_size(struct http_part *this) {
    return this == NULL ? 0U : this->size;
}

/** @brief Reports whether filename metadata was present. @param this Part. @return Flag. */
static inline int http_part_is_file(struct http_part *this) {
    return this == NULL ? 0 : this->file_part;
}

/** @brief Sets file-part classification. @param this Part. @param value Flag. @return 0/-1. */
static inline int http_part_set_file(struct http_part *this, int value) {
    if (this == NULL)
        return -1;
    this->file_part = value != 0;
    return 0;
}

/**
 * @brief Releases part metadata and content back to its server pool.
 *
 * @param this Part.
 * @param pool Pool that created content; may be NULL when content is absent.
 * @return 0 on success; -1 on invalid content ownership.
 */
static inline int http_part_release(
    struct http_part *this, struct http_file_pool *pool) {
    int result = 0;
    if (this == NULL || !this->initialized)
        return -1;
    if (this->content != NULL) {
        if (pool == NULL ||
            http_file_get_owner(this->content) != pool)
            result = -1;
        else
            result = http_file_pool_release_file(pool, this->content);
    }
    free(this->name);
    free(this->filename);
    free(this->content_type);
    memset(this, 0, sizeof(*this));
    return result;
}

#endif
