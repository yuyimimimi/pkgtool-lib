/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http_file_pool.h
 * @brief Defines the temporary HTTP file pool, its slabs and active file list.
 */
#ifndef HTTP_FILE_POOL_H
#define HTTP_FILE_POOL_H

#include <errno.h>
#include <pthread.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../internal/storage/config/http_file_cache_config.h"
#include "../internal/storage/http_file_page_table.h"
#include "../internal/storage/http_file_slab.h"
#include "../internal/storage/http_memory_slab.h"

struct http_file;

/**
 * @brief Owns the shared slabs, random-eviction state and active file list.
 */
struct http_file_pool {
    pthread_mutex_t mutex;
    struct http_file *file_head;
    struct http_memory_slab memory_slab;
    struct http_file_slab file_slab;
    size_t memory_cache_size;
    size_t file_cache_size;
    size_t file_count;
    size_t block_size;
    uint64_t next_file_sequence;
    uint32_t max_levels;
    uint32_t random_state;
    int initialized;
    char directory[CONFIG_PKGTOOL_HTTP_FILE_DIRECTORY_CAPACITY];
};

/**
 * @brief Reads the configured fixed block size.
 *
 * @param this Pool object.
 * @return Block bytes, or zero for a NULL pool.
 */
static inline size_t http_file_pool_get_block_size(
    const struct http_file_pool *this) {
    return this == NULL ? 0U : this->block_size;
}

/**
 * @brief Reads the root-to-leaf page-table depth.
 *
 * @param this Pool object.
 * @return Level count, or zero for a NULL pool.
 */
static inline uint32_t http_file_pool_get_max_levels(
    const struct http_file_pool *this) {
    return this == NULL ? 0U : this->max_levels;
}

/**
 * @brief Reads the configured memory-cache byte capacity.
 *
 * @param this Pool object.
 * @return Byte capacity, or zero for a NULL pool.
 */
static inline size_t http_file_pool_get_memory_cache_size(
    const struct http_file_pool *this) {
    return this == NULL ? 0U : this->memory_cache_size;
}

/**
 * @brief Reads the configured temporary-file byte capacity.
 *
 * @param this Pool object.
 * @return Byte capacity, or zero for a NULL pool.
 */
static inline size_t http_file_pool_get_file_cache_size(
    const struct http_file_pool *this) {
    return this == NULL ? 0U : this->file_cache_size;
}

/**
 * @brief Reads the active independently allocated file count.
 *
 * @param this Pool object.
 * @return Active file count.
 */
static inline size_t http_file_pool_get_file_count(
    const struct http_file_pool *this) {
    return this == NULL ? 0U : this->file_count;
}

/**
 * @brief Adjusts the active file count after a list transaction.
 *
 * The caller holds the pool mutex. A negative adjustment below zero is
 * rejected so list and counter state cannot silently diverge.
 *
 * @param this Pool object.
 * @param increment Signed count adjustment.
 * @param decrement Magnitude of a count decrement.
 * @return 0 on success; -1 for a NULL pool or invalid decrement.
 */
static inline int http_file_pool_adjust_file_count(
    struct http_file_pool *this, int increment, size_t decrement) {
    if (this == NULL)
        return -1;
    if (increment > 0) {
        this->file_count += (size_t)increment;
        return 0;
    }
    if (increment == 0) {
        if (decrement > this->file_count)
            return -1;
        this->file_count -= decrement;
        return 0;
    }
    return -1;
}

/**
 * @brief Reads the first active file list node.
 *
 * @param this Pool object.
 * @return First file, or NULL.
 */
static inline struct http_file *http_file_pool_get_file_head(
    struct http_file_pool *this) {
    return this == NULL ? NULL : this->file_head;
}

/**
 * @brief Replaces the first active file list node.
 *
 * @param this Pool object.
 * @param file New list head; may be NULL.
 * @return 0 on success; -1 for a NULL pool.
 */
static inline int http_file_pool_set_file_head(
    struct http_file_pool *this, struct http_file *file) {
    if (this == NULL)
        return -1;
    this->file_head = file;
    return 0;
}

/**
 * @brief Reads the initialized state.
 *
 * @param this Pool object.
 * @return Non-zero when initialized.
 */
static inline int http_file_pool_get_initialized(
    const struct http_file_pool *this) {
    return this == NULL ? 0 : this->initialized;
}

/**
 * @brief Reads the maximum number of active files.
 *
 * @param this Pool object used for the object-style call.
 * @return Compile-time capacity.
 */
