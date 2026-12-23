/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http2_hpack_encoder.h
 * @brief Defines one stateful RFC 7541 HPACK encoder.
 * @note The encoder owns an independent dynamic table and emits through an
 *       injected byte writer. It performs integer and Huffman encoding locally.
 */
#ifndef HTTP2_HPACK_ENCODER_H
#define HTTP2_HPACK_ENCODER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "http2_hpack_dynamic_table.h"
#include "http2_hpack_huffman.h"
#include "http2_hpack_static_table.h"

/**
 * @brief Receives encoded HPACK bytes.
 *
 * @param context Injected writer context.
 * @param data Encoded bytes.
 * @param size Byte count.
 * @return 0 on success; -1 on writer failure.
 */
typedef int (*http2_hpack_writer_callback)(
    void *context, const void *data, size_t size);

struct http2_hpack_encoder {
    struct http2_hpack_static_table static_table;
    struct http2_hpack_dynamic_table dynamic_table;
    struct http2_hpack_huffman huffman;
    http2_hpack_writer_callback writer;
    void *writer_context;
    bool failed;
};

/**
 * @brief Initializes one HPACK encoder.
 *
 * @param this Encoder.
 * @param writer Required byte writer.
 * @param writer_context Writer context.
 * @param dynamic_table_size Initial dynamic-table maximum.
 * @return 0 on success; -1 for invalid input/allocation failure.
 */
static inline int http2_hpack_encoder_init(
    struct http2_hpack_encoder *this,
    http2_hpack_writer_callback writer, void *writer_context,
    size_t dynamic_table_size) {
    if (this == NULL || writer == NULL)
        return -1;
    memset(this, 0, sizeof(*this));
    if (http2_hpack_static_table_init(&this->static_table) != 0 ||
        http2_hpack_huffman_init(&this->huffman) != 0 ||
        http2_hpack_dynamic_table_init(
            &this->dynamic_table, dynamic_table_size) != 0) {
        (void)http2_hpack_dynamic_table_release(&this->dynamic_table);
        return -1;
    }
    this->writer = writer;
    this->writer_context = writer_context;
    return 0;
}

/**
 * @brief Releases one HPACK encoder and dynamic table.
 *
 * @param this Encoder.
 * @return 0 on success; -1 for invalid input.
 */
static inline int http2_hpack_encoder_release(
    struct http2_hpack_encoder *this) {
    if (this == NULL)
        return -1;
    (void)http2_hpack_huffman_release(&this->huffman);
    (void)http2_hpack_dynamic_table_release(&this->dynamic_table);
    (void)http2_hpack_static_table_release(&this->static_table);
    memset(this, 0, sizeof(*this));
    return 0;
}

/** @brief Reads dynamic entry count. @param this Encoder. @return Count. */
static inline size_t http2_hpack_encoder_get_dynamic_entry_count(
    const struct http2_hpack_encoder *this) {
    return this == NULL ? 0U :
        http2_hpack_dynamic_table_get_count(&this->dynamic_table);
}

/** @brief Reads encoder failure state. @param this Encoder. @return Non-zero on failure. */
static inline int http2_hpack_encoder_failed(
    const struct http2_hpack_encoder *this) {
    return this == NULL || this->failed ? 1 : 0;
}

/**
 * @brief Writes one encoded byte to the injected sink.
 *
 * @param this Encoder.
 * @param byte Byte.
 * @return 0 on success; -1 on writer failure.
 */
static inline int http2_hpack_encoder_write_byte(
    struct http2_hpack_encoder *this, unsigned char byte) {
    if (this == NULL)
        return -1;
    if (this->writer(this->writer_context, &byte, 1U) != 0) {
        this->failed = true;
        return -1;
    }
    return 0;
}

/**
 * @brief Writes one prefixed HPACK integer.
 *
 * @param this Encoder.
 * @param first_prefix High representation bits.
 * @param prefix_bits Prefix bit count in 1..8.
 * @param value Non-negative integer.
 * @return 0 on success; -1 on invalid input/writer failure.
 */
