/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http2_hpack_decoder.h
 * @brief Defines one stateful RFC 7541 HPACK decoder.
 * @note The decoder owns its dynamic table and supports indexed, literal,
 *       sensitive, size-update and Huffman-coded representations.
 */
#ifndef HTTP2_HPACK_DECODER_H
#define HTTP2_HPACK_DECODER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "http2_hpack_dynamic_table.h"
#include "http2_hpack_huffman.h"
#include "http2_hpack_static_table.h"

/**
 * @brief Receives one decoded HPACK header field.
 *
 * @param context Injected callback context.
 * @param name Name bytes.
 * @param name_length Name length.
 * @param value Value bytes.
 * @param value_length Value length.
 * @param sensitive Non-zero for a Never Indexed representation.
 * @return 0 on success; -1 when the application rejects the field.
 */
typedef int (*http2_hpack_header_callback)(
    void *context, const char *name, size_t name_length,
    const char *value, size_t value_length, int sensitive);

struct http2_hpack_decoder {
    struct http2_hpack_static_table static_table;
    struct http2_hpack_dynamic_table dynamic_table;
    struct http2_hpack_huffman huffman;
    http2_hpack_header_callback header_callback;
    void *header_context;
    size_t allowed_dynamic_table_size;
    size_t max_header_list_size;
    size_t current_header_list_size;
    bool size_update_allowed;
    bool failed;
};

/**
 * @brief Initializes one HPACK decoder.
 *
 * @param this Decoder.
 * @param header_callback Required decoded-header callback.
 * @param header_context Callback context.
 * @param dynamic_table_size Initial/allowed dynamic table size.
 * @param max_header_list_size Maximum decoded header-list bytes.
 * @return 0 on success; -1 for invalid input/allocation failure.
 */
static inline int http2_hpack_decoder_init(
    struct http2_hpack_decoder *this,
    http2_hpack_header_callback header_callback, void *header_context,
    size_t dynamic_table_size, size_t max_header_list_size) {
    if (this == NULL || header_callback == NULL)
        return -1;
    memset(this, 0, sizeof(*this));
    if (http2_hpack_static_table_init(&this->static_table) != 0 ||
        http2_hpack_huffman_init(&this->huffman) != 0 ||
        http2_hpack_dynamic_table_init(
            &this->dynamic_table, dynamic_table_size) != 0) {
        (void)http2_hpack_dynamic_table_release(&this->dynamic_table);
        return -1;
    }
    this->header_callback = header_callback;
    this->header_context = header_context;
    this->allowed_dynamic_table_size = dynamic_table_size;
    this->max_header_list_size = max_header_list_size;
    this->size_update_allowed = true;
    return 0;
}

/**
 * @brief Releases one HPACK decoder and dynamic table.
 *
 * @param this Decoder.
 * @return 0 on success; -1 for invalid input.
 */
static inline int http2_hpack_decoder_release(
    struct http2_hpack_decoder *this) {
    if (this == NULL)
        return -1;
    (void)http2_hpack_huffman_release(&this->huffman);
    (void)http2_hpack_dynamic_table_release(&this->dynamic_table);
    (void)http2_hpack_static_table_release(&this->static_table);
    memset(this, 0, sizeof(*this));
    return 0;
}

/** @brief Reads dynamic entry count. @param this Decoder. @return Count. */
static inline size_t http2_hpack_decoder_get_dynamic_entry_count(
    const struct http2_hpack_decoder *this) {
    return this == NULL ? 0U :
        http2_hpack_dynamic_table_get_count(&this->dynamic_table);
}

/** @brief Reads dynamic table bytes. @param this Decoder. @return Size. */
static inline size_t http2_hpack_decoder_get_dynamic_table_size(
    const struct http2_hpack_decoder *this) {
    return this == NULL ? 0U :
        http2_hpack_dynamic_table_get_size(&this->dynamic_table);
}

/** @brief Reads decoder failure state. @param this Decoder. @return Non-zero on failure. */
static inline int http2_hpack_decoder_failed(
    const struct http2_hpack_decoder *this) {
    return this == NULL || this->failed ? 1 : 0;
}

/**
 * @brief Changes the capture object for subsequent decoded header blocks.
 *
 * @param this Decoder.
 * @param context New callback context; may be NULL when the callback permits it.
 * @return 0 on success; -1 for an invalid decoder.
 */
static inline int http2_hpack_decoder_set_header_context(
    struct http2_hpack_decoder *this, void *context) {
    if (this == NULL)
        return -1;
    this->header_context = context;
    return 0;
}

