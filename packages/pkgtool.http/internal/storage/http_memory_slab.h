/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http_memory_slab.h
 * @brief Defines one fixed-block contiguous memory slab backend.
 */
#ifndef HTTP_MEMORY_SLAB_H
#define HTTP_MEMORY_SLAB_H

#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "http_slab_allocator.h"

/**
 * @brief Owns contiguous block storage and the shared slab allocator.
 */
struct http_memory_slab {
    struct http_slab_allocator allocator;
    unsigned char *data;
    size_t block_size;
    int initialized;
};

/** @brief Reads fixed block size. @param this Slab. @return Bytes. */
static inline size_t http_memory_slab_get_block_size(
    const struct http_memory_slab *this) {
    return this == NULL ? 0U : this->block_size;
}

/** @brief Reads initialized flag. @param this Slab. @return Flag. */
static inline int http_memory_slab_get_initialized(
    const struct http_memory_slab *this) {
    return this == NULL ? 0 : this->initialized;
}

/** @brief Reads block count. @param this Slab. @return Count. */
static inline uint32_t http_memory_slab_get_block_count(
    const struct http_memory_slab *this) {
    return this == NULL
        ? 0U : http_slab_allocator_get_block_count(&this->allocator);
}

/** @brief Reads free block count. @param this Slab. @return Count. */
static inline uint32_t http_memory_slab_get_free_count(
    const struct http_memory_slab *this) {
    return this == NULL
        ? 0U : http_slab_allocator_get_free_count(&this->allocator);
}

/**
 * @brief Returns one allocated memory block's writable bytes.
 */
static inline unsigned char *http_memory_slab_get_block_data(
    struct http_memory_slab *this, uint32_t block) {
    if (this == NULL || !this->initialized ||
        !http_slab_allocator_get_block_used(&this->allocator, block))
        return NULL;
    return this->data + (size_t)block * this->block_size;
}

/**
 * @brief Resolves one allocated block's byte address to its slab block index.
 */
static inline int http_memory_slab_get_block_index(
    struct http_memory_slab *this, const void *block_data,
    uint32_t *block_output) {
    uintptr_t base;
    uintptr_t address;
    size_t offset;
    if (this == NULL || block_data == NULL || block_output == NULL ||
        !this->initialized)
        return -1;
    base = (uintptr_t)this->data;
    address = (uintptr_t)block_data;
    if (address < base)
        return -1;
    offset = (size_t)(address - base);
    if (offset >= (size_t)http_slab_allocator_get_block_count(
                      &this->allocator) * this->block_size ||
        offset % this->block_size != 0U)
        return -1;
    *block_output = (uint32_t)(offset / this->block_size);
    return http_slab_allocator_get_block_used(
               &this->allocator, *block_output)
        ? 0 : -1;
}

/** @brief Initializes one zeroed memory slab. */
static inline int http_memory_slab_init(
    struct http_memory_slab *this, size_t block_size,
    uint32_t block_count) {
    unsigned char *data;
    if (this == NULL || block_size == 0U || block_count == 0U ||
        block_size > SIZE_MAX / block_count)
        return -1;
    memset(this, 0, sizeof(*this));
    if (http_slab_allocator_init(&this->allocator, block_count) != 0)
        return -1;
    data = (unsigned char *)calloc(
        (size_t)block_count, block_size);
    if (data == NULL) {
        (void)http_slab_allocator_release(&this->allocator);
        return -1;
    }
    this->data = data;
    this->block_size = block_size;
    this->initialized = 1;
    return 0;
}

/** @brief Clears all data and returns every block to the free list. */
static inline int http_memory_slab_format(struct http_memory_slab *this) {
    if (this == NULL || !this->initialized)
        return -1;
    memset(
        this->data, 0,
        (size_t)http_slab_allocator_get_block_count(&this->allocator) *
            this->block_size);
    return http_slab_allocator_format(&this->allocator);
}

/** @brief Releases the memory slab and its allocator. */
static inline int http_memory_slab_release(struct http_memory_slab *this) {
    if (this == NULL)
        return -1;
    (void)http_slab_allocator_release(&this->allocator);
    free(this->data);
    memset(this, 0, sizeof(*this));
    return 0;
}

/** @brief Allocates one memory block. @return Block index or UINT32_MAX. */
static inline uint32_t http_memory_slab_block_allocate(
    struct http_memory_slab *this) {
    return this == NULL || !this->initialized
        ? HTTP_SLAB_BLOCK_NONE
        : http_slab_allocator_block_allocate(&this->allocator);
}

/** @brief Releases one memory block. */
static inline int http_memory_slab_block_release(
    struct http_memory_slab *this, uint32_t block) {
    return this == NULL
        ? -1 : http_slab_allocator_block_release(&this->allocator, block);
}

/** @brief Reads one complete memory block. */
static inline int http_memory_slab_block_read(
    struct http_memory_slab *this, uint32_t block, void *output) {
    if (this == NULL || !this->initialized || output == NULL ||
        !http_slab_allocator_get_block_used(&this->allocator, block))
        return -1;
    memcpy(output, this->data + (size_t)block * this->block_size,
           this->block_size);
    return 0;
}

/** @brief Writes one complete memory block. */
static inline int http_memory_slab_block_write(
    struct http_memory_slab *this, uint32_t block, const void *data) {
    if (this == NULL || !this->initialized || data == NULL ||
        !http_slab_allocator_get_block_used(&this->allocator, block))
        return -1;
    memcpy(this->data + (size_t)block * this->block_size, data,
           this->block_size);
    return 0;
}

#endif
