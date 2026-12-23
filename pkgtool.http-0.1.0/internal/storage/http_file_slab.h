/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http_file_slab.h
 * @brief Defines one anonymous temporary-file fixed-block slab backend.
 */
#ifndef HTTP_FILE_SLAB_H
#define HTTP_FILE_SLAB_H

#include <errno.h>
#include <fcntl.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "config/http_file_cache_config.h"

#define HTTP_FILE_SLAB_BLOCK_NONE UINT32_MAX
#define HTTP_FILE_SLAB_BLOCK_LIMIT (1U << 26U)

/**
 * @brief Owns one anonymous store file and an in-memory allocation bitmap.
 */
struct http_file_slab {
    uint64_t *bitmap;
    int fd;
    uint32_t block_count;
    uint32_t bitmap_word_count;
    uint32_t free_count;
    size_t block_size;
    int initialized;
};

/** @brief Reads fixed block size. @param this Slab. @return Bytes. */
static inline size_t http_file_slab_get_block_size(
    const struct http_file_slab *this) {
    return this == NULL ? 0U : this->block_size;
}

/** @brief Reads initialized flag. @param this Slab. @return Flag. */
static inline int http_file_slab_get_initialized(
    const struct http_file_slab *this) {
    return this == NULL ? 0 : this->initialized;
}

/** @brief Reads block count. @param this Slab. @return Count. */
static inline uint32_t http_file_slab_get_block_count(
    const struct http_file_slab *this) {
    return this == NULL ? 0U : this->block_count;
}

/** @brief Reads free block count. @param this Slab. @return Count. */
static inline uint32_t http_file_slab_get_free_count(
    const struct http_file_slab *this) {
    return this == NULL ? 0U : this->free_count;
}

/** @brief Reads one bitmap allocation flag. @param this Slab. @param block Block. @return Flag. */
static inline int http_file_slab_get_block_used(
    const struct http_file_slab *this, uint32_t block) {
    return this == NULL || block >= this->block_count
        ? 0
        : (int)(((this->bitmap[block / 64U] >> (block % 64U)) &
                 UINT64_C(1)) == 0U);
}

/** @brief Initializes one anonymous zero-filled temporary file slab. */
static inline int http_file_slab_init(
    struct http_file_slab *this, const char *directory,
    size_t block_size, uint32_t block_count) {
    char path[CONFIG_PKGTOOL_HTTP_FILE_DIRECTORY_CAPACITY + 64U];
    uint64_t *bitmap;
    uint32_t bitmap_word_count;
    uint32_t index;
    int fd;
    if (this == NULL || directory == NULL || directory[0] == '\0' ||
        block_size == 0U || block_count == 0U ||
        block_size > (size_t)INT64_MAX / block_count ||
        block_count > HTTP_FILE_SLAB_BLOCK_LIMIT ||
        snprintf(
            path, sizeof(path), "%s/.pkgtool-http-slab-XXXXXX",
            directory) < 0)
        return -1;
    fd = mkstemp(path);
    if (fd < 0)
        return -1;
    (void)unlink(path);
    bitmap_word_count = (block_count + 63U) / 64U;
    bitmap = (uint64_t *)calloc(
        bitmap_word_count, sizeof(uint64_t));
    if (bitmap == NULL) {
        close(fd);
        return -1;
    }
    for (index = 0U; index < block_count; ++index)
        bitmap[index / 64U] |= UINT64_C(1) << (index % 64U);
    if (block_count % 64U != 0U)
        bitmap[bitmap_word_count - 1U] &=
            (UINT64_C(1) << (block_count % 64U)) - 1U;
    memset(this, 0, sizeof(*this));
    this->fd = fd;
    this->bitmap = bitmap;
    this->block_count = block_count;
    this->bitmap_word_count = bitmap_word_count;
    this->free_count = block_count;
    if (ftruncate(fd, (off_t)(block_size * block_count)) != 0) {
        free(bitmap);
        close(fd);
        memset(this, 0, sizeof(*this));
        this->fd = -1;
        return -1;
    }
    this->block_size = block_size;
    this->initialized = 1;
    return 0;
}

