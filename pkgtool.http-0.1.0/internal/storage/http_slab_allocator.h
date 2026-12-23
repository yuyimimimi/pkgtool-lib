/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http_slab_allocator.h
 * @brief Defines the shared fixed-block slab allocator.
 */
#ifndef HTTP_SLAB_ALLOCATOR_H
#define HTTP_SLAB_ALLOCATOR_H

#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define HTTP_SLAB_BLOCK_NONE UINT32_MAX
#define HTTP_SLAB_BLOCK_LIMIT (1U << 26U)

/**
 * @brief Allocates and releases fixed indexed blocks through a free list.
 */
struct http_slab_allocator {
    uint32_t *free_next;
    unsigned char *used;
    uint32_t free_head;
    uint32_t free_count;
    uint32_t block_count;
    int initialized;
};

/** @brief Reads allocated block capacity. @param this Allocator. @return Count. */
static inline uint32_t http_slab_allocator_get_block_count(
    const struct http_slab_allocator *this) {
    return this == NULL ? 0U : this->block_count;
}

/** @brief Reads free block count. @param this Allocator. @return Count. */
static inline uint32_t http_slab_allocator_get_free_count(
    const struct http_slab_allocator *this) {
    return this == NULL ? 0U : this->free_count;
}

/** @brief Reads block used state. @param this Allocator. @param index Block. @return Flag. */
static inline int http_slab_allocator_get_block_used(
    const struct http_slab_allocator *this, uint32_t index) {
    return this == NULL || index >= this->block_count
        ? 0 : this->used[index] != 0U;
}

/** @brief Initializes all blocks into the free list. */
static inline int http_slab_allocator_init(
    struct http_slab_allocator *this, uint32_t block_count) {
    uint32_t index;
    if (this == NULL || block_count == 0U ||
        block_count > HTTP_SLAB_BLOCK_LIMIT)
        return -1;
    memset(this, 0, sizeof(*this));
    this->free_next = (uint32_t *)malloc(
        (size_t)block_count * sizeof(uint32_t));
    this->used = (unsigned char *)calloc(block_count, 1U);
    if (this->free_next == NULL || this->used == NULL) {
        free(this->free_next);
        free(this->used);
        memset(this, 0, sizeof(*this));
        return -1;
    }
    for (index = 0U; index < block_count; ++index)
        this->free_next[index] = index + 1U < block_count
            ? index + 1U : HTTP_SLAB_BLOCK_NONE;
    this->free_head = 0U;
    this->free_count = block_count;
    this->block_count = block_count;
    this->initialized = 1;
    return 0;
}

/** @brief Rebuilds the free list without reallocating slab metadata. */
static inline int http_slab_allocator_format(
    struct http_slab_allocator *this) {
    uint32_t index;
    if (this == NULL || !this->initialized)
        return -1;
    memset(this->used, 0, this->block_count);
    for (index = 0U; index < this->block_count; ++index)
        this->free_next[index] = index + 1U < this->block_count
            ? index + 1U : HTTP_SLAB_BLOCK_NONE;
    this->free_head = 0U;
    this->free_count = this->block_count;
    return 0;
}

/** @brief Releases the allocator metadata. */
static inline int http_slab_allocator_release(
    struct http_slab_allocator *this) {
    if (this == NULL)
        return -1;
    free(this->free_next);
    free(this->used);
    memset(this, 0, sizeof(*this));
    this->free_head = HTTP_SLAB_BLOCK_NONE;
    return 0;
}

/** @brief Allocates one block index. @return Block index or UINT32_MAX. */
static inline uint32_t http_slab_allocator_block_allocate(
    struct http_slab_allocator *this) {
    uint32_t block;
    if (this == NULL || !this->initialized || this->free_head ==
        HTTP_SLAB_BLOCK_NONE || this->free_count == 0U) {
        errno = ENOSPC;
        return HTTP_SLAB_BLOCK_NONE;
    }
    block = this->free_head;
    this->free_head = this->free_next[block];
    this->free_next[block] = HTTP_SLAB_BLOCK_NONE;
    this->used[block] = 1U;
    --this->free_count;
    return block;
}

/** @brief Returns one allocated block to the free list. */
static inline int http_slab_allocator_block_release(
    struct http_slab_allocator *this, uint32_t block) {
    if (this == NULL || !this->initialized ||
        block >= this->block_count || this->used[block] == 0U)
        return -1;
    this->used[block] = 0U;
    this->free_next[block] = this->free_head;
    this->free_head = block;
    ++this->free_count;
    return 0;
}

#endif