static inline size_t http_file_pool_get_max_files(
    const struct http_file_pool *this) {
    return this == NULL ? 0U : CONFIG_PKGTOOL_HTTP_FILE_MAX_FILES;
}

/**
 * @brief Reads the pool synchronization mutex.
 *
 * @param this Pool object.
 * @return Mutex pointer, or NULL.
 */
static inline pthread_mutex_t *http_file_pool_get_mutex(
    struct http_file_pool *this) {
    return this == NULL ? NULL : &this->mutex;
}

/**
 * @brief Reads the shared memory slab.
 *
 * @param this Pool object.
 * @return Memory slab pointer, or NULL.
 */
static inline struct http_memory_slab *http_file_pool_get_memory_slab(
    struct http_file_pool *this) {
    return this == NULL ? NULL : &this->memory_slab;
}

/**
 * @brief Reads the anonymous temporary-file slab.
 *
 * @param this Pool object.
 * @return File slab pointer, or NULL.
 */
static inline struct http_file_slab *http_file_pool_get_file_slab(
    struct http_file_pool *this) {
    return this == NULL ? NULL : &this->file_slab;
}

/**
 * @brief Reads free memory-slab block count.
 *
 * @param this Pool object.
 * @return Free block count.
 */
static inline uint32_t http_file_pool_get_memory_free_count(
    struct http_file_pool *this) {
    return this == NULL
        ? 0U : http_memory_slab_get_free_count(&this->memory_slab);
}

/**
 * @brief Reads free temporary-file block count.
 *
 * @param this Pool object.
 * @return Free block count.
 */
static inline uint32_t http_file_pool_get_file_free_count(
    struct http_file_pool *this) {
    return this == NULL
        ? 0U : http_file_slab_get_free_count(&this->file_slab);
}

/**
 * @brief Acquires the pool state mutex.
 *
 * @param this Pool object.
 * @return pthread mutex result.
 */
static inline int http_file_pool_lock(struct http_file_pool *this) {
    return this == NULL ? -1 : pthread_mutex_lock(&this->mutex);
}

/**
 * @brief Releases the pool state mutex.
 *
 * @param this Pool object.
 * @return pthread mutex result.
 */
static inline int http_file_pool_unlock(struct http_file_pool *this) {
    return this == NULL ? -1 : pthread_mutex_unlock(&this->mutex);
}

/**
 * @brief Advances and returns the pool's deterministic random state.
 *
 * The caller must hold the pool mutex.
 *
 * @param this Pool object.
 * @return Next 32-bit pseudo-random value.
 */
static inline uint32_t http_file_pool_next_random(
    struct http_file_pool *this) {
    if (this == NULL)
        return 0U;
    this->random_state = this->random_state * UINT32_C(1664525) +
        UINT32_C(1013904223);
    return this->random_state;
}

/**
 * @brief Initializes a pool with an explicit block and slab configuration.
 *
 * The two cache sizes are rounded down to complete fixed-size blocks. The
 * directory must exist and permit anonymous temporary-file creation.
 *
 * @param this Caller-owned pool body.
 * @param directory Directory used for the anonymous temporary file.
 * @param block_size Common table and data block size.
 * @param memory_cache_size Desired resident memory-cache byte capacity.
 * @param file_cache_size Desired temporary-file byte capacity.
 * @param max_levels Root-to-leaf page-table depth from 1 through 8.
 * @return 0 on success; -1 with errno set on invalid arguments or allocation
 *         failure.
 */
static inline int http_file_pool_init_config(
    struct http_file_pool *this, const char *directory, size_t block_size,
    size_t memory_cache_size, size_t file_cache_size,
    uint32_t max_levels) {
    uint32_t memory_blocks;
    uint32_t file_blocks;
    size_t memory_block_count;
    size_t file_block_count;
    size_t length;
    if (this == NULL || directory == NULL || directory[0] == '\0' ||
        block_size < 2U * sizeof(struct http_file_page) ||
        block_size % sizeof(struct http_file_page) != 0U ||
        max_levels == 0U ||
        max_levels > CONFIG_PKGTOOL_HTTP_FILE_MAX_TABLE_LEVELS) {
        errno = EINVAL;
        return -1;
    }
    length = strlen(directory);
    if (length >= sizeof(this->directory)) {
        errno = ENAMETOOLONG;
        return -1;
    }
    memory_block_count = memory_cache_size / block_size;
    file_block_count = file_cache_size / block_size;
    if (memory_block_count == 0U || file_block_count == 0U ||
        memory_block_count > HTTP_SLAB_BLOCK_LIMIT ||
        file_block_count > HTTP_FILE_SLAB_BLOCK_LIMIT ||
        block_size > (size_t)INT64_MAX / file_block_count) {
        errno = EINVAL;
        return -1;
    }
    memory_blocks = (uint32_t)memory_block_count;
    file_blocks = (uint32_t)file_block_count;
    memset(this, 0, sizeof(*this));
    if (http_memory_slab_init(
            &this->memory_slab, block_size, memory_blocks) != 0)
        return -1;
    if (http_file_slab_init(
            &this->file_slab, directory, block_size, file_blocks) != 0) {
        (void)http_memory_slab_release(&this->memory_slab);
        return -1;
    }
    if (pthread_mutex_init(&this->mutex, NULL) != 0) {
        (void)http_file_slab_release(&this->file_slab);
        (void)http_memory_slab_release(&this->memory_slab);
        return -1;
    }
    memcpy(this->directory, directory, length + 1U);
    this->memory_cache_size = memory_cache_size;
    this->file_cache_size = file_cache_size;
    this->block_size = block_size;
    this->max_levels = max_levels;
    this->random_state = UINT32_C(0x9e3779b9);
    this->initialized = 1;
    return 0;
}