static inline int http2_hpack_encoder_write_integer(
    struct http2_hpack_encoder *this, unsigned char first_prefix,
    unsigned int prefix_bits, uint32_t value) {
    uint32_t prefix_mask;
    unsigned char first;
    if (this == NULL || prefix_bits == 0U || prefix_bits > 8U)
        return -1;
    prefix_mask = (1U << prefix_bits) - 1U;
    if (value < prefix_mask) {
        first = (unsigned char)(first_prefix | value);
        return http2_hpack_encoder_write_byte(this, first);
    }
    first = (unsigned char)(first_prefix | prefix_mask);
    if (http2_hpack_encoder_write_byte(this, first) != 0)
        return -1;
    value -= prefix_mask;
    while (value >= 128U) {
        if (http2_hpack_encoder_write_byte(
                this, (unsigned char)((value & 0x7fU) | 0x80U)) != 0)
            return -1;
        value >>= 7U;
    }
    return http2_hpack_encoder_write_byte(
        this, (unsigned char)value);
}

/**
 * @brief Writes one raw or Huffman HPACK string.
 *
 * @param this Encoder.
 * @param data String bytes.
 * @param size Byte count.
 * @return 0 on success; -1 on invalid input/writer failure.
 */
static inline int http2_hpack_encoder_write_string(
    struct http2_hpack_encoder *this, const unsigned char *data,
    size_t size) {
    size_t huffman_size = 0U;
    int use_huffman;
    unsigned char *encoded = NULL;
    size_t encoded_size = 0U;
    if (this == NULL || (data == NULL && size != 0U) ||
        size > UINT32_MAX)
        return -1;
    use_huffman =
        http2_hpack_huffman_encoded_size(
            &this->huffman, data, size, &huffman_size) == 0 &&
        huffman_size < size;
    if (use_huffman) {
        encoded = malloc(huffman_size == 0U ? 1U : huffman_size);
        if (encoded == NULL ||
            http2_hpack_huffman_encode(
                &this->huffman, data, size, encoded,
                huffman_size, &encoded_size) != 0) {
            free(encoded);
            this->failed = true;
            return -1;
        }
        if (http2_hpack_encoder_write_integer(
                this, 0x80U, 7U, (uint32_t)encoded_size) != 0) {
            free(encoded);
            return -1;
        }
        if (encoded_size != 0U &&
            this->writer(
                this->writer_context, encoded, encoded_size) != 0) {
            free(encoded);
            this->failed = true;
            return -1;
        }
        free(encoded);
        return 0;
    }
    if (http2_hpack_encoder_write_integer(
            this, 0U, 7U, (uint32_t)size) != 0)
        return -1;
    if (size != 0U &&
        this->writer(this->writer_context, data, size) != 0) {
        this->failed = true;
        return -1;
    }
    return 0;
}

/**
 * @brief Finds an exact static or dynamic header pair.
 *
 * @param this Encoder.
 * @param name Name.
 * @param name_length Name length.
 * @param value Value.
 * @param value_length Value length.
 * @param index Output combined one-based index.
 * @return 1 found, 0 not found, -1 invalid input.
 */
static inline int http2_hpack_encoder_find_exact(
    struct http2_hpack_encoder *this, const char *name,
    size_t name_length, const char *value, size_t value_length,
    uint32_t *index) {
    uint32_t local_index = 0U;
    int result;
    if (this == NULL || name == NULL || value == NULL || index == NULL)
        return -1;
    *index = 0U;
    result = http2_hpack_static_table_find_exact(
        &this->static_table, name, name_length,
        value, value_length, &local_index);
    if (result != 0) {
        if (result > 0)
            *index = local_index;
        return result;
    }
    result = http2_hpack_dynamic_table_find_exact(
        &this->dynamic_table, name, name_length,
        value, value_length, &local_index);
    if (result > 0)
        *index = HTTP2_HPACK_STATIC_ENTRY_COUNT + local_index;
    return result;
}

