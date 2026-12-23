/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http_file.h
 * @brief Defines one independently allocated temporary sharded file.
 */
#ifndef HTTP_FILE_H
#define HTTP_FILE_H

#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "../internal/storage/config/http_file_cache_config.h"
#include "../internal/storage/http_file_page_table.h"
#include "../internal/storage/http_file_slab.h"
#include "../internal/storage/http_memory_slab.h"

struct http_file_pool;

/**
 * @brief One heap-owned file, its root table and active-list linkage.
 */
struct http_file {
    struct http_file_pool *owner;
    struct http_file *next;
    struct http_file_page_table *root_table;
    uint64_t size;
    size_t resident_page_count;
    int read_only;
    char name[CONFIG_PKGTOOL_HTTP_FILE_NAME_CAPACITY];
};

static inline int http_file_init(
    struct http_file *this, struct http_file_pool *pool, const char *name);
static inline int http_file_release(struct http_file *this);
static inline int http_file_read_block(
    struct http_file *this, uint64_t block_index, void *output);
static inline int http_file_write_block(
    struct http_file *this, uint64_t block_index, const void *data);
static inline int http_file_read(
    struct http_file *this, uint64_t offset, void *output,
    size_t length, size_t *read_count);
static inline int http_file_write(
    struct http_file *this, uint64_t offset, const void *data,
    size_t length, size_t *write_count);
static inline uint64_t http_file_get_allocated_size(struct http_file *this);
static inline int http_file_flush(struct http_file *this);
static inline int http_file_read_block_locked(
    struct http_file *this, uint64_t block_index, void *output);
static inline int http_file_write_block_locked(
    struct http_file *this, uint64_t block_index, const void *data,
    int update_size);
static inline int http_file_get_leaf(
    struct http_file *this, uint64_t block_index, int create,
    struct http_file_page_table **leaf, size_t *leaf_index);
static inline int http_file_page_swap_out(
    struct http_file *this, struct http_file_page_table *leaf,
    size_t entry_index);
static inline int http_file_page_swap_in(
    struct http_file *this, struct http_file_page_table *leaf,
    size_t entry_index);
static inline int http_file_swap_out_random(
    struct http_file *this, uint32_t random_value);
static inline int http_file_clear_tree(
    struct http_file *this, struct http_file_page_table *table,
    uint32_t remaining_levels);
static inline int http_file_count_allocated_blocks_locked(
    struct http_file *this, struct http_file_page_table *table,
    uint32_t remaining_levels, uint64_t *block_count);
static inline struct http_file_pool *http_file_get_owner(
    struct http_file *this);
static inline struct http_file *http_file_get_next(struct http_file *this);
static inline size_t http_file_get_resident_page_count(
    struct http_file *this);
static inline int http_file_get_read_only(struct http_file *this);
static inline int http_file_set_read_only(struct http_file *this, int value);
static inline uint64_t http_file_get_block_capacity(struct http_file *this);

/*
 * The file layout and declarations above make the pool's file-dependent
 * methods compilable. The pool header includes this file again when it is the
 * first public entry, and its guard makes the second include a no-op.
 */
#include "http_file_pool.h"

/**
 * @brief Reads the owning pool.
 *
 * @param this File object.
 * @return Owner, or NULL.
 */
static inline struct http_file_pool *http_file_get_owner(
    struct http_file *this) {
    return this == NULL ? NULL : this->owner;
}

/**
 * @brief Reads the next active file.
 *
 * @param this File object.
 * @return Next file, or NULL.
 */
static inline struct http_file *http_file_get_next(struct http_file *this) {
    return this == NULL ? NULL : this->next;
}

/**
 * @brief Reads the root page table.
 *
 * @param this File object.
 * @return Root table, or NULL.
 */
static inline struct http_file_page_table *http_file_get_root_table(
    struct http_file *this) {
    return this == NULL ? NULL : this->root_table;
}

/**
 * @brief Reads the represented file size.
 *
 * @param this File object.
 * @return Logical byte size, not the allocated slab-block footprint.
 */
static inline uint64_t http_file_get_size(struct http_file *this) {
    return this == NULL ? 0U : this->size;
}

/**
 * @brief Reads the number of resident MEMORY data pages.
 *
 * @param this File object.
 * @return Resident page count.
 */
static inline size_t http_file_get_resident_page_count(
    struct http_file *this) {
    return this == NULL ? 0U : this->resident_page_count;
}

/**
 * @brief Reads whether logical mutation is disabled.
 *
 * @param this File object.
 * @return Non-zero when the file is read-only.
 */
static inline int http_file_get_read_only(struct http_file *this) {
    return this == NULL ? 1 : this->read_only;
}

/**
 * @brief Sets logical mutation access for framework/user handoff.
 *
 * @param this File object.
 * @param value Non-zero for read-only.
 * @return 0 on success; -1 for a NULL file.
 */
static inline int http_file_set_read_only(struct http_file *this, int value) {
    if (this == NULL)
        return -1;
    this->read_only = value != 0;
    return 0;
}

/**
 * @brief Reads the flat file name.
 *
 * @param this File object.
 * @return NUL-terminated name, or an empty string.
 */
