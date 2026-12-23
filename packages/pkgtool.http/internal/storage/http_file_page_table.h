/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http_file_page_table.h
 * @brief Defines the fixed-size page-table block object and its tree operations.
 */
#ifndef HTTP_FILE_PAGE_TABLE_H
#define HTTP_FILE_PAGE_TABLE_H

#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "config/http_file_cache_config.h"
#include "http_memory_slab.h"
#include "http_file_page.h"

/**
 * @brief First page of a slab block whose remaining bytes are page entries.
 */
struct http_file_page_table {
    struct http_file_page first_page;
};

/**
 * @brief Clears one complete page-table block.
 *
 * @param this Table block; must point to at least block_size writable bytes.
 * @param block_size Configured table-block byte count.
 * @return 0 on success; -1 for invalid arguments.
 */
static inline int http_file_page_table_init(
    struct http_file_page_table *this, size_t block_size) {
    if (this == NULL || block_size < sizeof(struct http_file_page) ||
        block_size % sizeof(struct http_file_page) != 0U)
        return -1;
    memset(this, 0, block_size);
    return 0;
}

/**
 * @brief Clears one complete page-table block before its slab return.
 *
 * @param this Table block; must point to at least block_size writable bytes.
 * @param block_size Configured table-block byte count.
 * @return 0 on success; -1 for invalid arguments.
 */
static inline int http_file_page_table_release(
    struct http_file_page_table *this, size_t block_size) {
    return http_file_page_table_init(this, block_size);
}

/**
 * @brief Returns the page-entry count represented by one configured block.
 *
 * @param this Table object used for the object-style call.
 * @param block_size Configured table-block byte count.
 * @return Entry count, or zero for invalid arguments.
 */
static inline size_t http_file_page_table_get_entry_count(
    const struct http_file_page_table *this, size_t block_size) {
    return this == NULL || block_size < sizeof(struct http_file_page)
        ? 0U : block_size / sizeof(struct http_file_page);
}

/**
 * @brief Resolves one page entry by fixed-size address arithmetic.
 *
 * @param this Table block.
 * @param index Entry index known to be less than the configured entry count.
 * @return Mutable entry pointer, or NULL for a NULL table.
 */
static inline struct http_file_page *http_file_page_table_get_page(
    struct http_file_page_table *this, size_t index) {
    return this == NULL ? NULL : (struct http_file_page *)this + index;
}

/**
 * @brief Returns the represented data-block capacity for a level count.
 *
 * @param this Table object used for the object-style call.
 * @param block_size Configured table-block byte count.
 * @param max_levels Root-to-leaf page-table depth.
 * @return Capacity in fixed data blocks; UINT64_MAX on arithmetic saturation.
 */
static inline uint64_t http_file_page_table_get_capacity(
    const struct http_file_page_table *this, size_t block_size,
    uint32_t max_levels) {
    uint64_t entries = http_file_page_table_get_entry_count(this, block_size);
    uint64_t capacity = 1U;
    uint32_t level;
    if (entries == 0U || max_levels == 0U ||
        max_levels > CONFIG_PKGTOOL_HTTP_FILE_MAX_TABLE_LEVELS)
        return 0U;
    for (level = 0U; level < max_levels; ++level) {
        if (capacity > UINT64_MAX / entries)
            return UINT64_MAX;
        capacity *= entries;
    }
    return capacity;
}

/**
 * @brief Resolves one data-block leaf through the configured page-table tree.
 *
 * The table path is derived with division and modulo, never with a per-level
 * descriptor object. A missing intermediate table is created only when
 * @p create is non-zero. On ENOSPC the caller may evict a resident data page
 * and retry; partially created empty branches are valid and remain owned by
 * the root table.
 *
 * @param this Root page-table block.
 * @param table_slab Slab that owns every page-table block.
 * @param block_size Configured table and leaf block size.
 * @param max_levels Root-to-leaf page-table depth.
 * @param block_index Data-block index to resolve.
 * @param create Non-zero to create missing intermediate tables.
 * @param leaf Output pointer to the leaf table containing the data entry.
 * @param leaf_index Output index of the data entry inside @p leaf.
 * @return 0 on success; -1 with errno set on invalid input, missing path,
 *         capacity overflow, or slab exhaustion.
 */
