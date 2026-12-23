/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file pkgtool_http_argument.h
 * @brief Defines one framework-owned read-only handler argument.
 * @note This type is intentionally only two 64-bit words so the handler ABI is
 *       stable across 32-bit and 64-bit targets.
 *
 * Scalar encoding:
 *
 * | Declared type | data |
 * |---|---|
 * | char / signed integers | int64_t bit representation |
 * | unsigned integers / bool | uint64_t value |
 * | float | IEEE-754 float32 bits in the low 32 bits |
 * | double | IEEE-754 double64 bits |
 *
 * For scalars, length is a presence marker: 1 present, 0 missing.
 *
 * For arrays, char[] and char*, data is a framework-owned address. length is
 * the element count or the number of bytes before NUL.
 *
 * For http_file, data is a framework-owned read-only `struct http_file *` and
 * length is the file logical size in bytes.
 *
 * For cookie, data is a framework-owned `struct http_cookie *` and length is
 * the number of parsed key/value pairs.
 */
#ifndef PKGTOOL_HTTP_ARGUMENT_H
#define PKGTOOL_HTTP_ARGUMENT_H

#include <stdint.h>
#include <string.h>

/**
 * @brief One ordered, read-only request argument.
 */
struct pkgtool_http_argument {
    /**
     * @brief Scalar value bits or framework-owned buffer address.
     *
     * Convert through uintptr_t only for pointer-backed types. For scalar
     * signed and floating values, use memcpy from this member to avoid strict
     * aliasing and preserve the bit representation.
     */
    uint64_t data;

    /**
     * @brief Scalar presence marker or array/string element count.
     *
     * - scalar present: 1
     * - optional scalar missing: 0
     * - numeric array: element count
     * - char[] / char*: byte count excluding NUL
     */
    uint64_t length;
};

/** @brief Reads scalar bits or buffer address. @param this Argument. @return Data. */
static inline uint64_t pkgtool_http_argument_get_data(
    const struct pkgtool_http_argument *this) {
    return this->data;
}
/** @brief Sets scalar bits or buffer address. @param this Argument. @param value Data. @return 0. */
static inline int pkgtool_http_argument_set_data(
    struct pkgtool_http_argument *this, uint64_t value) {
    this->data = value;
    return 0;
}
/** @brief Reads the presence/count marker. @param this Argument. @return Length. */
static inline uint64_t pkgtool_http_argument_get_length(
    const struct pkgtool_http_argument *this) {
    return this->length;
}
/** @brief Sets the presence/count marker. @param this Argument. @param value Length. @return 0. */
static inline int pkgtool_http_argument_set_length(
    struct pkgtool_http_argument *this, uint64_t value) {
    this->length = value;
    return 0;
}
/** @brief Initializes an empty argument. @param this Argument. @return 0. */
static inline int pkgtool_http_argument_init(
    struct pkgtool_http_argument *this) {
    if (this == NULL)
        return -1;
    memset(this, 0, sizeof(*this));
    return 0;
}
/** @brief Releases one borrowed argument. @param this Argument. @return 0. */
static inline int pkgtool_http_argument_release(
    struct pkgtool_http_argument *this) {
    if (this == NULL)
        return -1;
    memset(this, 0, sizeof(*this));
    return 0;
}


#endif