static inline const char *http_file_get_name(struct http_file *this) {
    return this == NULL ? "" : this->name;
}

/**
 * @brief Reads the page-table capacity in fixed data blocks.
 *
 * @param this File object.
 * @return Capacity in blocks, or zero for an invalid/released file.
 */
static inline uint64_t http_file_get_block_capacity(struct http_file *this) {
    struct http_file_page_table shape;
    struct http_file_pool *pool;
    if (this == NULL || this->owner == NULL)
        return 0U;
    pool = this->owner;
    return http_file_page_table_get_capacity(
        &shape, http_file_pool_get_block_size(pool),
        http_file_pool_get_max_levels(pool));
}

/**
 * @brief Resolves one data entry, evicting only when a table needs memory.
 *
 * The caller holds the pool mutex. A failed sparse creation after partial
 * intermediate-table creation is safe: the created branch remains a valid
 * zero-filled subtree and is reclaimed with the file.
 *
 * @param this File object.
 * @param block_index Data-block index.
 * @param create Non-zero to lazily create the root and missing tables.
 * @param leaf Output leaf table.
 * @param leaf_index Output entry index in the leaf table.
 * @return 0 on success; -1 with errno set.
 */
static inline int http_file_get_leaf(
    struct http_file *this, uint64_t block_index, int create,
    struct http_file_page_table **leaf, size_t *leaf_index) {
    struct http_file_pool *pool;
    struct http_memory_slab *table_slab;
    uint32_t max_levels;
    uint32_t attempts = 0U;
    int result;
    if (this == NULL || this->owner == NULL || leaf == NULL ||
        leaf_index == NULL) {
        errno = EINVAL;
        return -1;
    }
    pool = this->owner;
    table_slab = http_file_pool_get_memory_slab(pool);
    max_levels = http_file_pool_get_max_levels(pool);
    for (;;) {
        if (this->root_table == NULL) {
            struct http_file_page_table *root;
            if (!create) {
                errno = ENOENT;
                return -1;
            }
            root = http_file_pool_table_allocate_locked(pool);
            if (root != NULL) {
                this->root_table = root;
            } else {
                if (errno != ENOSPC || attempts >= max_levels)
                    return -1;
                ++attempts;
                if (http_file_pool_evict_random(pool) != 0)
                    return -1;
                continue;
            }
        }
        result = http_file_page_table_lookup(
            this->root_table, table_slab,
            http_file_pool_get_block_size(pool), max_levels,
            block_index, create, leaf, leaf_index);
        if (result == 0 || !create || errno != ENOSPC)
            return result;
        if (attempts >= max_levels)
            return -1;
        ++attempts;
        if (http_file_pool_evict_random(pool) != 0)
            return -1;
    }
}

/**
 * @brief Initializes one fresh file and publishes it in the pool list.
 *
 * @param this Fresh caller-owned file body.
 * @param pool Initialized owning pool.
 * @param name Unique flat name; slash characters are rejected.
 * @return 0 on success; -1 with errno set. Failure leaves no file published.
 */
static inline int http_file_init(
    struct http_file *this, struct http_file_pool *pool, const char *name) {
    struct http_file *current;
    size_t length;
    if (this == NULL || pool == NULL ||
        !http_file_pool_get_initialized(pool) || name == NULL ||
        name[0] == '\0' || strchr(name, '/') != NULL) {
        errno = EINVAL;
        return -1;
    }
    length = strlen(name);
    if (length >= sizeof(this->name)) {
        errno = ENAMETOOLONG;
        return -1;
    }
    memset(this, 0, sizeof(*this));
    if (http_file_pool_lock(pool) != 0)
        return -1;
    if (http_file_pool_get_file_count(pool) >=
        http_file_pool_get_max_files(pool)) {
        errno = ENOSPC;
        (void)http_file_pool_unlock(pool);
        return -1;
    }
    for (current = http_file_pool_get_file_head(pool); current != NULL;
         current = http_file_get_next(current)) {
        if (strcmp(http_file_get_name(current), name) == 0) {
            errno = EEXIST;
            (void)http_file_pool_unlock(pool);
            return -1;
        }
    }
    this->owner = pool;
    memcpy(this->name, name, length + 1U);
    this->next = http_file_pool_get_file_head(pool);
    (void)http_file_pool_set_file_head(pool, this);
    (void)http_file_pool_adjust_file_count(pool, 1, 0U);
    (void)http_file_pool_unlock(pool);
    return 0;
}

/**
 * @brief Reads one complete data block while the pool lock is held.
 *
 * A missing sparse branch or EMPTY leaf reads as a zero-filled block. FILE
 * pages are read directly from the temporary file and are not swapped in.
 *
 * The caller holds the pool mutex.
 *
 * @param this Published file.
 * @param block_index Data-block index.
 * @param output Caller buffer of at least the pool block size.
 * @return 0 on success; -1 with errno set.
 */
