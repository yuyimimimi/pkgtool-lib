/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http2_hpack_huffman.h
 * @brief Defines one self-owned RFC 7541 HPACK Huffman codec.
 * @note Code table values are taken from RFC 7541 Appendix B, IETF Trust,
 *       Simplified BSD License. No external compression library is used.
 *
 * Copyright (c) 2015 IETF Trust and the persons identified as the document
 * authors. All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 * 1. Redistributions of source code must retain the above copyright notice,
 *    this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright notice,
 *    this list of conditions and the following disclaimer in the documentation
 *    and/or other materials provided with the distribution.
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 * AND ANY EXPRESS OR IMPLIED WARRANTIES ARE DISCLAIMED. IN NO EVENT SHALL THE
 * COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT,
 * INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH
 * DAMAGE.
 */
#ifndef HTTP2_HPACK_HUFFMAN_H
#define HTTP2_HPACK_HUFFMAN_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

struct http2_hpack_huffman {
    uint8_t reserved;
};

static const uint32_t http2_hpack_huffman_codes[257] = {
    0x1ff8U, 0x7fffd8U, 0xfffffe2U, 0xfffffe3U, 0xfffffe4U,
    0xfffffe5U, 0xfffffe6U, 0xfffffe7U, 0xfffffe8U, 0xffffeaU,
    0x3ffffffcU, 0xfffffe9U, 0xfffffeaU, 0x3ffffffdU, 0xfffffebU,
    0xfffffecU, 0xfffffedU, 0xfffffeeU, 0xfffffefU, 0xffffff0U,
    0xffffff1U, 0xffffff2U, 0x3ffffffeU, 0xffffff3U, 0xffffff4U,
    0xffffff5U, 0xffffff6U, 0xffffff7U, 0xffffff8U, 0xffffff9U,
    0xffffffaU, 0xffffffbU, 0x14U, 0x3f8U, 0x3f9U, 0xffaU,
    0x1ff9U, 0x15U, 0xf8U, 0x7faU, 0x3faU, 0x3fbU, 0xf9U,
    0x7fbU, 0xfaU, 0x16U, 0x17U, 0x18U, 0x0U, 0x1U, 0x2U,
    0x19U, 0x1aU, 0x1bU, 0x1cU, 0x1dU, 0x1eU, 0x1fU, 0x5cU,
    0xfbU, 0x7ffcU, 0x20U, 0xffbU, 0x3fcU, 0x1ffaU, 0x21U,
    0x5dU, 0x5eU, 0x5fU, 0x60U, 0x61U, 0x62U, 0x63U, 0x64U,
    0x65U, 0x66U, 0x67U, 0x68U, 0x69U, 0x6aU, 0x6bU, 0x6cU,
    0x6dU, 0x6eU, 0x6fU, 0x70U, 0x71U, 0x72U, 0xfcU, 0x73U,
    0xfdU, 0x1ffbU, 0x7fff0U, 0x1ffcU, 0x3ffcU, 0x22U, 0x7ffdU,
    0x3U, 0x23U, 0x4U, 0x24U, 0x5U, 0x25U, 0x26U, 0x27U,
    0x6U, 0x74U, 0x75U, 0x28U, 0x29U, 0x2aU, 0x7U, 0x2bU,
    0x76U, 0x2cU, 0x8U, 0x9U, 0x2dU, 0x77U, 0x78U, 0x79U,
    0x7aU, 0x7bU, 0x7ffeU, 0x7fcU, 0x3ffdU, 0x1ffdU, 0xffffffcU,
    0xfffe6U, 0x3fffd2U, 0xfffe7U, 0xfffe8U, 0x3fffd3U,
    0x3fffd4U, 0x3fffd5U, 0x7fffd9U, 0x3fffd6U, 0x7fffdaU,
    0x7fffdbU, 0x7fffdcU, 0x7fffddU, 0x7fffdeU, 0xffffebU,
    0x7fffdfU, 0xffffecU, 0xffffedU, 0x3fffd7U, 0x7fffe0U,
    0xffffeeU, 0x7fffe1U, 0x7fffe2U, 0x7fffe3U, 0x7fffe4U,
    0x1fffdcU, 0x3fffd8U, 0x7fffe5U, 0x3fffd9U, 0x7fffe6U,
    0x7fffe7U, 0xffffefU, 0x3fffdaU, 0x1fffddU, 0xfffe9U,
    0x3fffdbU, 0x3fffdcU, 0x7fffe8U, 0x7fffe9U, 0x1fffdeU,
    0x7fffeaU, 0x3fffddU, 0x3fffdeU, 0xfffff0U, 0x1fffdfU,
    0x3fffdfU, 0x7fffebU, 0x7fffecU, 0x1fffe0U, 0x1fffe1U,
    0x3fffe0U, 0x1fffe2U, 0x7fffedU, 0x3fffe1U, 0x7fffeeU,
    0x7fffefU, 0xfffeaU, 0x3fffe2U, 0x3fffe3U, 0x3fffe4U,
    0x7ffff0U, 0x3fffe5U, 0x3fffe6U, 0x7ffff1U, 0x3ffffe0U,
    0x3ffffe1U, 0xfffebU, 0x7fff1U, 0x3fffe7U, 0x7ffff2U,
    0x3fffe8U, 0x1ffffecU, 0x3ffffe2U, 0x3ffffe3U, 0x3ffffe4U,
    0x7ffffdeU, 0x7ffffdfU, 0x3ffffe5U, 0xfffff1U, 0x1ffffedU,
    0x7fff2U, 0x1fffe3U, 0x3ffffe6U, 0x7ffffe0U, 0x7ffffe1U,
    0x3ffffe7U, 0x7ffffe2U, 0xfffff2U, 0x1fffe4U, 0x1fffe5U,
    0x3ffffe8U, 0x3ffffe9U, 0xffffffdU, 0x7ffffe3U, 0x7ffffe4U,
    0x7ffffe5U, 0xfffecU, 0xfffff3U, 0xfffedU, 0x1fffe6U,
    0x3fffe9U, 0x1fffe7U, 0x1fffe8U, 0x7ffff3U, 0x3fffeaU,
    0x3fffebU, 0x1ffffeeU, 0x1ffffefU, 0xfffff4U, 0xfffff5U,
    0x3ffffeaU, 0x7ffff4U, 0x3ffffebU, 0x7ffffe6U, 0x3ffffecU,
    0x3ffffedU, 0x7ffffe7U, 0x7ffffe8U, 0x7ffffe9U, 0x7ffffeaU,
    0x7ffffebU, 0xffffffeU, 0x7ffffecU, 0x7ffffedU, 0x7ffffeeU,
    0x7ffffefU, 0x7fffff0U, 0x3ffffeeU, 0x3fffffffU
};

