/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http2_hpack_dynamic_table.h
 * @brief Defines one bounded, FIFO HPACK dynamic table.
 * @note Entry names and values are copied and owned by this object.
 */
#ifndef HTTP2_HPACK_DYNAMIC_TABLE_H
#define HTTP2_HPACK_DYNAMIC_TABLE_H

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define HTTP2_HPACK_DYNAMIC_ENTRY_CAPACITY 128U

struct http2_hpack_dynamic_table {
    char **names;
    char **values;
    size_t *name_lengths;
    size_t *value_lengths;
    size_t count;
    size_t size;
    size_t maximum_size;
};

/**
 * @brief Initializes one empty dynamic table.
 *
 * @param this Table.
 * @param maximum_size Initial maximum byte size.
 * @return 0 on success; -1 on invalid input/allocation failure.
 */
static inline int http2_hpack_dynamic_table_init(
    struct http2_hpack_dynamic_table *this, size_t maximum_size) {
    if (this == NULL)
        return -1;
    memset(this, 0, sizeof(*this));
    this->names = calloc(
        HTTP2_HPACK_DYNAMIC_ENTRY_CAPACITY, sizeof(*this->names));
    this->values = calloc(
        HTTP2_HPACK_DYNAMIC_ENTRY_CAPACITY, sizeof(*this->values));
    this->name_lengths = calloc(
        HTTP2_HPACK_DYNAMIC_ENTRY_CAPACITY,
        sizeof(*this->name_lengths));
    this->value_lengths = calloc(
        HTTP2_HPACK_DYNAMIC_ENTRY_CAPACITY,
        sizeof(*this->value_lengths));
    if (this->names == NULL || this->values == NULL ||
        this->name_lengths == NULL || this->value_lengths == NULL) {
        free(this->value_lengths);
        free(this->name_lengths);
        free(this->values);
        free(this->names);
        memset(this, 0, sizeof(*this));
        return -1;
    }
    this->maximum_size = maximum_size;
    return 0;
}

/**
 * @brief Removes every dynamic entry without changing the maximum size.
 *
 * @param this Table.
 * @return 0 on success; -1 for invalid input.
 */
static inline int http2_hpack_dynamic_table_clear(
    struct http2_hpack_dynamic_table *this) {
    size_t index;
    if (this == NULL)
        return -1;
    for (index = 0U; index < this->count; ++index) {
        free(this->names[index]);
        free(this->values[index]);
        this->names[index] = NULL;
        this->values[index] = NULL;
        this->name_lengths[index] = 0U;
        this->value_lengths[index] = 0U;
    }
    this->count = 0U;
    this->size = 0U;
    return 0;
}

/**
 * @brief Releases one dynamic table and all entries.
 *
 * @param this Table.
 * @return 0 on success; -1 for invalid input.
 */
static inline int http2_hpack_dynamic_table_release(
    struct http2_hpack_dynamic_table *this) {
    if (this == NULL)
        return -1;
    (void)http2_hpack_dynamic_table_clear(this);
    free(this->value_lengths);
    free(this->name_lengths);
    free(this->values);
    free(this->names);
    memset(this, 0, sizeof(*this));
    return 0;
}

/** @brief Reads entry count. @param this Table. @return Count. */
static inline size_t http2_hpack_dynamic_table_get_count(
    const struct http2_hpack_dynamic_table *this) {
    return this == NULL ? 0U : this->count;
}

/** @brief Reads current entry bytes. @param this Table. @return Size. */
static inline size_t http2_hpack_dynamic_table_get_size(
    const struct http2_hpack_dynamic_table *this) {
    return this == NULL ? 0U : this->size;
}

/** @brief Reads maximum entry bytes. @param this Table. @return Maximum. */
static inline size_t http2_hpack_dynamic_table_get_maximum_size(
    const struct http2_hpack_dynamic_table *this) {
    return this == NULL ? 0U : this->maximum_size;
}

/**
 * @brief Evicts oldest entries until the configured maximum is satisfied.
 *
 * @param this Table.
 * @return 0 on success; -1 for invalid input.
 */
static inline int http2_hpack_dynamic_table_evict_to_limit(
    struct http2_hpack_dynamic_table *this) {
    if (this == NULL)
        return -1;
    while (this->count != 0U && this->size > this->maximum_size) {
        size_t last = this->count - 1U;
        this->size -=
            this->name_lengths[last] + this->value_lengths[last] + 32U;
        free(this->names[last]);
        free(this->values[last]);
        this->names[last] = NULL;
        this->values[last] = NULL;
        this->name_lengths[last] = 0U;
        this->value_lengths[last] = 0U;
        this->count -= 1U;
    }
    return 0;
}

/**
 * @brief Changes the maximum dynamic-table size and evicts as required.
 *
 * @param this Table.
 * @param maximum_size New maximum.
 * @return 0 on success; -1 for invalid input.
 */
static inline int http2_hpack_dynamic_table_set_maximum_size(
    struct http2_hpack_dynamic_table *this, size_t maximum_size) {
    if (this == NULL)
        return -1;
    this->maximum_size = maximum_size;
    return http2_hpack_dynamic_table_evict_to_limit(this);
}