static inline int http_file_read_block_locked(
    struct http_file *this, uint64_t block_index, void *output) {
    struct http_file_page_table *leaf;
    struct http_file_page *page;
    struct http_file_pool *pool;
    struct http_memory_slab *memory_slab;
    struct http_file_slab *file_slab;
    size_t leaf_index;
    size_t block_size;
    int result = -1;
    if (this == NULL || this->owner == NULL || output == NULL) {
        errno = EINVAL;
        return -1;
    }
    pool = this->owner;
    block_size = http_file_pool_get_block_size(pool);
    if (block_size == 0U || block_index >= UINT64_MAX / block_size ||
        block_index >= http_file_get_block_capacity(this)) {
        errno = EFBIG;
        return -1;
    }
    memory_slab = http_file_pool_get_memory_slab(pool);
    file_slab = http_file_pool_get_file_slab(pool);
    if (http_file_get_leaf(
            this, block_index, 0, &leaf, &leaf_index) != 0) {
        if (errno == ENOENT) {
            memset(output, 0, block_size);
            return 0;
        }
        return -1;
    }
    page = http_file_page_table_get_page(leaf, leaf_index);
    if (http_file_page_get_type(page) == HTTP_FILE_PAGE_TYPE_EMPTY) {
        memset(output, 0, block_size);
        result = 0;
    } else if (http_file_page_get_type(page) ==
               HTTP_FILE_PAGE_TYPE_BLOCK) {
        if (http_file_page_get_location(page) ==
            HTTP_FILE_PAGE_LOCATION_MEMORY) {
            result = http_memory_slab_block_read(
                memory_slab, http_file_page_get_block_index(page), output);
        } else if (http_file_page_get_location(page) ==
                   HTTP_FILE_PAGE_LOCATION_FILE) {
            result = http_file_slab_block_read(
                file_slab, http_file_page_get_block_index(page), output);
        } else {
            errno = EINVAL;
        }
    } else {
        errno = EINVAL;
    }
    return result;
}

/**
 * @brief Reads one complete data block.
 *
 * @param this Published file.
 * @param block_index Data-block index.
 * @param output Caller buffer of at least the pool block size.
 * @return 0 on success; -1 with errno set.
 */
static inline int http_file_read_block(
    struct http_file *this, uint64_t block_index, void *output) {
    struct http_file_pool *pool;
    int result;
    if (this == NULL || this->owner == NULL) {
        errno = EINVAL;
        return -1;
    }
    pool = this->owner;
    if (http_file_pool_lock(pool) != 0)
        return -1;
    result = http_file_read_block_locked(this, block_index, output);
    (void)http_file_pool_unlock(pool);
    return result;
}

/**
 * @brief Reports whether one complete configured block contains only zeros.
 *
 * @param this Published file.
 * @param data Caller buffer containing one pool block.
 * @return Non-zero when every byte is zero; otherwise zero.
 */
static inline int http_file_is_zero_block(
    struct http_file *this, const void *data) {
    const unsigned char *bytes = (const unsigned char *)data;
    size_t block_size;
    size_t index;
    if (this == NULL || this->owner == NULL || data == NULL)
        return 0;
    block_size = http_file_pool_get_block_size(this->owner);
    for (index = 0U; index < block_size; ++index) {
        if (bytes[index] != 0U)
            return 0;
    }
    return 1;
}

/**
 * @brief Writes one complete data block while the pool lock is held.
 *
 * Memory is preferred. If no memory data block is available, or a memory
 * write fails, the method allocates a temporary-file block. A page-table
 * expansion may evict one random resident data page before retrying creation.
 * A zero block with no existing mapping does not create a root table, leaf
 * table or data block.
 *
 * The caller holds the pool mutex.
 *
 * @param this Published file.
 * @param block_index Data-block index.
 * @param data Caller buffer containing exactly one pool block.
 * @param update_size Non-zero to extend size to the end of this block.
 * @return 0 on success; -1 with errno set; a failed write publishes no block.
 */
