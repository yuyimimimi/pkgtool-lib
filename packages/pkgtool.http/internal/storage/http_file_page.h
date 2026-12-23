/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http_file_page.h
 * @brief Defines one packed 32-bit page-table entry.
 */
#ifndef HTTP_FILE_PAGE_H
#define HTTP_FILE_PAGE_H

#include <stdint.h>
#include <string.h>

#define HTTP_FILE_PAGE_TYPE_MASK 0x00000003U
#define HTTP_FILE_PAGE_LOCATION_MASK 0x0000000cU
#define HTTP_FILE_PAGE_BLOCK_MASK 0x3ffffff0U
#define HTTP_FILE_PAGE_BLOCK_SHIFT 4U
#define HTTP_FILE_PAGE_RESERVED_MASK 0xc0000000U

#define HTTP_FILE_PAGE_TYPE_EMPTY 0U
#define HTTP_FILE_PAGE_TYPE_TABLE 1U
#define HTTP_FILE_PAGE_TYPE_BLOCK 2U
#define HTTP_FILE_PAGE_TYPE_RESERVED 3U

#define HTTP_FILE_PAGE_LOCATION_MEMORY 0U
#define HTTP_FILE_PAGE_LOCATION_FILE 1U
#define HTTP_FILE_PAGE_LOCATION_RESERVED_2 2U
#define HTTP_FILE_PAGE_LOCATION_RESERVED_3 3U

/**
 * @brief One entry; all other content is obtained through address calculations.
 */
struct http_file_page {
    uint32_t encoded;
};

/** @brief Initializes one empty page entry. @param this Page. @return 0. */
static inline int http_file_page_init(struct http_file_page *this) {
    if (this == NULL)
        return -1;
    this->encoded = 0U;
    return 0;
}

/** @brief Releases one page entry. @param this Page. @return 0. */
static inline int http_file_page_release(struct http_file_page *this) {
    if (this == NULL)
        return -1;
    this->encoded = 0U;
    return 0;
}

/** @brief Reads encoded entry. @param this Page. @return Encoding. */
static inline uint32_t http_file_page_get_encoded(
    const struct http_file_page *this) {
    return this == NULL ? 0U : this->encoded;
}

/** @brief Sets encoded entry. @param this Page. @param value Encoding. @return 0. */
static inline int http_file_page_set_encoded(
    struct http_file_page *this, uint32_t value) {
    if (this == NULL)
        return -1;
    this->encoded = value;
    return 0;
}

/** @brief Reads target type. @param this Page. @return Type. */
static inline uint32_t http_file_page_get_type(
    const struct http_file_page *this) {
    return http_file_page_get_encoded(this) & HTTP_FILE_PAGE_TYPE_MASK;
}

/** @brief Reads target location. @param this Page. @return Location. */
static inline uint32_t http_file_page_get_location(
    const struct http_file_page *this) {
    return (http_file_page_get_encoded(this) &
            HTTP_FILE_PAGE_LOCATION_MASK) >>
        2U;
}

/** @brief Reads target slab block number. @param this Page. @return Block. */
static inline uint32_t http_file_page_get_block_index(
    const struct http_file_page *this) {
    return (http_file_page_get_encoded(this) &
            HTTP_FILE_PAGE_BLOCK_MASK) >>
        HTTP_FILE_PAGE_BLOCK_SHIFT;
}

/** @brief Encodes and commits one target. @param this Page. @param type Target type. @param location Target location. @param block_index Slab block. @return 0. */
static inline int http_file_page_set_target(
    struct http_file_page *this, uint32_t type, uint32_t location,
    uint32_t block_index) {
    uint32_t encoded;
    if (this == NULL || type > HTTP_FILE_PAGE_TYPE_RESERVED ||
        location > HTTP_FILE_PAGE_LOCATION_RESERVED_3 ||
        block_index > (HTTP_FILE_PAGE_BLOCK_MASK >>
                       HTTP_FILE_PAGE_BLOCK_SHIFT) ||
        (type == HTTP_FILE_PAGE_TYPE_TABLE &&
         location != HTTP_FILE_PAGE_LOCATION_MEMORY) ||
        (type == HTTP_FILE_PAGE_TYPE_BLOCK &&
         location != HTTP_FILE_PAGE_LOCATION_MEMORY &&
         location != HTTP_FILE_PAGE_LOCATION_FILE) ||
        (type == HTTP_FILE_PAGE_TYPE_EMPTY &&
         (location != HTTP_FILE_PAGE_LOCATION_MEMORY ||
          block_index != 0U)))
        return -1;
    encoded = (type & HTTP_FILE_PAGE_TYPE_MASK) |
        ((location << 2U) & HTTP_FILE_PAGE_LOCATION_MASK) |
        ((block_index << HTTP_FILE_PAGE_BLOCK_SHIFT) &
         HTTP_FILE_PAGE_BLOCK_MASK);
    return http_file_page_set_encoded(this, encoded);
}

/** @brief Clears one page entry. @param this Page. @return 0. */
static inline int http_file_page_clear(struct http_file_page *this) {
    return http_file_page_set_encoded(this, 0U);
}

#endif