static const uint8_t http2_hpack_huffman_lengths[257] = {
    13U, 23U, 28U, 28U, 28U, 28U, 28U, 28U, 28U, 24U, 30U,
    28U, 28U, 30U, 28U, 28U, 28U, 28U, 28U, 28U, 28U, 28U,
    30U, 28U, 28U, 28U, 28U, 28U, 28U, 28U, 28U, 28U, 6U,
    10U, 10U, 12U, 13U, 6U, 8U, 11U, 10U, 10U, 8U, 11U,
    8U, 6U, 6U, 6U, 5U, 5U, 5U, 6U, 6U, 6U, 6U, 6U,
    6U, 6U, 7U, 8U, 15U, 6U, 12U, 10U, 13U, 6U, 7U,
    7U, 7U, 7U, 7U, 7U, 7U, 7U, 7U, 7U, 7U, 7U, 7U,
    7U, 7U, 7U, 7U, 7U, 7U, 7U, 7U, 7U, 8U, 7U, 8U,
    13U, 19U, 13U, 14U, 6U, 15U, 5U, 6U, 5U, 6U, 5U,
    6U, 6U, 6U, 5U, 7U, 7U, 6U, 6U, 6U, 5U, 6U, 7U,
    6U, 5U, 5U, 6U, 7U, 7U, 7U, 7U, 7U, 15U, 11U,
    14U, 13U, 28U, 20U, 22U, 20U, 20U, 22U, 22U, 22U,
    23U, 22U, 23U, 23U, 23U, 23U, 23U, 24U, 23U, 24U,
    24U, 22U, 23U, 24U, 23U, 23U, 23U, 23U, 21U, 22U,
    23U, 22U, 23U, 23U, 24U, 22U, 21U, 20U, 22U, 22U,
    23U, 23U, 21U, 23U, 22U, 22U, 24U, 21U, 22U, 23U,
    23U, 21U, 21U, 22U, 21U, 23U, 22U, 23U, 23U, 20U,
    22U, 22U, 22U, 23U, 22U, 22U, 23U, 26U, 26U, 20U,
    19U, 22U, 23U, 22U, 25U, 26U, 26U, 26U, 27U, 27U,
    26U, 24U, 25U, 19U, 21U, 26U, 27U, 27U, 26U, 27U,
    24U, 21U, 21U, 26U, 26U, 28U, 27U, 27U, 27U, 20U,
    24U, 20U, 21U, 22U, 21U, 21U, 23U, 22U, 22U, 25U,
    25U, 24U, 24U, 26U, 23U, 26U, 27U, 26U, 26U, 27U,
    27U, 27U, 27U, 27U, 28U, 27U, 27U, 27U, 27U, 27U,
    26U, 30U
};