/**
 * @brief Finds one static or dynamic name index.
 *
 * @param this Encoder.
 * @param name Name.
 * @param name_length Name length.
 * @param index Output combined one-based index.
 * @return 1 found, 0 not found, -1 invalid input.
 */
static inline int http2_hpack_encoder_find_name(
    struct http2_hpack_encoder *this, const char *name,
    size_t name_length, uint32_t *index) {
    uint32_t local_index = 0U;
    int result;
    if (this == NULL || name == NULL || index == NULL)
        return -1;
    *index = 0U;
    result = http2_hpack_static_table_find_name(
        &this->static_table, name, name_length, &local_index);
    if (result != 0) {
        if (result > 0)
            *index = local_index;
        return result;
    }
    result = http2_hpack_dynamic_table_find_name(
        &this->dynamic_table, name, name_length, &local_index);
    if (result > 0)
        *index = HTTP2_HPACK_STATIC_ENTRY_COUNT + local_index;
    return result;
}

/**
 * @brief Emits one dynamic-table-size update.
 *
 * @param this Encoder.
 * @param maximum_size New peer-advertised maximum.
 * @return 0 on success; -1 on invalid input/table/output failure.
 */
static inline int http2_hpack_encoder_write_table_size_update(
    struct http2_hpack_encoder *this, size_t maximum_size) {
    if (this == NULL ||
        http2_hpack_dynamic_table_set_maximum_size(
            &this->dynamic_table, maximum_size) != 0 ||
        maximum_size > UINT32_MAX)
        return -1;
    return http2_hpack_encoder_write_integer(
        this, 0x20U, 5U, (uint32_t)maximum_size);
}

/**
 * @brief Encodes one HPACK header field.
 *
 * @param this Encoder.
 * @param name Name.
 * @param name_length Name length.
 * @param value Value.
 * @param value_length Value length.
 * @param sensitive Non-zero selects Never Indexed.
 * @param incremental Non-zero permits insertion when sensitive is false.
 * @return 0 on success; -1 on invalid input/output/table failure.
 */
static inline int http2_hpack_encoder_encode_header(
    struct http2_hpack_encoder *this, const char *name,
    size_t name_length, const char *value, size_t value_length,
    int sensitive, int incremental) {
    uint32_t exact_index = 0U;
    uint32_t name_index = 0U;
    int result;
    unsigned char first_prefix;
    unsigned int prefix_bits;
    if (this == NULL || name == NULL || value == NULL || this->failed)
        return -1;
    if (!sensitive) {
        result = http2_hpack_encoder_find_exact(
            this, name, name_length, value, value_length, &exact_index);
        if (result < 0)
            return -1;
        if (result > 0)
            return http2_hpack_encoder_write_integer(
                this, 0x80U, 7U, exact_index);
    }
    result = http2_hpack_encoder_find_name(
        this, name, name_length, &name_index);
    if (result < 0)
        return -1;
    if (sensitive) {
        first_prefix = 0x10U;
        prefix_bits = 4U;
        incremental = 0;
    } else if (incremental) {
        first_prefix = 0x40U;
        prefix_bits = 6U;
    } else {
        first_prefix = 0x00U;
        prefix_bits = 4U;
    }
    if (http2_hpack_encoder_write_integer(
            this, first_prefix, prefix_bits, name_index) != 0)
        return -1;
    if (name_index == 0U &&
        http2_hpack_encoder_write_string(
            this, (const unsigned char *)name, name_length) != 0)
        return -1;
    if (http2_hpack_encoder_write_string(
            this, (const unsigned char *)value, value_length) != 0)
        return -1;
    if (incremental &&
        http2_hpack_dynamic_table_add(
            &this->dynamic_table, name, name_length,
            value, value_length) != 0) {
        this->failed = true;
        return -1;
    }
    return 0;
}

#endif