/**
 * @brief Initializes a pool with the compile-time default configuration.
 *
 * @param this Caller-owned pool body.
 * @param directory Directory used for the anonymous temporary file.
 * @return 0 on success; -1 on failure.
 */
static inline int http_file_pool_init(
    struct http_file_pool *this, const char *directory) {
    return http_file_pool_init_config(
        this, directory, CONFIG_PKGTOOL_HTTP_FILE_DEFAULT_SHARD_SIZE,
        CONFIG_PKGTOOL_HTTP_FILE_DEFAULT_MEMORY_CACHE_SIZE,
        CONFIG_PKGTOOL_HTTP_FILE_DEFAULT_DISK_CACHE_SIZE,
        CONFIG_PKGTOOL_HTTP_FILE_DEFAULT_TABLE_LEVELS);
}

/**
 * @brief Replaces slab storage while no active files exist.
 *
 * The caller must hold the pool mutex.
 *
 * @param this Initialized pool.
 * @param block_size New fixed block size.
 * @param memory_cache_size New memory-cache byte target.
 * @param file_cache_size New file-cache byte target.
 * @return 0 on success; -1 without changing the old slabs on failure.
 */
static inline int http_file_pool_reconfigure_locked(
    struct http_file_pool *this, size_t block_size,
    size_t memory_cache_size, size_t file_cache_size) {
    struct http_memory_slab new_memory = { 0 };
    struct http_file_slab new_file = { 0 };
    struct http_memory_slab old_memory;
    struct http_file_slab old_file;
    uint32_t memory_blocks;
    uint32_t file_blocks;
    size_t memory_block_count;
    size_t file_block_count;
    if (this == NULL || !this->initialized || this->file_count != 0U ||
        block_size < 2U * sizeof(struct http_file_page) ||
        block_size % sizeof(struct http_file_page) != 0U) {
        errno = EINVAL;
        return -1;
    }
    memory_block_count = memory_cache_size / block_size;
    file_block_count = file_cache_size / block_size;
    if (memory_block_count == 0U || file_block_count == 0U ||
        memory_block_count > HTTP_SLAB_BLOCK_LIMIT ||
        file_block_count > HTTP_FILE_SLAB_BLOCK_LIMIT ||
        block_size > (size_t)INT64_MAX / file_block_count) {
        errno = EINVAL;
        return -1;
    }
    memory_blocks = (uint32_t)memory_block_count;
    file_blocks = (uint32_t)file_block_count;
    if (http_memory_slab_init(
            &new_memory, block_size, memory_blocks) != 0)
        return -1;
    if (http_file_slab_init(
            &new_file, this->directory, block_size, file_blocks) != 0) {
        (void)http_memory_slab_release(&new_memory);
        return -1;
    }
    old_memory = this->memory_slab;
    old_file = this->file_slab;
    this->memory_slab = new_memory;
    this->file_slab = new_file;
    this->memory_cache_size = memory_cache_size;
    this->file_cache_size = file_cache_size;
    this->block_size = block_size;
    (void)http_file_slab_release(&old_file);
    (void)http_memory_slab_release(&old_memory);
    return 0;
}

/**
 * @brief Sets the block size while no files are active.
 *
 * @param this Initialized pool.
 * @param block_size New fixed table and data block size.
 * @return 0 on success; -1 without changing the current configuration.
 */
