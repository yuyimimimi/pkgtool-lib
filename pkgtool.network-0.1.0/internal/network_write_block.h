/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file network_write_block.h
 * @brief Defines one owned nonblocking TCP write-queue block.
 * @note A connection owns a linked sequence of these blocks until fully written.
 */
#ifndef NETWORK_WRITE_BLOCK_H
#define NETWORK_WRITE_BLOCK_H

#include <stdlib.h>
#include <string.h>

struct network_write_block {
    struct network_write_block *next;
    unsigned char *data;
    size_t size;
    size_t offset;
};

/**
 * @brief Initializes one write block by copying caller bytes.
 *
 * @param this Caller-owned block storage; must not be NULL.
 * @param data Source bytes; must not be NULL when size is non-zero.
 * @param size Source byte count; must be greater than zero.
 * @return 0 on success; -1 for invalid input or allocation failure.
 */
static inline int network_write_block_init(struct network_write_block *this,
                                           const void *data, size_t size) {
    if (this == NULL || data == NULL || size == 0U)
        return -1;
    memset(this, 0, sizeof(*this));
    this->data = (unsigned char *)malloc(size);
    if (this->data == NULL)
        return -1;
    memcpy(this->data, data, size);
    this->size = size;
    return 0;
}

/**
 * @brief Releases bytes owned by one write block.
 *
 * @param this Block; must not be NULL.
 * @return 0 on success; -1 for invalid input.
 *
 * @note The caller still owns and frees the block body.
 */
static inline int network_write_block_release(struct network_write_block *this) {
    if (this == NULL)
        return -1;
    free(this->data);
    memset(this, 0, sizeof(*this));
    return 0;
}

/**
 * @brief Reads the next queued write block.
 *
 * @param this Block; must not be NULL.
 * @return Next block or NULL.
 */
static inline struct network_write_block *network_write_block_get_next(
    const struct network_write_block *this) {
    return this == NULL ? NULL : this->next;
}

/**
 * @brief Sets the next queued write block.
 *
 * @param this Block; must not be NULL.
 * @param next Next block or NULL.
 * @return 0 on success; -1 for invalid input.
 */
static inline int network_write_block_set_next(
    struct network_write_block *this, struct network_write_block *next) {
    if (this == NULL)
        return -1;
    this->next = next;
    return 0;
}

/**
 * @brief Reads queued block bytes.
 *
 * @param this Block; must not be NULL.
 * @return Borrowed byte pointer or NULL.
 */
static inline const unsigned char *network_write_block_get_data(
    const struct network_write_block *this) {
    return this == NULL ? NULL : this->data;
}

/**
 * @brief Reads total queued block bytes.
 *
 * @param this Block; must not be NULL.
 * @return Byte count.
 */
static inline size_t network_write_block_get_size(
    const struct network_write_block *this) {
    return this == NULL ? 0U : this->size;
}

/**
 * @brief Reads the written-offset field.
 *
 * @param this Block; must not be NULL.
 * @return Already written byte count.
 */
static inline size_t network_write_block_get_offset(
    const struct network_write_block *this) {
    return this == NULL ? 0U : this->offset;
}

/**
 * @brief Advances the written-offset field.
 *
 * @param this Block; must not be NULL.
 * @param offset New written byte count.
 * @return 0 on success; -1 for invalid input.
 */
static inline int network_write_block_set_offset(
    struct network_write_block *this, size_t offset) {
    if (this == NULL || offset > this->size)
        return -1;
    this->offset = offset;
    return 0;
}

#endif