static inline int http_file_write_block_locked(
    struct http_file *this, uint64_t block_index, const void *data,
    int update_size) {
    struct http_file_page_table *leaf;
    struct http_file_page *page;
    struct http_file_pool *pool;
    struct http_memory_slab *memory_slab;
    struct http_file_slab *file_slab;
    size_t leaf_index;
    size_t block_size;
    uint64_t new_size;
    uint32_t block;
    int result = -1;
    int leaf_result;
    if (this == NULL || this->owner == NULL || data == NULL) {
        errno = EINVAL;
        return -1;
    }
    if (this->read_only) {
        errno = EACCES;
        return -1;
    }
    pool = this->owner;
    block_size = http_file_pool_get_block_size(pool);
    if (block_size == 0U || block_index >= UINT64_MAX / block_size ||
        block_index >= http_file_get_block_capacity(this)) {
        errno = EFBIG;
        return -1;
    }
    new_size = (block_index + 1U) * block_size;
    memory_slab = http_file_pool_get_memory_slab(pool);
    file_slab = http_file_pool_get_file_slab(pool);
    if (http_file_is_zero_block(this, data)) {
        leaf_result = http_file_get_leaf(
            this, block_index, 0, &leaf, &leaf_index);
        if (leaf_result != 0) {
            if (errno == ENOENT) {
                if (update_size && new_size > this->size)
                    this->size = new_size;
                return 0;
            }
            return -1;
        }
        page = http_file_page_table_get_page(leaf, leaf_index);
        if (http_file_page_get_type(page) == HTTP_FILE_PAGE_TYPE_EMPTY) {
            if (update_size && new_size > this->size)
                this->size = new_size;
            return 0;
        }
        if (http_file_page_get_type(page) != HTTP_FILE_PAGE_TYPE_BLOCK) {
            errno = EINVAL;
            return -1;
        }
    } else {
        if (http_file_get_leaf(
                this, block_index, 1, &leaf, &leaf_index) != 0)
            return -1;
        page = http_file_page_table_get_page(leaf, leaf_index);
    }
    if (http_file_page_get_type(page) == HTTP_FILE_PAGE_TYPE_BLOCK) {
        block = http_file_page_get_block_index(page);
        if (http_file_page_get_location(page) ==
            HTTP_FILE_PAGE_LOCATION_MEMORY)
            result = http_memory_slab_block_write(
                memory_slab, block, data);
        else if (http_file_page_get_location(page) ==
                 HTTP_FILE_PAGE_LOCATION_FILE)
            result = http_file_slab_block_write(
                file_slab, block, data);
        else
            errno = EINVAL;
        if (result == 0 && update_size && new_size > this->size)
            this->size = new_size;
        return result;
    }
    if (http_file_page_get_type(page) != HTTP_FILE_PAGE_TYPE_EMPTY) {
        errno = EINVAL;
        return -1;
    }
    block = http_memory_slab_block_allocate(memory_slab);
    if (block != HTTP_SLAB_BLOCK_NONE) {
        if (http_memory_slab_block_write(memory_slab, block, data) == 0 &&
            http_file_page_set_target(
                page, HTTP_FILE_PAGE_TYPE_BLOCK,
                HTTP_FILE_PAGE_LOCATION_MEMORY, block) == 0) {
            ++this->resident_page_count;
            if (update_size && new_size > this->size)
                this->size = new_size;
            return 0;
        }
        (void)http_memory_slab_block_release(memory_slab, block);
    }
    block = http_file_slab_block_allocate(file_slab);
    if (block == HTTP_FILE_SLAB_BLOCK_NONE ||
        http_file_slab_block_write(file_slab, block, data) != 0 ||
        http_file_page_set_target(
            page, HTTP_FILE_PAGE_TYPE_BLOCK,
            HTTP_FILE_PAGE_LOCATION_FILE, block) != 0) {
        if (block != HTTP_FILE_SLAB_BLOCK_NONE)
            (void)http_file_slab_block_release(file_slab, block);
        return -1;
    }
    if (update_size && new_size > this->size)
        this->size = new_size;
    return 0;
}

/**
 * @brief Writes one complete data block using MEMORY then FILE placement.
 *
 * @param this Published file.
 * @param block_index Data-block index.
 * @param data Caller buffer containing exactly one pool block.
 * @return 0 on success; -1 with errno set.
 */
static inline int http_file_write_block(
    struct http_file *this, uint64_t block_index, const void *data) {
    struct http_file_pool *pool;
    int result;
    if (this == NULL || this->owner == NULL) {
        errno = EINVAL;
        return -1;
    }
    pool = this->owner;
    if (http_file_pool_lock(pool) != 0)
        return -1;
    result = http_file_write_block_locked(this, block_index, data, 1);
    (void)http_file_pool_unlock(pool);
    return result;
}

/**
 * @brief Reads ordinary bytes up to the current logical file size.
 *
 * Missing sparse blocks read as zeros. Allocation never occurs during a read.
 * The function reports 0 bytes when @p offset is at or beyond EOF and reports
 * a short final count when @p length crosses EOF.
 *
 * @param this Published file.
 * @param offset Byte offset from the beginning of the file.
 * @param output Destination buffer; may be NULL only when length is zero.
 * @param length Maximum number of bytes to read.
 * @param read_count Optional output for the actual copied byte count.
 * @return 0 on success; -1 on invalid input or storage failure. On failure
 *         @p read_count still reports the successfully copied prefix.
 */
static inline int http_file_read(
    struct http_file *this, uint64_t offset, void *output,
    size_t length, size_t *read_count) {
    struct http_file_pool *pool;
    unsigned char *scratch;
    unsigned char *destination = (unsigned char *)output;
    size_t block_size;
    size_t done = 0U;
    uint64_t available;
    size_t requested;
    int result = -1;
    if (read_count != NULL)
        *read_count = 0U;
    if (this == NULL || this->owner == NULL ||
        (output == NULL && length != 0U)) {
        errno = EINVAL;
        return -1;
    }
    if (length == 0U)
        return 0;
    pool = this->owner;
    block_size = http_file_pool_get_block_size(pool);
    if (block_size == 0U) {
        errno = EINVAL;
        return -1;
    }
    if (http_file_pool_lock(pool) != 0)
        return -1;
    if (offset >= this->size) {
        (void)http_file_pool_unlock(pool);
        return 0;
    }
    available = this->size - offset;
    requested = available < length ? (size_t)available : length;
    scratch = (unsigned char *)malloc(block_size);
    if (scratch == NULL) {
        (void)http_file_pool_unlock(pool);
        return -1;
    }
    while (done < requested) {
        uint64_t block_index = offset / block_size;
        size_t inside = (size_t)(offset % block_size);
        size_t chunk = block_size - inside;
        if (chunk > requested - done)
            chunk = requested - done;
        if (http_file_read_block_locked(
                this, block_index, scratch) != 0)
            goto finished;
        memcpy(destination + done, scratch + inside, chunk);
        done += chunk;
        offset += chunk;
    }
    result = 0;

finished:
    if (read_count != NULL)
        *read_count = done;
    free(scratch);
    (void)http_file_pool_unlock(pool);
    return result;
}