/** @brief Clears all file blocks and rebuilds the allocation bitmap. */
static inline int http_file_slab_format(struct http_file_slab *this) {
    uint32_t count;
    if (this == NULL || !this->initialized)
        return -1;
    count = this->block_count;
    if (ftruncate(this->fd, 0) != 0 ||
        ftruncate(this->fd, (off_t)(this->block_size * count)) != 0)
        return -1;
    memset(
        this->bitmap, 0,
        (size_t)this->bitmap_word_count * sizeof(uint64_t));
    {
        uint32_t index;
        for (index = 0U; index < this->block_count; ++index)
            this->bitmap[index / 64U] |=
                UINT64_C(1) << (index % 64U);
        if (this->block_count % 64U != 0U)
            this->bitmap[this->bitmap_word_count - 1U] &=
                (UINT64_C(1) << (this->block_count % 64U)) - 1U;
    }
    this->free_count = this->block_count;
    return 0;
}

/** @brief Releases the anonymous file and allocator metadata. */
static inline int http_file_slab_release(struct http_file_slab *this) {
    if (this == NULL)
        return -1;
    if (this->fd >= 0)
        (void)close(this->fd);
    free(this->bitmap);
    memset(this, 0, sizeof(*this));
    this->fd = -1;
    return 0;
}

/** @brief Allocates one file block. @return Block index or UINT32_MAX. */
static inline uint32_t http_file_slab_block_allocate(
    struct http_file_slab *this) {
    uint32_t word;
    if (this == NULL || !this->initialized || this->free_count == 0U) {
        errno = ENOSPC;
        return HTTP_FILE_SLAB_BLOCK_NONE;
    }
    for (word = 0U; word < this->bitmap_word_count; ++word) {
        uint64_t available = this->bitmap[word];
        uint32_t bit;
        if (available == 0U)
            continue;
        for (bit = 0U; bit < 64U; ++bit) {
            uint32_t block = word * 64U + bit;
            if (block >= this->block_count)
                break;
            if ((available & (UINT64_C(1) << bit)) != 0U) {
                this->bitmap[word] &= ~(UINT64_C(1) << bit);
                --this->free_count;
                return block;
            }
        }
    }
    errno = ENOSPC;
    return HTTP_FILE_SLAB_BLOCK_NONE;
}

/** @brief Releases one file block. */
static inline int http_file_slab_block_release(
    struct http_file_slab *this, uint32_t block) {
    if (this == NULL || !this->initialized ||
        block >= this->block_count ||
        !http_file_slab_get_block_used(this, block))
        return -1;
    this->bitmap[block / 64U] |= UINT64_C(1) << (block % 64U);
    ++this->free_count;
    return 0;
}

/** @brief Reads one complete file block. */
static inline int http_file_slab_block_read(
    struct http_file_slab *this, uint32_t block, void *output) {
    size_t done = 0U;
    off_t offset;
    if (this == NULL || !this->initialized || output == NULL ||
        !http_file_slab_get_block_used(this, block))
        return -1;
    offset = (off_t)((size_t)block * this->block_size);
    while (done < this->block_size) {
        ssize_t result = pread(
            this->fd, (unsigned char *)output + done,
            this->block_size - done, offset + (off_t)done);
        if (result < 0) {
            if (errno == EINTR)
                continue;
            return -1;
        }
        if (result == 0) {
            errno = EIO;
            return -1;
        }
        done += (size_t)result;
    }
    return 0;
}

/** @brief Writes one complete file block. */
static inline int http_file_slab_block_write(
    struct http_file_slab *this, uint32_t block, const void *data) {
    size_t done = 0U;
    off_t offset;
    if (this == NULL || !this->initialized || data == NULL ||
        !http_file_slab_get_block_used(this, block))
        return -1;
    offset = (off_t)((size_t)block * this->block_size);
    while (done < this->block_size) {
        ssize_t result = pwrite(
            this->fd, (const unsigned char *)data + done,
            this->block_size - done, offset + (off_t)done);
        if (result < 0) {
            if (errno == EINTR)
                continue;
            return -1;
        }
        if (result == 0) {
            errno = EIO;
            return -1;
        }
        done += (size_t)result;
    }
    return 0;
}

#endif