static inline int http_file_page_table_lookup(
    struct http_file_page_table *this,
    struct http_memory_slab *table_slab, size_t block_size,
    uint32_t max_levels, uint64_t block_index, int create,
    struct http_file_page_table **leaf, size_t *leaf_index) {
    size_t indices[CONFIG_PKGTOOL_HTTP_FILE_MAX_TABLE_LEVELS];
    uint64_t remaining = block_index;
    struct http_file_page_table *table = this;
    uint32_t level;
    size_t entries;
    if (this == NULL || table_slab == NULL || leaf == NULL ||
        leaf_index == NULL ||
        http_memory_slab_get_block_size(table_slab) != block_size ||
        max_levels == 0U ||
        max_levels > CONFIG_PKGTOOL_HTTP_FILE_MAX_TABLE_LEVELS) {
        errno = EINVAL;
        return -1;
    }
    entries = http_file_page_table_get_entry_count(this, block_size);
    if (entries < 2U) {
        errno = EINVAL;
        return -1;
    }
    for (level = max_levels; level > 0U; --level) {
        indices[level - 1U] = (size_t)(remaining % entries);
        remaining /= entries;
    }
    if (remaining != 0U) {
        errno = EFBIG;
        return -1;
    }
    for (level = 0U; level < max_levels; ++level) {
        size_t index = indices[level];
        struct http_file_page *page =
            http_file_page_table_get_page(table, index);
        uint32_t type = http_file_page_get_type(page);
        if (level + 1U == max_levels) {
            *leaf = table;
            *leaf_index = index;
            return 0;
        }
        if (type == HTTP_FILE_PAGE_TYPE_EMPTY) {
            struct http_file_page_table *child;
            if (!create) {
                errno = ENOENT;
                return -1;
            }
            {
                uint32_t table_block =
                    http_memory_slab_block_allocate(table_slab);
                unsigned char *data;
                if (table_block == HTTP_SLAB_BLOCK_NONE)
                    return -1;
                data = http_memory_slab_get_block_data(
                    table_slab, table_block);
                if (data == NULL ||
                    http_file_page_table_init(
                        (struct http_file_page_table *)data,
                        block_size) != 0) {
                    (void)http_memory_slab_block_release(
                        table_slab, table_block);
                    errno = EINVAL;
                    return -1;
                }
                child = (struct http_file_page_table *)data;
                if (http_file_page_set_target(
                        page, HTTP_FILE_PAGE_TYPE_TABLE,
                        HTTP_FILE_PAGE_LOCATION_MEMORY,
                        table_block) != 0) {
                    (void)http_memory_slab_block_release(
                        table_slab, table_block);
                    errno = EINVAL;
                    return -1;
                }
            }
            if (child == NULL) {
                errno = EINVAL;
                return -1;
            }
            table = child;
        } else if (type == HTTP_FILE_PAGE_TYPE_TABLE) {
            if (http_file_page_get_location(page) !=
                HTTP_FILE_PAGE_LOCATION_MEMORY) {
                errno = EINVAL;
                return -1;
            }
            unsigned char *data = http_memory_slab_get_block_data(
                table_slab, http_file_page_get_block_index(page));
            if (data == NULL)
                return -1;
            table = (struct http_file_page_table *)data;
        } else {
            errno = EINVAL;
            return -1;
        }
    }
    return -1;
}

/**
 * @brief Recursively returns every table block after data pages are cleared.
 *
 * Child entries are cleared only after the child subtree is fully returned.
 * A failure therefore leaves the shared tree structurally valid and allows a
 * later retry instead of publishing a pointer to already-released storage.
 *
 * @param this Table block to release.
 * @param table_slab Slab that owns every page-table block.
 * @param block_size Configured table-block byte count.
 * @param max_levels Maximum tree depth used for validation.
 * @return 0 on success; -1 when a data block remains or the tree is corrupt.
 */
static inline int http_file_page_table_release_tree(
    struct http_file_page_table *this,
    struct http_memory_slab *table_slab, size_t block_size,
    uint32_t max_levels) {
    size_t entries;
    size_t index;
    uint32_t block;
    if (this == NULL || table_slab == NULL ||
        http_memory_slab_get_block_size(table_slab) != block_size ||
        max_levels == 0U ||
        max_levels > CONFIG_PKGTOOL_HTTP_FILE_MAX_TABLE_LEVELS) {
        errno = EINVAL;
        return -1;
    }
    entries = http_file_page_table_get_entry_count(this, block_size);
    for (index = 0U; index < entries; ++index) {
        struct http_file_page *page =
            http_file_page_table_get_page(this, index);
        uint32_t type = http_file_page_get_type(page);
        if (type == HTTP_FILE_PAGE_TYPE_TABLE) {
            if (http_file_page_get_location(page) !=
                HTTP_FILE_PAGE_LOCATION_MEMORY) {
                errno = EINVAL;
                return -1;
            }
            unsigned char *data = http_memory_slab_get_block_data(
                table_slab, http_file_page_get_block_index(page));
            if (data == NULL ||
                http_file_page_table_release_tree(
                    (struct http_file_page_table *)data, table_slab,
                    block_size, max_levels - 1U) != 0)
                return -1;
            (void)http_file_page_clear(page);
        } else if (type == HTTP_FILE_PAGE_TYPE_BLOCK) {
            errno = EBUSY;
            return -1;
        } else if (type != HTTP_FILE_PAGE_TYPE_EMPTY) {
            errno = EINVAL;
            return -1;
        }
    }
    if (http_memory_slab_get_block_index(
            table_slab, this, &block) != 0) {
        errno = EINVAL;
        return -1;
    }
    (void)http_file_page_table_release(this, block_size);
    return http_memory_slab_block_release(table_slab, block);
}

#endif