/**
 * @brief Writes ordinary bytes and extends logical size to the exact byte end.
 *
 * Existing sparse holes are read as zero before a partial first/last block is
 * modified. A block path or data block is created only when a written span
 * needs to retain non-zero data; all-zero writes into holes remain sparse.
 * The pool mutex keeps the full range transaction ordered with page eviction.
 *
 * @param this Published file.
 * @param offset Byte offset from the beginning of the file.
 * @param data Source buffer; may be NULL only when length is zero.
 * @param length Number of bytes to write.
 * @param write_count Optional output for bytes committed before success/fail.
 * @return 0 on complete success; -1 on invalid input or storage failure.
 */
static inline int http_file_write(
    struct http_file *this, uint64_t offset, const void *data,
    size_t length, size_t *write_count) {
    struct http_file_pool *pool;
    unsigned char *scratch = NULL;
    const unsigned char *source = (const unsigned char *)data;
    size_t block_size;
    size_t done = 0U;
    int result = -1;
    if (write_count != NULL)
        *write_count = 0U;
    if (this == NULL || this->owner == NULL ||
        (data == NULL && length != 0U) ||
        length > UINT64_MAX - offset) {
        errno = length > UINT64_MAX - offset ? EFBIG : EINVAL;
        return -1;
    }
    if (this->read_only) {
        errno = EACCES;
        return -1;
    }
    if (length == 0U)
        return 0;
    pool = this->owner;
    block_size = http_file_pool_get_block_size(pool);
    if (block_size == 0U) {
        errno = EINVAL;
        return -1;
    }
    if (http_file_pool_lock(pool) != 0)
        return -1;
    while (done < length) {
        uint64_t block_index = offset / block_size;
        size_t inside = (size_t)(offset % block_size);
        size_t chunk = block_size - inside;
        if (chunk > length - done)
            chunk = length - done;
        if (inside == 0U && chunk == block_size) {
            if (http_file_write_block_locked(
                    this, block_index, source + done, 0) != 0)
                goto finished;
        } else {
            if (scratch == NULL) {
                scratch = (unsigned char *)malloc(block_size);
                if (scratch == NULL)
                    goto finished;
            }
            if (http_file_read_block_locked(
                    this, block_index, scratch) != 0)
                goto finished;
            memcpy(scratch + inside, source + done, chunk);
            if (http_file_write_block_locked(
                    this, block_index, scratch, 0) != 0)
                goto finished;
        }
        done += chunk;
        offset += chunk;
        if (offset > this->size)
            this->size = offset;
    }
    result = 0;

finished:
    if (write_count != NULL)
        *write_count = done;
    free(scratch);
    (void)http_file_pool_unlock(pool);
    return result;
}

/**
 * @brief Counts table and data blocks in one page-table subtree.
 *
 * The caller holds the pool mutex. Only real TABLE and BLOCK entries count;
 * EMPTY sparse ranges have no storage footprint.
 *
 * @param this Owning file.
 * @param table Current table block.
 * @param remaining_levels Levels including the current table.
 * @param block_count Accumulated table plus data block count.
 * @return 0 on success; -1 with errno set for corrupt or invalid trees.
 */
static inline int http_file_count_allocated_blocks_locked(
    struct http_file *this, struct http_file_page_table *table,
    uint32_t remaining_levels, uint64_t *block_count) {
    struct http_file_pool *pool;
    struct http_memory_slab *memory_slab;
    size_t entries;
    size_t index;
    if (this == NULL || this->owner == NULL || table == NULL ||
        block_count == NULL || remaining_levels == 0U ||
        remaining_levels > CONFIG_PKGTOOL_HTTP_FILE_MAX_TABLE_LEVELS) {
        errno = EINVAL;
        return -1;
    }
    if (*block_count == UINT64_MAX) {
        errno = EOVERFLOW;
        return -1;
    }
    ++*block_count;
    pool = this->owner;
    memory_slab = http_file_pool_get_memory_slab(pool);
    entries = http_file_page_table_get_entry_count(
        table, http_file_pool_get_block_size(pool));
    for (index = 0U; index < entries; ++index) {
        struct http_file_page *page =
            http_file_page_table_get_page(table, index);
        uint32_t type = http_file_page_get_type(page);
        if (type == HTTP_FILE_PAGE_TYPE_TABLE) {
            unsigned char *data;
            if (remaining_levels <= 1U ||
                http_file_page_get_location(page) !=
                    HTTP_FILE_PAGE_LOCATION_MEMORY) {
                errno = EINVAL;
                return -1;
            }
            data = http_memory_slab_get_block_data(
                memory_slab, http_file_page_get_block_index(page));
            if (data == NULL ||
                http_file_count_allocated_blocks_locked(
                    this, (struct http_file_page_table *)data,
                    remaining_levels - 1U, block_count) != 0)
                return -1;
        } else if (type == HTTP_FILE_PAGE_TYPE_BLOCK) {
            if (remaining_levels != 1U ||
                (http_file_page_get_location(page) !=
                     HTTP_FILE_PAGE_LOCATION_MEMORY &&
                 http_file_page_get_location(page) !=
                     HTTP_FILE_PAGE_LOCATION_FILE)) {
                errno = EINVAL;
                return -1;
            }
            if (*block_count == UINT64_MAX) {
                errno = EOVERFLOW;
                return -1;
            }
            ++*block_count;
        } else if (type != HTTP_FILE_PAGE_TYPE_EMPTY) {
            errno = EINVAL;
            return -1;
        }
    }
    return 0;
}

