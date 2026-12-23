/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http2_hpack_smoke.c
 * @brief Verifies self-owned HPACK integers, strings, Huffman, dynamic table and blocks.
 * @note Uses RFC 7541 vectors and no external HTTP/2 or compression library.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "http2_hpack_decoder.h"
#include "http2_hpack_encoder.h"

struct header_capture {
    char name[64];
    char value[128];
    size_t fields;
    int sensitive;
};

struct encoded_buffer {
    unsigned char data[1024];
    size_t size;
};

/**
 * @brief Captures one decoded HPACK header.
 *
 * @param context Header capture.
 * @param name Name.
 * @param name_length Name length.
 * @param value Value.
 * @param value_length Value length.
 * @param sensitive Never-indexed flag.
 * @return 0 on success; -1 on overflow.
 */
static int header_callback(
    void *context, const char *name, size_t name_length,
    const char *value, size_t value_length, int sensitive) {
    struct header_capture *capture = context;
    if (capture == NULL ||
        name_length >= sizeof(capture->name) ||
        value_length >= sizeof(capture->value))
        return -1;
    memcpy(capture->name, name, name_length);
    capture->name[name_length] = '\0';
    memcpy(capture->value, value, value_length);
    capture->value[value_length] = '\0';
    capture->fields += 1U;
    capture->sensitive = sensitive;
    return 0;
}

/**
 * @brief Captures encoded HPACK bytes.
 *
 * @param context Encoded buffer.
 * @param data Bytes.
 * @param size Byte count.
 * @return 0 on success; -1 on overflow.
 */
static int writer_callback(
    void *context, const void *data, size_t size) {
    struct encoded_buffer *buffer = context;
    if (buffer == NULL || size > sizeof(buffer->data) - buffer->size)
        return -1;
    memcpy(buffer->data + buffer->size, data, size);
    buffer->size += size;
    return 0;
}

/**
 * @brief Fails one HPACK assertion.
 *
 * @param message Failure label.
 * @param line Source line.
 * @return Always returns 1.
 */
static int fail(const char *message, int line) {
    fprintf(stderr, "http2_hpack_smoke:%d: %s\n", line, message);
    return 1;
}

/**
 * @brief Verifies RFC Huffman vectors and every octet round trip.
 *
 * @param codec Huffman codec.
 * @return 0 on success; 1 on failure.
 */