/**
 * @brief Decodes one HPACK integer representation.
 *
 * @param this Decoder.
 * @param data Header block bytes.
 * @param size Header block size.
 * @param offset Input/output byte offset.
 * @param prefix_bits Prefix bit count in 1..8.
 * @param value Output integer.
 * @return 0 on success; -1 on malformed/overflow/truncated input.
 */
static inline int http2_hpack_decoder_decode_integer(
    struct http2_hpack_decoder *this, const unsigned char *data,
    size_t size, size_t *offset, unsigned int prefix_bits,
    uint32_t *value) {
    uint32_t prefix_mask;
    uint32_t decoded;
    unsigned int shift = 0U;
    if (this == NULL || data == NULL || offset == NULL || value == NULL ||
        prefix_bits == 0U || prefix_bits > 8U || *offset >= size)
        return -1;
    prefix_mask = (1U << prefix_bits) - 1U;
    decoded = data[*offset] & prefix_mask;
    *offset += 1U;
    if (decoded < prefix_mask) {
        *value = decoded;
        return 0;
    }
    for (;;) {
        uint64_t addition;
        unsigned char byte;
        if (*offset >= size || shift >= 32U)
            return -1;
        byte = data[*offset];
        *offset += 1U;
        addition = ((uint64_t)(byte & 0x7fU)) << shift;
        if (addition > UINT32_MAX - decoded)
            return -1;
        decoded += (uint32_t)addition;
        if ((byte & 0x80U) == 0U)
            break;
        shift += 7U;
    }
    *value = decoded;
    return 0;
}

/**
 * @brief Decodes one raw or Huffman HPACK string.
 *
 * @param this Decoder.
 * @param data Header block bytes.
 * @param size Header block size.
 * @param offset Input/output byte offset.
 * @param output Newly allocated NUL-terminated bytes.
 * @param output_length Decoded byte count excluding NUL.
 * @return 0 on success; -1 on malformed input/allocation failure.
 */
static inline int http2_hpack_decoder_decode_string(
    struct http2_hpack_decoder *this, const unsigned char *data,
    size_t size, size_t *offset, char **output,
    size_t *output_length) {
    uint32_t encoded_length;
    size_t encoded_size;
    int huffman;
    unsigned char *decoded;
    size_t decoded_length = 0U;
    if (output != NULL)
        *output = NULL;
    if (output_length != NULL)
        *output_length = 0U;
    if (this == NULL || data == NULL || offset == NULL ||
        output == NULL || output_length == NULL || *offset >= size)
        return -1;
    huffman = (data[*offset] & 0x80U) != 0U;
    if (http2_hpack_decoder_decode_integer(
            this, data, size, offset, 7U, &encoded_length) != 0)
        return -1;
    encoded_size = (size_t)encoded_length;
    if (encoded_size > size - *offset || encoded_size == SIZE_MAX)
        return -1;
    if (huffman) {
        size_t capacity;
        if (encoded_size > (SIZE_MAX - 1U) / 2U)
            return -1;
        capacity = encoded_size * 2U + 1U;
        decoded = malloc(capacity);
        if (decoded == NULL ||
            http2_hpack_huffman_decode(
                &this->huffman, data + *offset, encoded_length,
                decoded, capacity, &decoded_length) != 0) {
            free(decoded);
            return -1;
        }
    } else {
        decoded_length = encoded_length;
        decoded = malloc(decoded_length + 1U);
        if (decoded == NULL)
            return -1;
        if (decoded_length != 0U)
            memcpy(decoded, data + *offset, decoded_length);
    }
    decoded[decoded_length] = '\0';
    *offset += encoded_length;
    *output = (char *)decoded;
    *output_length = decoded_length;
    return 0;
}

/**
 * @brief Resolves one HPACK table index.
 *
 * @param this Decoder.
 * @param index One-based static/dynamic address.
 * @param name Output borrowed name.
 * @param name_length Output name length.
 * @param value Output borrowed value.
 * @param value_length Output value length.
 * @return 0 on success; -1 for index zero/out of range/invalid input.
 */
static inline int http2_hpack_decoder_lookup(
    struct http2_hpack_decoder *this, uint32_t index,
    const char **name, size_t *name_length,
    const char **value, size_t *value_length) {
    if (this == NULL || index == 0U)
        return -1;
    if (index <= HTTP2_HPACK_STATIC_ENTRY_COUNT)
        return http2_hpack_static_table_get(
            &this->static_table, index, name, name_length,
            value, value_length);
    return http2_hpack_dynamic_table_get(
        &this->dynamic_table,
        index - HTTP2_HPACK_STATIC_ENTRY_COUNT,
        name, name_length, value, value_length);
}