static inline int http_file_pool_set_block_size(
    struct http_file_pool *this, size_t block_size) {
    int result;
    if (this == NULL || !this->initialized)
        return -1;
    if (http_file_pool_lock(this) != 0)
        return -1;
    result = http_file_pool_reconfigure_locked(
        this, block_size, this->memory_cache_size, this->file_cache_size);
    (void)http_file_pool_unlock(this);
    return result;
}

/**
 * @brief Sets the memory-cache capacity while no files are active.
 *
 * @param this Initialized pool.
 * @param memory_cache_size New memory-cache byte target.
 * @return 0 on success; -1 without changing the current configuration.
 */
static inline int http_file_pool_set_memory_cache_size(
    struct http_file_pool *this, size_t memory_cache_size) {
    int result;
    if (this == NULL || !this->initialized)
        return -1;
    if (http_file_pool_lock(this) != 0)
        return -1;
    result = http_file_pool_reconfigure_locked(
        this, this->block_size, memory_cache_size, this->file_cache_size);
    (void)http_file_pool_unlock(this);
    return result;
}

/**
 * @brief Sets the temporary-file capacity while no files are active.
 *
 * @param this Initialized pool.
 * @param file_cache_size New temporary-file byte target.
 * @return 0 on success; -1 without changing the current configuration.
 */
static inline int http_file_pool_set_file_cache_size(
    struct http_file_pool *this, size_t file_cache_size) {
    int result;
    if (this == NULL || !this->initialized)
        return -1;
    if (http_file_pool_lock(this) != 0)
        return -1;
    result = http_file_pool_reconfigure_locked(
        this, this->block_size, this->memory_cache_size, file_cache_size);
    (void)http_file_pool_unlock(this);
    return result;
}

/**
 * @brief Sets the page-table depth while no files are active.
 *
 * @param this Initialized pool.
 * @param max_levels Root-to-leaf table depth from 1 through 8.
 * @return 0 on success; -1 when a file exists or the value is invalid.
 */
static inline int http_file_pool_set_max_levels(
    struct http_file_pool *this, uint32_t max_levels) {
    int result = -1;
    if (this == NULL || !this->initialized ||
        max_levels == 0U ||
        max_levels > CONFIG_PKGTOOL_HTTP_FILE_MAX_TABLE_LEVELS)
        return -1;
    if (http_file_pool_lock(this) != 0)
        return -1;
    if (this->file_count == 0U) {
        this->max_levels = max_levels;
        result = 0;
    } else {
        errno = EBUSY;
    }
    (void)http_file_pool_unlock(this);
    return result;
}

/**
 * @brief Releases an empty pool and its temporary slabs.
 *
 * @param this Initialized pool with no active files and no allocated blocks.
 * @return 0 on success; -1 when the pool is still in use or storage leaked.
 */
static inline int http_file_pool_release(struct http_file_pool *this) {
    if (this == NULL || !this->initialized)
        return -1;
    if (http_file_pool_lock(this) != 0)
        return -1;
    if (this->file_count != 0U ||
        http_memory_slab_get_free_count(&this->memory_slab) !=
            http_memory_slab_get_block_count(&this->memory_slab) ||
        http_file_slab_get_free_count(&this->file_slab) !=
            http_file_slab_get_block_count(&this->file_slab)) {
        errno = EBUSY;
        (void)http_file_pool_unlock(this);
        return -1;
    }
    (void)http_file_slab_release(&this->file_slab);
    (void)http_memory_slab_release(&this->memory_slab);
    (void)http_file_pool_unlock(this);
    (void)pthread_mutex_destroy(&this->mutex);
    memset(this, 0, sizeof(*this));
    return 0;
}

/**
 * @brief Allocates and clears one root page-table block.
 *
 * The caller must hold the pool mutex.
 *
 * @param this Initialized pool.
 * @return Table block, or NULL after setting errno.
 */
static inline struct http_file_page_table *http_file_pool_table_allocate_locked(
    struct http_file_pool *this) {
    struct http_file_page_table *table;
    uint32_t block;
    unsigned char *data;
    if (this == NULL || !this->initialized) {
        errno = EINVAL;
        return NULL;
    }
    block = http_memory_slab_block_allocate(&this->memory_slab);
    if (block == HTTP_SLAB_BLOCK_NONE)
        return NULL;
    data = http_memory_slab_get_block_data(&this->memory_slab, block);
    table = (struct http_file_page_table *)data;
    if (table == NULL ||
        http_file_page_table_init(table, this->block_size) != 0) {
        (void)http_memory_slab_block_release(&this->memory_slab, block);
        errno = EINVAL;
        return NULL;
    }
    return table;
}

/**
 * @brief Requests one independently allocated file handle.
 *
 * @param this Initialized pool.
 * @param name Unique flat file name; slash characters are rejected.
 * @return Heap-owned file, or NULL with errno set.
 */