static int test_huffman(struct http2_hpack_huffman *codec) {
    static const unsigned char private_encoded[] = {
        0xaeU, 0xc3U, 0x77U, 0x1aU, 0x4bU
    };
    static const unsigned char all_octets[256] = {
        0U, 1U, 2U, 3U, 4U, 5U, 6U, 7U, 8U, 9U, 10U, 11U, 12U,
        13U, 14U, 15U, 16U, 17U, 18U, 19U, 20U, 21U, 22U, 23U,
        24U, 25U, 26U, 27U, 28U, 29U, 30U, 31U, 32U, 33U, 34U,
        35U, 36U, 37U, 38U, 39U, 40U, 41U, 42U, 43U, 44U, 45U,
        46U, 47U, 48U, 49U, 50U, 51U, 52U, 53U, 54U, 55U, 56U,
        57U, 58U, 59U, 60U, 61U, 62U, 63U, 64U, 65U, 66U, 67U,
        68U, 69U, 70U, 71U, 72U, 73U, 74U, 75U, 76U, 77U, 78U,
        79U, 80U, 81U, 82U, 83U, 84U, 85U, 86U, 87U, 88U, 89U,
        90U, 91U, 92U, 93U, 94U, 95U, 96U, 97U, 98U, 99U, 100U,
        101U, 102U, 103U, 104U, 105U, 106U, 107U, 108U, 109U,
        110U, 111U, 112U, 113U, 114U, 115U, 116U, 117U, 118U,
        119U, 120U, 121U, 122U, 123U, 124U, 125U, 126U, 127U,
        128U, 129U, 130U, 131U, 132U, 133U, 134U, 135U, 136U,
        137U, 138U, 139U, 140U, 141U, 142U, 143U, 144U, 145U,
        146U, 147U, 148U, 149U, 150U, 151U, 152U, 153U, 154U,
        155U, 156U, 157U, 158U, 159U, 160U, 161U, 162U, 163U,
        164U, 165U, 166U, 167U, 168U, 169U, 170U, 171U, 172U,
        173U, 174U, 175U, 176U, 177U, 178U, 179U, 180U, 181U,
        182U, 183U, 184U, 185U, 186U, 187U, 188U, 189U, 190U,
        191U, 192U, 193U, 194U, 195U, 196U, 197U, 198U, 199U,
        200U, 201U, 202U, 203U, 204U, 205U, 206U, 207U, 208U,
        209U, 210U, 211U, 212U, 213U, 214U, 215U, 216U, 217U,
        218U, 219U, 220U, 221U, 222U, 223U, 224U, 225U, 226U,
        227U, 228U, 229U, 230U, 231U, 232U, 233U, 234U, 235U,
        236U, 237U, 238U, 239U, 240U, 241U, 242U, 243U, 244U,
        245U, 246U, 247U, 248U, 249U, 250U, 251U, 252U, 253U,
        254U, 255U
    };
    unsigned char decoded[64];
    unsigned char encoded[1024];
    unsigned char round_trip[256];
    size_t decoded_size = 0U;
    size_t encoded_size = 0U;
    size_t round_trip_size = 0U;
    if (http2_hpack_huffman_decode(
            codec, private_encoded, sizeof(private_encoded),
            decoded, sizeof(decoded), &decoded_size) != 0 ||
        decoded_size != 7U || memcmp(decoded, "private", 7U) != 0 ||
        http2_hpack_huffman_encoded_size(
            codec, (const unsigned char *)"private", 7U,
            &encoded_size) != 0 ||
        encoded_size != sizeof(private_encoded) ||
        http2_hpack_huffman_encode(
            codec, (const unsigned char *)"private", 7U,
            encoded, sizeof(encoded), &encoded_size) != 0 ||
        encoded_size != sizeof(private_encoded) ||
        memcmp(encoded, private_encoded, encoded_size) != 0)
        return fail("RFC private vector", __LINE__);
    if (http2_hpack_huffman_encode(
            codec, all_octets, sizeof(all_octets),
            encoded, sizeof(encoded), &encoded_size) != 0 ||
        http2_hpack_huffman_decode(
            codec, encoded, encoded_size,
            round_trip, sizeof(round_trip), &round_trip_size) != 0 ||
        round_trip_size != sizeof(all_octets) ||
        memcmp(round_trip, all_octets, sizeof(all_octets)) != 0)
        return fail("all-octet round trip", __LINE__);
    return 0;
}

/**
 * @brief Verifies integer, static index, literal insertion and Huffman header block.
 *
 * @param decoder HPACK decoder.
 * @param capture Header capture.
 * @return 0 on success; 1 on failure.
 */
static int test_decoder(
    struct http2_hpack_decoder *decoder, struct header_capture *capture) {
    static const unsigned char first_block[] = {
        0x82U,
        0x41U, 0x0bU, 'e', 'x', 'a', 'm', 'p', 'l', 'e', '.',
        'c', 'o', 'm'
    };
    static const unsigned char indexed_dynamic_block[] = { 0xbeU };
    static const unsigned char huffman_block[] = {
        0x00U, 0x03U, 'f', 'o', 'o',
        0x85U, 0xaeU, 0xc3U, 0x77U, 0x1aU, 0x4bU
    };
    static const unsigned char invalid_index[] = { 0x80U };
    static const unsigned char oversized_update[] = {
        0x3fU, 0xe2U, 0x1fU
    };
    size_t offset;
    uint32_t value;
    if (http2_hpack_decoder_decode(
            decoder, first_block, sizeof(first_block)) != 0 ||
        capture->fields != 2U ||
        strcmp(capture->name, ":authority") != 0 ||
        strcmp(capture->value, "example.com") != 0 ||
        http2_hpack_decoder_get_dynamic_entry_count(decoder) != 1U)
        return fail("literal insertion", __LINE__);
    capture->fields = 0U;
    if (http2_hpack_decoder_decode(
            decoder, indexed_dynamic_block,
            sizeof(indexed_dynamic_block)) != 0 ||
        capture->fields != 1U ||
        strcmp(capture->name, ":authority") != 0 ||
        strcmp(capture->value, "example.com") != 0)
        return fail("dynamic index", __LINE__);
    capture->fields = 0U;
    if (http2_hpack_decoder_decode(
            decoder, huffman_block, sizeof(huffman_block)) != 0 ||
        capture->fields != 1U ||
        strcmp(capture->name, "foo") != 0 ||
        strcmp(capture->value, "private") != 0)
        return fail("huffman block", __LINE__);
    offset = 0U;
    if (http2_hpack_decoder_decode_integer(
            decoder, (const unsigned char *)"\x1f\x9a\x0a",
            3U, &offset, 5U, &value) != 0 ||
        value != 1337U || offset != 3U)
        return fail("RFC integer 1337", __LINE__);
    if (http2_hpack_decoder_decode(
            decoder, invalid_index, sizeof(invalid_index)) == 0 ||
        !http2_hpack_decoder_failed(decoder))
        return fail("index zero", __LINE__);
    if (http2_hpack_decoder_release(decoder) != 0 ||
        http2_hpack_decoder_init(
            decoder, header_callback, capture, 4096U, 65536U) != 0 ||
        http2_hpack_decoder_decode(
            decoder, oversized_update,
            sizeof(oversized_update)) == 0 ||
        !http2_hpack_decoder_failed(decoder))
        return fail("oversized table update", __LINE__);
    return 0;
}