_Static_assert(
    sizeof(http2_hpack_huffman_codes) /
        sizeof(http2_hpack_huffman_codes[0]) == 257U,
    "HPACK Huffman code table must contain 257 symbols");
_Static_assert(
    sizeof(http2_hpack_huffman_lengths) /
        sizeof(http2_hpack_huffman_lengths[0]) == 257U,
    "HPACK Huffman length table must contain 257 symbols");

/**
 * @brief Initializes one stateless Huffman codec.
 *
 * @param this Codec object.
 * @return 0 on success; -1 for invalid input.
 */
static inline int http2_hpack_huffman_init(
    struct http2_hpack_huffman *this) {
    if (this == NULL)
        return -1;
    this->reserved = 0U;
    return 0;
}

/**
 * @brief Releases one stateless Huffman codec.
 *
 * @param this Codec object.
 * @return 0 on success; -1 for invalid input.
 */
static inline int http2_hpack_huffman_release(
    struct http2_hpack_huffman *this) {
    if (this == NULL)
        return -1;
    this->reserved = 0U;
    return 0;
}

/**
 * @brief Decodes one RFC 7541 Huffman string.
 *
 * @param this Codec object.
 * @param input Encoded bytes.
 * @param input_size Encoded byte count.
 * @param output Decoded destination.
 * @param capacity Destination capacity.
 * @param output_size Decoded byte count.
 * @return 0 on success; -1 for invalid input, EOS, padding or capacity.
 */