static inline struct http_file *http_file_pool_request_file(
    struct http_file_pool *this, const char *name);

/**
 * @brief Requests one file with a pool-unique generated name.
 *
 * @param this Initialized pool.
 * @return Heap-owned file, or NULL with errno set.
 */
static inline struct http_file *http_file_pool_request_file_auto(
    struct http_file_pool *this);

/**
 * @brief Destroys one file and frees its independent heap body on success.
 *
 * @param this Owning pool.
 * @param file File previously returned by http_file_pool_request_file.
 * @return 0 on success; -1 when ownership or storage cleanup fails.
 */
static inline int http_file_pool_release_file(
    struct http_file_pool *this, struct http_file *file);

/**
 * @brief Evicts one random resident data page from the active file set.
 *
 * @param this Pool object.
 * @return 0 on success; -1 with ENOSPC or storage error.
 */
static inline int http_file_pool_evict_random(struct http_file_pool *this);

/*
 * http_file.h supplies the definitions that need the complete file layout.
 * The guard makes this include pair stable from either public entry header.
 */
#include "http_file.h"

/**
 * @brief Evicts one random resident data page from the active file set.
 *
 * The caller holds the pool mutex. The search is bounded by the active file
 * count and skips files with no resident MEMORY data pages.
 *
 * @param this Pool object.
 * @return 0 when one page was moved to FILE; -1 with ENOSPC or storage error.
 */
static inline int http_file_pool_evict_random(struct http_file_pool *this) {
    size_t file_count;
    size_t attempt;
    if (this == NULL || !http_file_pool_get_initialized(this)) {
        errno = EINVAL;
        return -1;
    }
    file_count = http_file_pool_get_file_count(this);
    for (attempt = 0U; attempt < file_count; ++attempt) {
        struct http_file *file = http_file_pool_get_file_head(this);
        size_t distance =
            (size_t)http_file_pool_next_random(this) % file_count;
        while (distance > 0U && file != NULL) {
            file = http_file_get_next(file);
            --distance;
        }
        if (file != NULL &&
            http_file_get_resident_page_count(file) != 0U &&
            http_file_swap_out_random(
                file, http_file_pool_next_random(this)) == 0)
            return 0;
    }
    errno = ENOSPC;
    return -1;
}

/**
 * @brief Requests and publishes one fresh heap-owned file.
 *
 * @param this Initialized pool.
 * @param name Unique flat file name.
 * @return File pointer, or NULL with errno set.
 */
static inline struct http_file *http_file_pool_request_file(
    struct http_file_pool *this, const char *name) {
    struct http_file *file;
    if (this == NULL || name == NULL) {
        errno = EINVAL;
        return NULL;
    }
    file = (struct http_file *)malloc(sizeof(*file));
    if (file == NULL)
        return NULL;
    memset(file, 0, sizeof(*file));
    if (http_file_init(file, this, name) != 0) {
        free(file);
        return NULL;
    }
    return file;
}

/**
 * @brief Requests one file with a pool-unique generated name.
 *
 * @param this Initialized pool.
 * @return Heap-owned file, or NULL with errno set.
 */
static inline struct http_file *http_file_pool_request_file_auto(
    struct http_file_pool *this) {
    unsigned int attempt;
    if (this == NULL || !http_file_pool_get_initialized(this)) {
        errno = EINVAL;
        return NULL;
    }
    for (attempt = 0U; attempt < 16U; ++attempt) {
        char name[48];
        uint64_t sequence;
        struct http_file *file;
        if (http_file_pool_lock(this) != 0)
            return NULL;
        sequence = ++this->next_file_sequence;
        (void)http_file_pool_unlock(this);
        (void)snprintf(
            name, sizeof(name), "http-file-%016llx",
            (unsigned long long)sequence);
        file = http_file_pool_request_file(this, name);
        if (file != NULL || errno != EEXIST)
            return file;
    }
    errno = EEXIST;
    return NULL;
}

/**
 * @brief Destroys one file and frees its independent body on success.
 *
 * @param this Owning pool.
 * @param file File returned by http_file_pool_request_file.
 * @return 0 on success; -1 when ownership or storage cleanup fails.
 */
static inline int http_file_pool_release_file(
    struct http_file_pool *this, struct http_file *file) {
    int result;
    if (this == NULL || file == NULL || http_file_get_owner(file) != this) {
        errno = EINVAL;
        return -1;
    }
    result = http_file_release(file);
    if (result == 0)
        free(file);
    return result;
}

#endif