/**
 * @brief Returns actual page-table plus data-block storage footprint.
 *
 * This is intentionally separate from logical file size. A sparse 32 KiB file
 * with two 8 KiB data blocks counts every allocated page-table block plus those
 * two blocks, while holes contribute zero bytes. MEMORY and FILE data blocks
 * use the same configured block size.
 *
 * @param this Published file.
 * @return Allocated bytes, or zero with errno set on invalid input/corruption.
 */
static inline uint64_t http_file_get_allocated_size(struct http_file *this) {
    struct http_file_pool *pool;
    uint64_t block_count = 0U;
    uint64_t block_size;
    uint64_t result;
    if (this == NULL || this->owner == NULL) {
        errno = EINVAL;
        return 0U;
    }
    pool = this->owner;
    block_size = (uint64_t)http_file_pool_get_block_size(pool);
    if (block_size == 0U || http_file_pool_lock(pool) != 0)
        return 0U;
    if (this->root_table != NULL &&
        http_file_count_allocated_blocks_locked(
            this, this->root_table,
            http_file_pool_get_max_levels(pool), &block_count) != 0) {
        (void)http_file_pool_unlock(pool);
        return 0U;
    }
    (void)http_file_pool_unlock(pool);
    if (block_count > UINT64_MAX / block_size) {
        errno = EOVERFLOW;
        return 0U;
    }
    result = block_count * block_size;
    return result;
}

/**
 * @brief Completes an ordering barrier for prior synchronous block writes.
 *
 * Every cache write is already a complete synchronous memcpy or pwrite. This
 * method therefore only acquires the pool lock to serialize with in-flight
 * mapping changes and performs no disk flush for the non-persistent pool.
 *
 * @param this Published file.
 * @return 0 on success; -1 for an invalid or released file.
 */
static inline int http_file_flush(struct http_file *this) {
    struct http_file_pool *pool;
    if (this == NULL || this->owner == NULL) {
        errno = EINVAL;
        return -1;
    }
    pool = this->owner;
    if (http_file_pool_lock(pool) != 0)
        return -1;
    (void)http_file_pool_unlock(pool);
    return 0;
}

/**
 * @brief Transactionally moves one MEMORY data page to the file slab.
 *
 * The caller holds the pool mutex.
 *
 * @param this Owning file.
 * @param leaf Leaf table containing the entry.
 * @param entry_index Data-entry index.
 * @return 0 on success; -1 with the original MEMORY mapping preserved.
 */
static inline int http_file_page_swap_out(
    struct http_file *this, struct http_file_page_table *leaf,
    size_t entry_index) {
    struct http_file_pool *pool;
    struct http_file_page *page;
    struct http_memory_slab *memory_slab;
    struct http_file_slab *file_slab;
    uint32_t memory_block;
    uint32_t file_block;
    unsigned char *source;
    if (this == NULL || this->owner == NULL || leaf == NULL) {
        errno = EINVAL;
        return -1;
    }
    pool = this->owner;
    memory_slab = http_file_pool_get_memory_slab(pool);
    file_slab = http_file_pool_get_file_slab(pool);
    page = http_file_page_table_get_page(leaf, entry_index);
    if (page == NULL ||
        http_file_page_get_type(page) != HTTP_FILE_PAGE_TYPE_BLOCK ||
        http_file_page_get_location(page) != HTTP_FILE_PAGE_LOCATION_MEMORY) {
        errno = EINVAL;
        return -1;
    }
    memory_block = http_file_page_get_block_index(page);
    source = http_memory_slab_get_block_data(memory_slab, memory_block);
    if (source == NULL) {
        errno = EINVAL;
        return -1;
    }
    file_block = http_file_slab_block_allocate(file_slab);
    if (file_block == HTTP_FILE_SLAB_BLOCK_NONE)
        return -1;
    if (http_file_slab_block_write(file_slab, file_block, source) != 0 ||
        http_file_page_set_target(
            page, HTTP_FILE_PAGE_TYPE_BLOCK,
            HTTP_FILE_PAGE_LOCATION_FILE, file_block) != 0) {
        (void)http_file_slab_block_release(file_slab, file_block);
        return -1;
    }
    if (http_memory_slab_block_release(memory_slab, memory_block) != 0) {
        if (http_file_page_set_target(
                page, HTTP_FILE_PAGE_TYPE_BLOCK,
                HTTP_FILE_PAGE_LOCATION_MEMORY, memory_block) == 0)
            (void)http_file_slab_block_release(file_slab, file_block);
        errno = EIO;
        return -1;
    }
    if (this->resident_page_count > 0U)
        --this->resident_page_count;
    return 0;
}