static inline int http2_hpack_huffman_decode(
    const struct http2_hpack_huffman *this, const unsigned char *input,
    size_t input_size, unsigned char *output, size_t capacity,
    size_t *output_size) {
    uint32_t code = 0U;
    unsigned int bit_count = 0U;
    size_t input_offset;
    size_t output_length = 0U;
    if (output_size != NULL)
        *output_size = 0U;
    if (this == NULL || (input == NULL && input_size != 0U) ||
        (output == NULL && capacity != 0U) ||
        output_size == NULL)
        return -1;
    for (input_offset = 0U; input_offset < input_size; ++input_offset) {
        unsigned int bit;
        for (bit = 8U; bit != 0U; --bit) {
            unsigned int symbol;
            int found = 0;
            code = (code << 1) | ((input[input_offset] >> (bit - 1U)) & 1U);
            bit_count += 1U;
            for (symbol = 0U; symbol < 257U; ++symbol) {
                if (http2_hpack_huffman_lengths[symbol] == bit_count &&
                    http2_hpack_huffman_codes[symbol] == code) {
                    if (symbol == 256U)
                        return -1;
                    if (output_length >= capacity)
                        return -1;
                    output[output_length++] = (unsigned char)symbol;
                    code = 0U;
                    bit_count = 0U;
                    found = 1;
                    break;
                }
            }
            if (!found && bit_count > 30U)
                return -1;
        }
    }
    if (bit_count > 7U)
        return -1;
    if (bit_count != 0U &&
        code != ((1U << bit_count) - 1U))
        return -1;
    *output_size = output_length;
    return 0;
}

/**
 * @brief Calculates the encoded size of one byte string.
 *
 * @param this Codec object.
 * @param input Input bytes.
 * @param input_size Input length.
 * @param encoded_size Output encoded byte count.
 * @return 0 on success; -1 for invalid input/overflow.
 */
static inline int http2_hpack_huffman_encoded_size(
    const struct http2_hpack_huffman *this, const unsigned char *input,
    size_t input_size, size_t *encoded_size) {
    size_t bits = 0U;
    size_t index;
    if (encoded_size != NULL)
        *encoded_size = 0U;
    if (this == NULL || (input == NULL && input_size != 0U) ||
        encoded_size == NULL)
        return -1;
    for (index = 0U; index < input_size; ++index) {
        if (bits > SIZE_MAX - http2_hpack_huffman_lengths[input[index]])
            return -1;
        bits += http2_hpack_huffman_lengths[input[index]];
    }
    if (bits > SIZE_MAX - 7U)
        return -1;
    *encoded_size = (bits + 7U) / 8U;
    return 0;
}

/**
 * @brief Encodes one byte string with the RFC Huffman table.
 *
 * @param this Codec object.
 * @param input Input bytes.
 * @param input_size Input length.
 * @param output Encoded destination.
 * @param capacity Destination capacity.
 * @param output_size Encoded byte count.
 * @return 0 on success; -1 for invalid input/capacity.
 */
static inline int http2_hpack_huffman_encode(
    const struct http2_hpack_huffman *this, const unsigned char *input,
    size_t input_size, unsigned char *output, size_t capacity,
    size_t *output_size) {
    uint64_t accumulator = 0U;
    unsigned int bit_count = 0U;
    size_t input_offset;
    size_t output_length = 0U;
    if (output_size != NULL)
        *output_size = 0U;
    if (this == NULL || (input == NULL && input_size != 0U) ||
        (output == NULL && capacity != 0U) ||
        output_size == NULL)
        return -1;
    for (input_offset = 0U; input_offset < input_size; ++input_offset) {
        uint32_t code = http2_hpack_huffman_codes[input[input_offset]];
        unsigned int length = http2_hpack_huffman_lengths[input[input_offset]];
        unsigned int bit;
        for (bit = length; bit != 0U; --bit) {
            accumulator =
                (accumulator << 1) | ((code >> (bit - 1U)) & 1U);
            bit_count += 1U;
            if (bit_count == 8U) {
                if (output_length >= capacity)
                    return -1;
                output[output_length++] = (unsigned char)accumulator;
                accumulator = 0U;
                bit_count = 0U;
            }
        }
    }
    if (bit_count != 0U) {
        unsigned int padding = 8U - bit_count;
        if (output_length >= capacity)
            return -1;
        accumulator = (accumulator << padding) |
            ((1U << padding) - 1U);
        output[output_length++] = (unsigned char)accumulator;
    }
    *output_size = output_length;
    return 0;
}

#endif