/**
 * @brief Adds one newest dynamic-table entry.
 *
 * @param this Table.
 * @param name Name bytes.
 * @param name_length Name length.
 * @param value Value bytes.
 * @param value_length Value length.
 * @return 0 on success/no-op oversize entry; -1 on invalid input/allocation.
 */
static inline int http2_hpack_dynamic_table_add(
    struct http2_hpack_dynamic_table *this, const char *name,
    size_t name_length, const char *value, size_t value_length) {
    char *name_copy;
    char *value_copy;
    size_t entry_size;
    if (this == NULL || name == NULL || value == NULL ||
        name_length > SIZE_MAX - value_length - 33U)
        return -1;
    entry_size = name_length + value_length + 32U;
    if (entry_size > this->maximum_size)
        return http2_hpack_dynamic_table_clear(this);
    if (this->count == HTTP2_HPACK_DYNAMIC_ENTRY_CAPACITY)
        return -1;
    name_copy = malloc(name_length + 1U);
    value_copy = malloc(value_length + 1U);
    if (name_copy == NULL || value_copy == NULL) {
        free(value_copy);
        free(name_copy);
        return -1;
    }
    memcpy(name_copy, name, name_length);
    name_copy[name_length] = '\0';
    memcpy(value_copy, value, value_length);
    value_copy[value_length] = '\0';
    if (this->count != 0U) {
        memmove(
            this->names + 1U, this->names,
            this->count * sizeof(*this->names));
        memmove(
            this->values + 1U, this->values,
            this->count * sizeof(*this->values));
        memmove(
            this->name_lengths + 1U, this->name_lengths,
            this->count * sizeof(*this->name_lengths));
        memmove(
            this->value_lengths + 1U, this->value_lengths,
            this->count * sizeof(*this->value_lengths));
    }
    this->names[0] = name_copy;
    this->values[0] = value_copy;
    this->name_lengths[0] = name_length;
    this->value_lengths[0] = value_length;
    this->count += 1U;
    this->size += entry_size;
    return http2_hpack_dynamic_table_evict_to_limit(this);
}

/**
 * @brief Returns one one-based dynamic entry.
 *
 * @param this Table.
 * @param index One-based dynamic index.
 * @param name Output borrowed name.
 * @param name_length Output name length.
 * @param value Output borrowed value.
 * @param value_length Output value length.
 * @return 0 on success; -1 for invalid/out-of-range input.
 */
static inline int http2_hpack_dynamic_table_get(
    const struct http2_hpack_dynamic_table *this, uint32_t index,
    const char **name, size_t *name_length,
    const char **value, size_t *value_length) {
    size_t slot;
    if (this == NULL || index == 0U || index > this->count ||
        name == NULL || name_length == NULL ||
        value == NULL || value_length == NULL)
        return -1;
    slot = (size_t)index - 1U;
    *name = this->names[slot];
    *name_length = this->name_lengths[slot];
    *value = this->values[slot];
    *value_length = this->value_lengths[slot];
    return 0;
}

/**
 * @brief Finds the newest dynamic entry with one name.
 *
 * @param this Table.
 * @param name Header name.
 * @param name_length Name length.
 * @param index Output one-based dynamic index.
 * @return 1 found, 0 not found, -1 invalid input.
 */
static inline int http2_hpack_dynamic_table_find_name(
    const struct http2_hpack_dynamic_table *this, const char *name,
    size_t name_length, uint32_t *index) {
    size_t slot;
    if (index != NULL)
        *index = 0U;
    if (this == NULL || name == NULL)
        return -1;
    for (slot = 0U; slot < this->count; ++slot) {
        if (this->name_lengths[slot] == name_length &&
            memcmp(this->names[slot], name, name_length) == 0) {
            if (index != NULL)
                *index = (uint32_t)slot + 1U;
            return 1;
        }
    }
    return 0;
}

/**
 * @brief Finds one exact dynamic entry.
 *
 * @param this Table.
 * @param name Header name.
 * @param name_length Name length.
 * @param value Header value.
 * @param value_length Value length.
 * @param index Output one-based dynamic index.
 * @return 1 found, 0 not found, -1 invalid input.
 */
static inline int http2_hpack_dynamic_table_find_exact(
    const struct http2_hpack_dynamic_table *this, const char *name,
    size_t name_length, const char *value, size_t value_length,
    uint32_t *index) {
    size_t slot;
    if (index != NULL)
        *index = 0U;
    if (this == NULL || name == NULL || value == NULL)
        return -1;
    for (slot = 0U; slot < this->count; ++slot) {
        if (this->name_lengths[slot] == name_length &&
            this->value_lengths[slot] == value_length &&
            memcmp(this->names[slot], name, name_length) == 0 &&
            memcmp(this->values[slot], value, value_length) == 0) {
            if (index != NULL)
                *index = (uint32_t)slot + 1U;
            return 1;
        }
    }
    return 0;
}

#endif