/**
 * @brief Transactionally moves one FILE data page into MEMORY.
 *
 * This operation is explicit and is never hidden inside a normal read.
 * The caller holds the pool mutex.
 *
 * @param this Owning file.
 * @param leaf Leaf table containing the entry.
 * @param entry_index Data-entry index.
 * @return 0 on success; -1 with the original FILE mapping preserved.
 */
static inline int http_file_page_swap_in(
    struct http_file *this, struct http_file_page_table *leaf,
    size_t entry_index) {
    struct http_file_pool *pool;
    struct http_file_page *page;
    struct http_memory_slab *memory_slab;
    struct http_file_slab *file_slab;
    uint32_t memory_block;
    uint32_t file_block;
    unsigned char *destination;
    if (this == NULL || this->owner == NULL || leaf == NULL) {
        errno = EINVAL;
        return -1;
    }
    pool = this->owner;
    memory_slab = http_file_pool_get_memory_slab(pool);
    file_slab = http_file_pool_get_file_slab(pool);
    page = http_file_page_table_get_page(leaf, entry_index);
    if (page == NULL ||
        http_file_page_get_type(page) != HTTP_FILE_PAGE_TYPE_BLOCK ||
        http_file_page_get_location(page) != HTTP_FILE_PAGE_LOCATION_FILE) {
        errno = EINVAL;
        return -1;
    }
    file_block = http_file_page_get_block_index(page);
    memory_block = http_memory_slab_block_allocate(memory_slab);
    if (memory_block == HTTP_SLAB_BLOCK_NONE)
        return -1;
    destination = http_memory_slab_get_block_data(memory_slab, memory_block);
    if (destination == NULL ||
        http_file_slab_block_read(file_slab, file_block, destination) != 0 ||
        http_file_page_set_target(
            page, HTTP_FILE_PAGE_TYPE_BLOCK,
            HTTP_FILE_PAGE_LOCATION_MEMORY, memory_block) != 0) {
        (void)http_memory_slab_block_release(memory_slab, memory_block);
        return -1;
    }
    if (http_file_slab_block_release(file_slab, file_block) != 0) {
        if (http_file_page_set_target(
                page, HTTP_FILE_PAGE_TYPE_BLOCK,
                HTTP_FILE_PAGE_LOCATION_FILE, file_block) == 0)
            (void)http_memory_slab_block_release(memory_slab, memory_block);
        errno = EIO;
        return -1;
    }
    ++this->resident_page_count;
    return 0;
}

/**
 * @brief Selects and swaps out one MEMORY data page by bounded DFS.
 *
 * The caller holds the pool mutex. The selection is by page ordinal in a
 * deterministic root-to-leaf traversal; no global LRU list is maintained.
 *
 * @param this File with at least one resident data page.
 * @param random_value Random value used modulo the resident page count.
 * @return 0 on success; -1 with errno set.
 */
static inline int http_file_swap_out_random(
    struct http_file *this, uint32_t random_value) {
    struct http_file_page_table
        *table_stack[CONFIG_PKGTOOL_HTTP_FILE_MAX_TABLE_LEVELS];
    size_t index_stack[CONFIG_PKGTOOL_HTTP_FILE_MAX_TABLE_LEVELS];
    struct http_file_pool *pool;
    struct http_memory_slab *memory_slab;
    struct http_file_page_table *table;
    size_t target;
    size_t seen = 0U;
    size_t index = 0U;
    size_t depth = 0U;
    uint32_t max_levels;
    if (this == NULL || this->owner == NULL ||
        this->resident_page_count == 0U) {
        errno = ENOENT;
        return -1;
    }
    pool = this->owner;
    memory_slab = http_file_pool_get_memory_slab(pool);
    max_levels = http_file_pool_get_max_levels(pool);
    target = (size_t)(random_value % this->resident_page_count);
    table = this->root_table;
    for (;;) {
        size_t entries = http_file_page_table_get_entry_count(
            table, http_file_pool_get_block_size(pool));
        if (index >= entries) {
            if (depth == 0U) {
                errno = ESTALE;
                return -1;
            }
            --depth;
            table = table_stack[depth];
            index = index_stack[depth];
            continue;
        }
        {
            struct http_file_page *page =
                http_file_page_table_get_page(table, index);
            uint32_t type = http_file_page_get_type(page);
            if (type == HTTP_FILE_PAGE_TYPE_TABLE) {
                unsigned char *data;
                if (depth + 1U >= max_levels ||
                    http_file_page_get_location(page) !=
                        HTTP_FILE_PAGE_LOCATION_MEMORY) {
                    errno = EINVAL;
                    return -1;
                }
                data = http_memory_slab_get_block_data(
                    memory_slab, http_file_page_get_block_index(page));
                if (data == NULL) {
                    errno = EINVAL;
                    return -1;
                }
                table_stack[depth] = table;
                index_stack[depth] = index + 1U;
                ++depth;
                table = (struct http_file_page_table *)data;
                index = 0U;
                continue;
            }
            if (type == HTTP_FILE_PAGE_TYPE_BLOCK) {
                if (depth + 1U != max_levels) {
                    errno = EINVAL;
                    return -1;
                }
                if (http_file_page_get_location(page) ==
                        HTTP_FILE_PAGE_LOCATION_MEMORY) {
                    if (seen == target)
                        return http_file_page_swap_out(this, table, index);
                    ++seen;
                }
            } else if (type != HTTP_FILE_PAGE_TYPE_EMPTY) {
                errno = EINVAL;
                return -1;
            }
            ++index;
        }
    }
}