/**
 * @brief Verifies encoder output round-trips through a fresh decoder.
 *
 * @param encoder HPACK encoder.
 * @param encoded Encoded-byte capture.
 * @return 0 on success; 1 on failure.
 */
static int test_encoder(
    struct http2_hpack_encoder *encoder, struct encoded_buffer *encoded) {
    struct http2_hpack_decoder decoder;
    struct header_capture capture;
    memset(encoded, 0, sizeof(*encoded));
    memset(&capture, 0, sizeof(capture));
    if (http2_hpack_decoder_init(
            &decoder, header_callback, &capture, 4096U, 65536U) != 0)
        return fail("encoder decoder init", __LINE__);
    if (http2_hpack_encoder_encode_header(
            encoder, ":method", 7U, "GET", 3U, 0, 0) != 0 ||
        http2_hpack_encoder_encode_header(
            encoder, ":status", 7U, "200", 3U, 0, 0) != 0 ||
        http2_hpack_encoder_encode_header(
            encoder, "x-pkgtool", 9U, "value", 5U, 0, 1) != 0 ||
        http2_hpack_encoder_encode_header(
            encoder, "x-pkgtool", 9U, "value", 5U, 0, 1) != 0 ||
        http2_hpack_encoder_encode_header(
            encoder, "authorization", 13U, "secret", 6U, 1, 1) != 0 ||
        http2_hpack_encoder_get_dynamic_entry_count(encoder) != 1U ||
        http2_hpack_decoder_decode(
            &decoder, encoded->data, encoded->size) != 0 ||
        capture.fields != 5U ||
        strcmp(capture.name, "authorization") != 0 ||
        strcmp(capture.value, "secret") != 0 ||
        capture.sensitive == 0 ||
        http2_hpack_decoder_get_dynamic_entry_count(&decoder) != 1U ||
        http2_hpack_decoder_release(&decoder) != 0)
        return fail("encoder round trip", __LINE__);
    return 0;
}

/**
 * @brief Runs HPACK codec and decoder checks.
 *
 * @return 0 on success; 1 on failure.
 */
int main(void) {
    struct http2_hpack_huffman huffman;
    struct http2_hpack_decoder decoder;
    struct http2_hpack_encoder encoder;
    struct header_capture capture;
    struct encoded_buffer encoded;
    memset(&capture, 0, sizeof(capture));
    if (http2_hpack_huffman_init(&huffman) != 0 ||
        test_huffman(&huffman) != 0 ||
        http2_hpack_decoder_init(
            &decoder, header_callback, &capture, 4096U, 65536U) != 0 ||
        test_decoder(&decoder, &capture) != 0 ||
        http2_hpack_decoder_release(&decoder) != 0 ||
        http2_hpack_encoder_init(
            &encoder, writer_callback, &encoded, 4096U) != 0 ||
        test_encoder(&encoder, &encoded) != 0 ||
        http2_hpack_encoder_release(&encoder) != 0 ||
        http2_hpack_huffman_release(&huffman) != 0)
        return 1;
    return 0;
}