/**
 * @brief Applies header-list bounds and invokes the decoded-header callback.
 *
 * @param this Decoder.
 * @param name Name.
 * @param name_length Name length.
 * @param value Value.
 * @param value_length Value length.
 * @param sensitive Never-indexed flag.
 * @return 0 on success; -1 on limit/callback failure.
 */
static inline int http2_hpack_decoder_emit(
    struct http2_hpack_decoder *this, const char *name,
    size_t name_length, const char *value, size_t value_length,
    int sensitive) {
    size_t field_size;
    if (this == NULL || name == NULL || value == NULL ||
        name_length > SIZE_MAX - value_length - 32U)
        return -1;
    field_size = name_length + value_length + 32U;
    if (field_size > this->max_header_list_size ||
        this->current_header_list_size >
            this->max_header_list_size - field_size)
        return -1;
    this->current_header_list_size += field_size;
    return this->header_callback(
        this->header_context, name, name_length,
        value, value_length, sensitive);
}

/**
 * @brief Decodes one complete HPACK header block.
 *
 * @param this Decoder.
 * @param data Header block bytes.
 * @param size Header block size.
 * @return 0 on success; -1 on any compression/application failure.
 *
 * @note A failure marks the decoder unusable because dynamic-table state may
 *       already have advanced. HTTP/2 must terminate the connection.
 */
static inline int http2_hpack_decoder_decode(
    struct http2_hpack_decoder *this, const unsigned char *data,
    size_t size) {
    size_t offset = 0U;
    if (this == NULL || (data == NULL && size != 0U) || this->failed)
        return -1;
    this->current_header_list_size = 0U;
    this->size_update_allowed = true;
    while (offset < size) {
        unsigned char first = data[offset];
        if ((first & 0x80U) != 0U) {
            uint32_t index;
            const char *name;
            const char *value;
            size_t name_length;
            size_t value_length;
            if (http2_hpack_decoder_decode_integer(
                    this, data, size, &offset, 7U, &index) != 0 ||
                index == 0U ||
                http2_hpack_decoder_lookup(
                    this, index, &name, &name_length,
                    &value, &value_length) != 0 ||
                http2_hpack_decoder_emit(
                    this, name, name_length, value, value_length, 0) != 0)
                goto fail;
            this->size_update_allowed = false;
        } else if ((first & 0xe0U) == 0x20U) {
            uint32_t maximum;
            if (!this->size_update_allowed ||
                http2_hpack_decoder_decode_integer(
                    this, data, size, &offset, 5U, &maximum) != 0 ||
                maximum > this->allowed_dynamic_table_size ||
                http2_hpack_dynamic_table_set_maximum_size(
                    &this->dynamic_table, maximum) != 0)
                goto fail;
        } else {
            int incremental;
            int sensitive;
            uint32_t name_index;
            const char *referenced_name = NULL;
            const char *value = NULL;
            char *literal_name = NULL;
            char *literal_value = NULL;
            size_t name_length = 0U;
            size_t value_length = 0U;
            if ((first & 0xc0U) == 0x40U) {
                incremental = 1;
                sensitive = 0;
                if (http2_hpack_decoder_decode_integer(
                        this, data, size, &offset, 6U,
                        &name_index) != 0)
                    goto fail;
            } else {
                incremental = 0;
                sensitive = (first & 0xf0U) == 0x10U;
                if (http2_hpack_decoder_decode_integer(
                        this, data, size, &offset, 4U,
                        &name_index) != 0)
                    goto fail;
            }
            if (name_index == 0U) {
                if (http2_hpack_decoder_decode_string(
                        this, data, size, &offset,
                        &literal_name, &name_length) != 0)
                    goto fail;
                referenced_name = literal_name;
            } else {
                const char *unused_value;
                size_t unused_value_length;
                if (http2_hpack_decoder_lookup(
                        this, name_index, &referenced_name, &name_length,
                        &unused_value, &unused_value_length) != 0)
                    goto fail;
            }
            if (http2_hpack_decoder_decode_string(
                    this, data, size, &offset,
                    &literal_value, &value_length) != 0) {
                free(literal_name);
                goto fail;
            }
            value = literal_value;
            if (http2_hpack_decoder_emit(
                    this, referenced_name, name_length,
                    value, value_length, sensitive) != 0 ||
                (incremental &&
                 http2_hpack_dynamic_table_add(
                     &this->dynamic_table, referenced_name, name_length,
                     value, value_length) != 0)) {
                free(literal_value);
                free(literal_name);
                goto fail;
            }
            free(literal_value);
            free(literal_name);
            this->size_update_allowed = false;
        }
    }
    return 0;

fail:
    this->failed = true;
    return -1;
}

#endif