/**
 * @brief Clears every data entry below one table subtree.
 *
 * The caller holds the pool mutex. A data entry is cleared only after its
 * underlying slab block was returned, so a failure leaves a retryable tree.
 *
 * @param this Owning file.
 * @param table Current table block.
 * @param remaining_levels Levels including the current table.
 * @return 0 on success; -1 with errno set.
 */
static inline int http_file_clear_tree(
    struct http_file *this, struct http_file_page_table *table,
    uint32_t remaining_levels) {
    struct http_file_pool *pool;
    struct http_memory_slab *memory_slab;
    struct http_file_slab *file_slab;
    size_t entries;
    size_t index;
    if (this == NULL || this->owner == NULL || table == NULL ||
        remaining_levels == 0U) {
        errno = EINVAL;
        return -1;
    }
    pool = this->owner;
    memory_slab = http_file_pool_get_memory_slab(pool);
    file_slab = http_file_pool_get_file_slab(pool);
    entries = http_file_page_table_get_entry_count(
        table, http_file_pool_get_block_size(pool));
    for (index = 0U; index < entries; ++index) {
        struct http_file_page *page =
            http_file_page_table_get_page(table, index);
        uint32_t type = http_file_page_get_type(page);
        if (type == HTTP_FILE_PAGE_TYPE_TABLE) {
            unsigned char *data;
            if (remaining_levels <= 1U ||
                http_file_page_get_location(page) !=
                    HTTP_FILE_PAGE_LOCATION_MEMORY) {
                errno = EINVAL;
                return -1;
            }
            data = http_memory_slab_get_block_data(
                memory_slab, http_file_page_get_block_index(page));
            if (data == NULL ||
                http_file_clear_tree(
                    this, (struct http_file_page_table *)data,
                    remaining_levels - 1U) != 0)
                return -1;
        } else if (type == HTTP_FILE_PAGE_TYPE_BLOCK) {
            uint32_t block = http_file_page_get_block_index(page);
            if (remaining_levels != 1U) {
                errno = EINVAL;
                return -1;
            }
            if (http_file_page_get_location(page) ==
                HTTP_FILE_PAGE_LOCATION_MEMORY) {
                if (http_memory_slab_block_release(
                        memory_slab, block) != 0)
                    return -1;
                if (this->resident_page_count > 0U)
                    --this->resident_page_count;
            } else if (http_file_page_get_location(page) ==
                       HTTP_FILE_PAGE_LOCATION_FILE) {
                if (http_file_slab_block_release(file_slab, block) != 0)
                    return -1;
            } else {
                errno = EINVAL;
                return -1;
            }
            (void)http_file_page_clear(page);
        } else if (type != HTTP_FILE_PAGE_TYPE_EMPTY) {
            errno = EINVAL;
            return -1;
        }
    }
    return 0;
}

/**
 * @brief Destroys one file mapping and removes it from the active list.
 *
 * Data blocks and table blocks are returned before list publication changes.
 * The independent heap body remains caller-owned and is reset on success.
 *
 * @param this Published file.
 * @return 0 on success; -1 with the file left published for a safe retry.
 */
static inline int http_file_release(struct http_file *this) {
    struct http_file_pool *pool;
    struct http_file *current;
    struct http_file *previous = NULL;
    if (this == NULL || this->owner == NULL) {
        errno = EINVAL;
        return -1;
    }
    pool = this->owner;
    if (http_file_pool_lock(pool) != 0)
        return -1;
    for (current = http_file_pool_get_file_head(pool); current != NULL;
         current = http_file_get_next(current)) {
        if (current == this)
            break;
        previous = current;
    }
    if (current == NULL) {
        errno = ENOENT;
        (void)http_file_pool_unlock(pool);
        return -1;
    }
    if (this->root_table != NULL) {
        if (http_file_clear_tree(
                this, this->root_table,
                http_file_pool_get_max_levels(pool)) != 0 ||
            http_file_page_table_release_tree(
                this->root_table, http_file_pool_get_memory_slab(pool),
                http_file_pool_get_block_size(pool),
                http_file_pool_get_max_levels(pool)) != 0) {
            (void)http_file_pool_unlock(pool);
            return -1;
        }
    }
    if (previous == NULL)
        (void)http_file_pool_set_file_head(pool, this->next);
    else
        previous->next = this->next;
    (void)http_file_pool_adjust_file_count(pool, 0, 1U);
    memset(this, 0, sizeof(*this));
    (void)http_file_pool_unlock(pool);
    return 0;
}

#endif
