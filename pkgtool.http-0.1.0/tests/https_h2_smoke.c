/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file https_h2_smoke.c
 * @brief Verifies one real TLS ALPN h2 request and response over loopback.
 * @note Uses only project-owned frame, connection and HPACK implementations.
 */
#define _POSIX_C_SOURCE 200809L

#include <arpa/inet.h>
#include <errno.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#include <openssl/err.h>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/rsa.h>
#include <openssl/ssl.h>
#include <openssl/x509.h>
#include <openssl/x509v3.h>

#include "http2_frame_parser.h"
#include "http2_hpack_decoder.h"
#include "http_server.h"

struct decoded_response {
    char status[16];
    char content_type[64];
    char trailer_name[32];
    char trailer_value[64];
    size_t fields;
    int in_trailers;
};

static const char *client_failure_stage = "unset";
static bool suppress_window_updates;

/**
 * @brief Fails one HTTP/2 smoke stage.
 *
 * @param message Stage.
 * @param line Source line.
 * @return Always returns 1.
 */
static int fail(const char *message, int line) {
    fprintf(stderr, "https_h2_smoke:%d: %s\n", line, message);
    return 1;
}

/**
 * @brief Adds one X509 extension.
 *
 * @param certificate Certificate.
 * @param name Extension NID.
 * @param value Extension value.
 * @return 0 on success; -1 on failure.
 */
static int add_extension(X509 *certificate, int name, const char *value) {
    X509_EXTENSION *extension =
        X509V3_EXT_conf_nid(NULL, NULL, name, value);
    int result;
    if (extension == NULL)
        return -1;
    result = X509_add_ext(certificate, extension, -1) == 1 ? 0 : -1;
    X509_EXTENSION_free(extension);
    return result;
}

/**
 * @brief Writes one PEM private key.
 *
 * @param path Destination.
 * @param key Key.
 * @return 0 on success; -1 on failure.
 */
static int write_private_key(const char *path, EVP_PKEY *key) {
    FILE *file = fopen(path, "wb");
    int result;
    if (file == NULL)
        return -1;
    result = PEM_write_PrivateKey(
        file, key, NULL, NULL, 0, NULL, NULL) == 1 ? 0 : -1;
    if (fclose(file) != 0)
        result = -1;
    return result;
}

/**
 * @brief Writes one PEM certificate.
 *
 * @param path Destination.
 * @param certificate Certificate.
 * @return 0 on success; -1 on failure.
 */
static int write_certificate(
    const char *path, X509 *certificate) {
    FILE *file = fopen(path, "wb");
    int result;
    if (file == NULL)
        return -1;
    result = PEM_write_X509(file, certificate) == 1 ? 0 : -1;
    if (fclose(file) != 0)
        result = -1;
    return result;
}

/**
 * @brief Generates a temporary localhost self-signed certificate.
 *
 * @param certificate_path Certificate path.
 * @param private_key_path Key path.
 * @return 0 on success; -1 on failure.
 */
static int generate_certificate(
    const char *certificate_path, const char *private_key_path) {
    EVP_PKEY_CTX *key_context = NULL;
    EVP_PKEY *key = NULL;
    X509 *certificate = NULL;
    X509_NAME *subject;
    int result = -1;
    key_context = EVP_PKEY_CTX_new_id(EVP_PKEY_RSA, NULL);
    if (key_context == NULL ||
        EVP_PKEY_keygen_init(key_context) <= 0 ||
        EVP_PKEY_CTX_set_rsa_keygen_bits(key_context, 2048) <= 0 ||
        EVP_PKEY_keygen(key_context, &key) <= 0)
        goto cleanup;
    certificate = X509_new();
    if (certificate == NULL ||
        X509_set_version(certificate, 2L) != 1 ||
        ASN1_INTEGER_set(X509_get_serialNumber(certificate), 1L) != 1 ||
        X509_gmtime_adj(X509_getm_notBefore(certificate), 0L) == NULL ||
        X509_gmtime_adj(X509_getm_notAfter(certificate), 86400L) == NULL ||
        X509_set_pubkey(certificate, key) != 1)
        goto cleanup;
    subject = X509_get_subject_name(certificate);
    if (subject == NULL ||
        X509_NAME_add_entry_by_txt(
            subject, "CN", MBSTRING_ASC,
            (const unsigned char *)"localhost", -1, -1, 0) != 1 ||
        X509_set_issuer_name(certificate, subject) != 1 ||
        add_extension(
            certificate, NID_basic_constraints,
            "critical,CA:FALSE") != 0 ||
        add_extension(
            certificate, NID_key_usage,
            "critical,digitalSignature,keyEncipherment") != 0 ||
        add_extension(
            certificate, NID_ext_key_usage, "serverAuth") != 0 ||
        add_extension(
            certificate, NID_subject_alt_name,
            "DNS:localhost,IP:127.0.0.1") != 0 ||
        X509_sign(certificate, key, EVP_sha256()) <= 0 ||
        write_private_key(private_key_path, key) != 0 ||
        write_certificate(certificate_path, certificate) != 0)
        goto cleanup;
    result = 0;

cleanup:
    X509_free(certificate);
    EVP_PKEY_free(key);
    EVP_PKEY_CTX_free(key_context);
    return result;
}

/**
 * @brief Connects one loopback TCP client.
 *
 * @param port Destination port.
 * @return Socket or -1.
 */
static int connect_client(uint16_t port) {
    struct sockaddr_in address;
    struct timeval timeout = {5, 0};
    int socket_handle = socket(AF_INET, SOCK_STREAM, 0);
    if (socket_handle < 0)
        return -1;
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(0x7f000001U);
    if (connect(
            socket_handle, (const struct sockaddr *)&address,
            sizeof(address)) != 0) {
        (void)close(socket_handle);
        return -1;
    }
    (void)setsockopt(
        socket_handle, SOL_SOCKET, SO_RCVTIMEO,
        &timeout, sizeof(timeout));
    (void)setsockopt(
        socket_handle, SOL_SOCKET, SO_SNDTIMEO,
        &timeout, sizeof(timeout));
    return socket_handle;
}

/**
 * @brief Builds one nine-byte-header HTTP/2 frame.
 *
 * @param output Destination.
 * @param type Frame type.
 * @param flags Flags.
 * @param stream_id Stream id.
 * @param payload Payload.
 * @param size Payload size.
 * @return Encoded size.
 */
static size_t make_frame(
    unsigned char *output, uint8_t type, uint8_t flags,
    uint32_t stream_id, const void *payload, size_t size) {
    if (output == NULL || size > 0x00ffffffU)
        return 0U;
    output[0] = (unsigned char)((size >> 16) & 0xffU);
    output[1] = (unsigned char)((size >> 8) & 0xffU);
    output[2] = (unsigned char)(size & 0xffU);
    output[3] = type;
    output[4] = flags;
    output[5] = (unsigned char)((stream_id >> 24) & 0x7fU);
    output[6] = (unsigned char)((stream_id >> 16) & 0xffU);
    output[7] = (unsigned char)((stream_id >> 8) & 0xffU);
    output[8] = (unsigned char)(stream_id & 0xffU);
    if (size != 0U)
        memcpy(output + 9U, payload, size);
    return 9U + size;
}

/**
 * @brief Sends one encoded frame through TLS.
 *
 * @param ssl TLS client.
 * @param type Type.
 * @param flags Flags.
 * @param stream_id Stream id.
 * @param payload Payload.
 * @param size Payload size.
 * @return 0 on success; -1 on failure.
 */
static int send_frame(
    SSL *ssl, uint8_t type, uint8_t flags, uint32_t stream_id,
    const void *payload, size_t size) {
    unsigned char frame[CONFIG_PKGTOOL_HTTP_SERVER_HTTP2_MAX_FRAME_SIZE + 9U];
    size_t frame_size = make_frame(
        frame, type, flags, stream_id, payload, size);
    return frame_size != 0U &&
        SSL_write(ssl, frame, (int)frame_size) == (int)frame_size
        ? 0 : -1;
}

/**
 * @brief Sends one WINDOW_UPDATE increment.
 *
 * @param ssl TLS client.
 * @param stream_id Stream id; zero updates the connection window.
 * @param increment Positive increment.
 * @return 0 on success; -1 on failure.
 */
static int send_window_update(
    SSL *ssl, uint32_t stream_id, uint32_t increment) {
    unsigned char payload[4];
    payload[0] = (unsigned char)((increment >> 24) & 0x7fU);
    payload[1] = (unsigned char)((increment >> 16) & 0xffU);
    payload[2] = (unsigned char)((increment >> 8) & 0xffU);
    payload[3] = (unsigned char)(increment & 0xffU);
    return send_frame(
        ssl, HTTP2_FRAME_TYPE_WINDOW_UPDATE, 0U,
        stream_id, payload, sizeof(payload));
}

/**
 * @brief Reads one complete HTTP/2 frame over TLS.
 *
 * @param ssl TLS client.
 * @param parser Incremental parser.
 * @param frame Output frame.
 * @return 0 on success; -1 on failure.
 */
static int read_frame(
    SSL *ssl, struct http2_frame_parser *parser,
    struct http2_frame *frame) {
    unsigned char input[1];
    while (!http2_frame_parser_ready(parser)) {
        int read_size = SSL_read(
            ssl, input, (int)sizeof(input));
        size_t consumed = 0U;
        if (read_size != 1 ||
            http2_frame_parser_feed(
                parser, input, 1U,
                &consumed) < 0 ||
            consumed != 1U)
            return -1;
    }
    return http2_frame_parser_take(parser, frame);
}

/**
 * @brief Captures decoded response headers.
 *
 * @param context Capture.
 * @param name Name.
 * @param name_length Name length.
 * @param value Value.
 * @param value_length Value length.
 * @param sensitive Sensitive flag.
 * @return 0 on success; -1 on overflow.
 */
static int header_callback(
    void *context, const char *name, size_t name_length,
    const char *value, size_t value_length, int sensitive) {
    struct decoded_response *response = context;
    (void)sensitive;
    if (response == NULL)
        return -1;
    response->fields += 1U;
    if (name_length == 7U && memcmp(name, ":status", 7U) == 0) {
        if (value_length >= sizeof(response->status))
            return -1;
        memcpy(response->status, value, value_length);
        response->status[value_length] = '\0';
    } else if (name_length == 12U &&
               memcmp(name, "content-type", 12U) == 0) {
        if (value_length >= sizeof(response->content_type))
            return -1;
        memcpy(
            response->content_type, value, value_length);
        response->content_type[value_length] = '\0';
    } else if (response->in_trailers &&
               name_length < sizeof(response->trailer_name) &&
               value_length < sizeof(response->trailer_value)) {
        memcpy(response->trailer_name, name, name_length);
        response->trailer_name[name_length] = '\0';
        memcpy(response->trailer_value, value, value_length);
        response->trailer_value[value_length] = '\0';
    }
    return 0;
}

/**
 * @brief Reads one complete HTTP/2 response stream.
 *
 * @param ssl TLS client.
 * @param parser Incremental frame parser.
 * @param decoder Response HPACK decoder.
 * @param response Decoded response capture.
 * @param stream_id Expected stream id.
 * @param body Body destination.
 * @param capacity Body capacity.
 * @param body_size Output body size.
 * @return 0 on success; -1 on failure.
 */
static int read_response(
    SSL *ssl, struct http2_frame_parser *parser,
    struct http2_hpack_decoder *decoder,
    struct decoded_response *response, uint32_t stream_id,
    unsigned char *body, size_t capacity, size_t *body_size) {
    size_t frames = 0U;
    bool headers = false;
    if (body_size != NULL)
        *body_size = 0U;
    memset(response, 0, sizeof(*response));
    if (http2_hpack_decoder_set_header_context(decoder, response) != 0) {
        client_failure_stage = "select response header capture";
        return -1;
    }
    for (;;) {
        struct http2_frame frame;
        const unsigned char *payload;
        uint8_t type;
        uint8_t flags;
        uint32_t frame_stream;
        if (++frames > 2048U ||
            read_frame(ssl, parser, &frame) != 0) {
            client_failure_stage = "read server frame";
            return -1;
        }
        type = http2_frame_get_type(&frame);
        flags = http2_frame_get_flags(&frame);
        frame_stream = http2_frame_get_stream_id(&frame);
        payload = http2_frame_get_payload(&frame);
        if (type == HTTP2_FRAME_TYPE_SETTINGS &&
            (flags & HTTP2_FRAME_FLAG_ACK) == 0U) {
            if (send_frame(
                    ssl, HTTP2_FRAME_TYPE_SETTINGS,
                    HTTP2_FRAME_FLAG_ACK, 0U, NULL, 0U) != 0) {
                client_failure_stage = "write settings ack";
                return -1;
            }
            continue;
        }
        if (type == HTTP2_FRAME_TYPE_GOAWAY ||
            type == HTTP2_FRAME_TYPE_RST_STREAM) {
            uint32_t error_code = 0U;
            size_t offset = type == HTTP2_FRAME_TYPE_GOAWAY ? 4U : 0U;
            if (http2_frame_get_length(&frame) >= offset + 4U)
                error_code =
                    ((uint32_t)payload[offset] << 24) |
                    ((uint32_t)payload[offset + 1U] << 16) |
                    ((uint32_t)payload[offset + 2U] << 8) |
                    (uint32_t)payload[offset + 3U];
            fprintf(
                stderr,
                "https_h2 reset frame type=%u stream=%u code=0x%x body=%llu\n",
                (unsigned int)type, (unsigned int)frame_stream,
                (unsigned int)error_code,
                (unsigned long long)(
                    body_size == NULL ? 0U : *body_size));
            client_failure_stage = "server reset/goaway";
            return -1;
        }
        if (frame_stream != stream_id)
            continue;
        if (type == HTTP2_FRAME_TYPE_HEADERS) {
            if (headers)
                response->in_trailers = 1;
            if ((flags & HTTP2_FRAME_FLAG_END_HEADERS) == 0U ||
                http2_hpack_decoder_decode(
                    decoder, payload,
                    http2_frame_get_length(&frame)) != 0) {
                client_failure_stage = "decode response headers";
                return -1;
            }
            headers = true;
        } else if (type == HTTP2_FRAME_TYPE_DATA) {
            size_t size = http2_frame_get_length(&frame);
            if (!headers || body_size == NULL ||
                *body_size > capacity ||
                size > capacity - *body_size) {
                client_failure_stage = "response body overflow";
                return -1;
            }
            if (size != 0U)
                memcpy(body + *body_size, payload, size);
            *body_size += size;
            if (size != 0U && !suppress_window_updates &&
                (send_window_update(
                     ssl, stream_id, (uint32_t)size) != 0 ||
                 send_window_update(
                     ssl, 0U, (uint32_t)size) != 0)) {
                client_failure_stage = "write window update";
                return -1;
            }
        }
        if ((flags & HTTP2_FRAME_FLAG_END_STREAM) != 0U) {
            if (!headers || body_size == NULL) {
                client_failure_stage = "end stream before response";
                return -1;
            } else {
                return 0;
            }
        }
    }
}

struct multiplex_response {
    uint32_t stream_id;
    struct decoded_response decoded;
    unsigned char body[64];
    size_t body_size;
    bool headers;
    bool ended;
};

/**
 * @brief Reads two multiplexed responses regardless of completion order.
 */
static int read_two_responses(
    SSL *ssl, struct http2_frame_parser *parser,
    struct http2_hpack_decoder *decoder,
    uint32_t first_id, uint32_t second_id,
    struct multiplex_response *first,
    struct multiplex_response *second) {
    struct decoded_response promise_capture;
    size_t frames = 0U;
    int result = -1;
    memset(first, 0, sizeof(*first));
    memset(second, 0, sizeof(*second));
    memset(&promise_capture, 0, sizeof(promise_capture));
    first->stream_id = first_id;
    second->stream_id = second_id;
    while (!first->ended || !second->ended) {
        struct http2_frame frame;
        struct multiplex_response *selected;
        const unsigned char *payload;
        uint8_t type;
        uint8_t flags;
        uint32_t stream_id;
        if (++frames > 4096U ||
            read_frame(ssl, parser, &frame) != 0) {
            client_failure_stage = "read multiplexed frame";
            goto cleanup;
        }
        type = http2_frame_get_type(&frame);
        flags = http2_frame_get_flags(&frame);
        stream_id = http2_frame_get_stream_id(&frame);
        payload = http2_frame_get_payload(&frame);
        if (type == HTTP2_FRAME_TYPE_SETTINGS &&
            (flags & HTTP2_FRAME_FLAG_ACK) == 0U) {
            if (send_frame(
                    ssl, HTTP2_FRAME_TYPE_SETTINGS,
                    HTTP2_FRAME_FLAG_ACK, 0U, NULL, 0U) != 0)
                goto cleanup;
            continue;
        }
        if (type == HTTP2_FRAME_TYPE_GOAWAY ||
            type == HTTP2_FRAME_TYPE_RST_STREAM) {
            size_t offset = type == HTTP2_FRAME_TYPE_GOAWAY ? 4U : 0U;
            uint32_t error_code = 0U;
            if (http2_frame_get_length(&frame) >= offset + 4U)
                error_code =
                    ((uint32_t)payload[offset] << 24) |
                    ((uint32_t)payload[offset + 1U] << 16) |
                    ((uint32_t)payload[offset + 2U] << 8) |
                    payload[offset + 3U];
            fprintf(
                stderr, "multiplex reset type=%u stream=%u code=0x%x\n",
                (unsigned int)type, (unsigned int)stream_id,
                (unsigned int)error_code);
            goto cleanup;
        }
        selected = stream_id == first_id ? first :
            stream_id == second_id ? second : NULL;
        if (selected == NULL)
            continue;
        if (type == HTTP2_FRAME_TYPE_PUSH_PROMISE) {
            if (http2_frame_get_length(&frame) <= 4U ||
                (flags & HTTP2_FRAME_FLAG_END_HEADERS) == 0U)
                goto cleanup;
            if (http2_hpack_decoder_set_header_context(
                    decoder, &promise_capture) != 0)
                goto cleanup;
            if (http2_hpack_decoder_decode(
                    decoder, payload + 4U,
                    http2_frame_get_length(&frame) - 4U) != 0)
                goto cleanup;
            continue;
        }
        if (type == HTTP2_FRAME_TYPE_HEADERS) {
            if ((flags & HTTP2_FRAME_FLAG_END_HEADERS) == 0U)
                goto cleanup;
            if (http2_hpack_decoder_set_header_context(
                    decoder, &selected->decoded) != 0)
                goto cleanup;
            if (http2_hpack_decoder_decode(
                    decoder, payload,
                    http2_frame_get_length(&frame)) != 0)
                goto cleanup;
            selected->headers = true;
        } else if (type == HTTP2_FRAME_TYPE_DATA) {
            size_t size = http2_frame_get_length(&frame);
            if (!selected->headers ||
                selected->body_size > sizeof(selected->body) ||
                size > sizeof(selected->body) - selected->body_size)
                goto cleanup;
            if (size != 0U)
                memcpy(
                    selected->body + selected->body_size,
                    payload, size);
            selected->body_size += size;
            if (size != 0U &&
                (send_window_update(
                     ssl, stream_id, (uint32_t)size) != 0 ||
                 send_window_update(
                     ssl, 0U, (uint32_t)size) != 0))
                goto cleanup;
        }
        if ((flags & HTTP2_FRAME_FLAG_END_STREAM) != 0U)
            selected->ended = true;
    }
    result = 0;

cleanup:
    return result;
}

/**
 * @brief Handles GET /h2.
 *
 * @param context Unused.
 * @param exchange Exchange.
 */
static void h2_hook(void *context, struct http_exchange *exchange) {
    static const char body[] = "hello-h2";
    (void)context;
    (void)http_exchange_set_response(
        exchange, 200, "text/plain", body, sizeof(body) - 1U);
}

/**
 * @brief Handles one parent response that requests a server push.
 */
static void push_parent_hook(void *context, struct http_exchange *exchange) {
    static const char body[] = "push-parent";
    (void)http_exchange_set_response(
        exchange, 200, "text/plain", body, sizeof(body) - 1U);
    (void)http_server_request_push(
        (struct http_server *)context, exchange, "/pushed");
}

/**
 * @brief Handles the promised pushed resource.
 */
static void pushed_hook(void *context, struct http_exchange *exchange) {
    static const char body[] = "pushed-body";
    (void)context;
    (void)http_exchange_set_response(
        exchange, 200, "text/plain", body, sizeof(body) - 1U);
}

/**
 * @brief Handles GET /trailers.
 *
 * @param context Unused.
 * @param exchange Exchange.
 */
static void trailer_hook(void *context, struct http_exchange *exchange) {
    static const char body[] = "trailer-body";
    static const char trailers[] =
        "x-checksum: 1234\r\nx-trailer-ok: yes\r\n";
    (void)context;
    (void)http_exchange_set_response(
        exchange, 200, "text/plain", body, sizeof(body) - 1U);
    (void)http_exchange_set_response_trailers(
        exchange, trailers, sizeof(trailers) - 1U);
}

/**
 * @brief Handles one raw WebSocket extended-CONNECT tunnel.
 */
static int extended_connect_handler(
    void *context, struct http_exchange *exchange,
    enum http_extended_connect_event event,
    const void *data, size_t size) {
    static const char close_data[] = "bye";
    if (event == HTTP_EXTENDED_CONNECT_OPEN)
        return strcmp(
            http_exchange_get_connect_protocol(exchange),
            "websocket") == 0 ? 1 : 0;
    if (event == HTTP_EXTENDED_CONNECT_DATA)
        return http_server_extended_connect_send(
            (struct http_server *)context, exchange,
            data, size, 0) < 0 ? -1 : 0;
    if (event == HTTP_EXTENDED_CONNECT_CLOSE)
        return http_server_extended_connect_send(
            (struct http_server *)context, exchange,
            close_data, sizeof(close_data) - 1U, 1) < 0
            ? -1 : 0;
    return -1;
}

/**
 * @brief Handles POST /echo.
 *
 * @param context Unused.
 * @param exchange Exchange.
 */
static void echo_hook(void *context, struct http_exchange *exchange) {
    const void *body;
    size_t size = 0U;
    (void)context;
    body = http_exchange_get_body(exchange, &size);
    (void)http_exchange_set_response(
        exchange, 200, "application/json", body, size);
}

/**
 * @brief Handles GET /large.
 *
 * @param context Unused.
 * @param exchange Exchange.
 */
static void large_hook(void *context, struct http_exchange *exchange) {
    unsigned char body[80U * 1024U];
    size_t index;
    (void)context;
    for (index = 0U; index < sizeof(body); ++index)
        body[index] = (unsigned char)(index & 0xffU);
    (void)http_exchange_set_response(
        exchange, 200, "application/octet-stream",
        body, sizeof(body));
}

struct increment_response {
    int64_t value;
};

struct upload_response {
    int64_t length;
};

struct trailer_metadata_response {
    int64_t value;
    struct http_header *trailers;
};

/**
 * @brief Handles the schema-bound POST /inc route.
 *
 * @param argc Argument count.
 * @param argv Typed framework arguments.
 * @param response_count Output record count.
 * @param status Handler status.
 * @return Allocated response array.
 */
static void *increment_handler(
    int argc, struct pkgtool_http_argument argv[],
    int *response_count, struct pkgtool_http_status *status) {
    struct increment_response *response;
    int64_t value;
    (void)status;
    if (argc != 1 || argv == NULL || argv[0].length == 0U ||
        response_count == NULL)
        return NULL;
    value = (int64_t)argv[0].data;
    response = malloc(sizeof(*response));
    if (response == NULL)
        return NULL;
    response->value = value + 1;
    *response_count = 1;
    return response;
}

/**
 * @brief Releases one schema handler response.
 *
 * @param response Response pointer.
 * @return Always returns 0.
 */
static int increment_end_handler(void *response) {
    free(response);
    return 0;
}

/**
 * @brief Handles POST /upload with one framework-owned read-only http_file.
 *
 * @param argc Argument count.
 * @param argv Typed arguments.
 * @param response_count Output record count.
 * @param status Handler status.
 * @return Allocated response.
 */
static void *upload_handler(
    int argc, struct pkgtool_http_argument argv[],
    int *response_count, struct pkgtool_http_status *status) {
    struct http_file *file;
    struct upload_response *response;
    char byte = 'x';
    if (argc != 1 || argv == NULL || response_count == NULL ||
        status == NULL)
        return NULL;
    file = (struct http_file *)(uintptr_t)argv[0].data;
    if (file == NULL ||
        http_file_write(file, 0U, &byte, 1U, NULL) == 0 ||
        errno != EACCES) {
        pkgtool_http_status_set_code(status, 500);
        return NULL;
    }
    response = malloc(sizeof(*response));
    if (response == NULL)
        return NULL;
    response->length = (int64_t)http_file_get_size(file);
    *response_count = 1;
    return response;
}

/**
 * @brief Handles schema-bound GET /trailin with response trailers.
 *
 * @param argc Argument count.
 * @param argv Arguments.
 * @param response_count Output count.
 * @param status Status.
 * @return Allocated response.
 */
static void *trailer_metadata_handler(
    int argc, struct pkgtool_http_argument argv[],
    int *response_count, struct pkgtool_http_status *status) {
    struct trailer_metadata_response *response;
    (void)argc;
    (void)argv;
    (void)status;
    if (response_count == NULL)
        return NULL;
    response = malloc(sizeof(*response));
    if (response == NULL)
        return NULL;
    memset(response, 0, sizeof(*response));
    response->value = 7;
    response->trailers = malloc(sizeof(*response->trailers));
    if (response->trailers == NULL) {
        free(response->trailers);
        free(response);
        return NULL;
    }
    if (http_header_init(response->trailers) != 0) {
        free(response->trailers);
        free(response);
        return NULL;
    }
    if (http_header_set(
            response->trailers, "x-schema-trailer",
            "schema-yes") != 0) {
        (void)http_header_release(response->trailers);
        free(response->trailers);
        free(response);
        return NULL;
    }
    *response_count = 1;
    return response;
}

/**
 * @brief Releases schema trailer response.
 *
 * @param response Response.
 * @return 0 on success; -1 when trailer release fails.
 */
static int trailer_metadata_end_handler(void *response) {
    struct trailer_metadata_response *value = response;
    int result = 0;
    if (value == NULL)
        return -1;
    if (value->trailers != NULL) {
        result = http_header_release(value->trailers);
        free(value->trailers);
    }
    free(value);
    return result;
}

/**
 * @brief Waits for zero active exchanges.
 *
 * @param server Server.
 * @return 0 when idle; -1 on timeout.
 */
static int wait_for_idle(struct http_server *server) {
    struct timespec delay = {0, 10000000L};
    size_t attempt;
    for (attempt = 0U; attempt < 200U; ++attempt) {
        if (http_server_get_exchange_count(server) == 0U &&
            http_server_get_session_count(server) == 0U)
            return 0;
        (void)nanosleep(&delay, NULL);
    }
    return -1;
}

/**
 * @brief Performs one ALPN h2 request and validates the response.
 *
 * @param port Server port.
 * @return 0 on success; -1 on failure.
 */
static int request_h2(uint16_t port) {
    static const unsigned char alpn_h2[] = "\x02h2\x08http/1.1";
    static const char preface[] = HTTP2_CONNECTION_PREFACE;
    static const unsigned char request_block[] = {
        0x82U, 0x86U, 0x04U, 0x03U, '/', 'h', '2'
    };
    static const unsigned char push_request_block[] = {
        0x82U, 0x86U, 0x04U, 0x05U, '/', 'p', 'u', 's', 'h'
    };
    static const unsigned char disable_push_setting[] = {
        0x00U, 0x02U, 0x00U, 0x00U, 0x00U, 0x00U
    };
    static const unsigned char post_block[] = {
        0x83U, 0x86U, 0x04U, 0x05U, '/', 'e', 'c', 'h', 'o',
        0x00U, 0x0cU, 'c', 'o', 'n', 't', 'e', 'n', 't', '-',
        't', 'y', 'p', 'e',
        0x10U, 'a', 'p', 'p', 'l', 'i', 'c', 'a', 't', 'i',
        'o', 'n', '/', 'j', 's', 'o', 'n',
        0x00U, 0x0eU, 'c', 'o', 'n', 't', 'e', 'n', 't', '-',
        'l', 'e', 'n', 'g', 't', 'h', 0x01U, '7'
    };
    static const unsigned char post_body[] = "{\"x\":1}";
    static const unsigned char large_block[] = {
        0x82U, 0x86U, 0x04U, 0x06U,
        '/', 'l', 'a', 'r', 'g', 'e'
    };
    static const unsigned char trailers_block[] = {
        0x82U, 0x86U, 0x04U, 0x09U,
        '/', 't', 'r', 'a', 'i', 'l', 'e', 'r', 's'
    };
    static const unsigned char schema_trailer_block[] = {
        0x82U, 0x86U, 0x04U, 0x08U,
        '/', 't', 'r', 'a', 'i', 'l', 'i', 'n'
    };
    static const unsigned char increment_block[] = {
        0x83U, 0x86U, 0x04U, 0x04U, '/', 'i', 'n', 'c',
        0x00U, 0x0cU, 'c', 'o', 'n', 't', 'e', 'n', 't', '-',
        't', 'y', 'p', 'e',
        0x10U, 'a', 'p', 'p', 'l', 'i', 'c', 'a', 't', 'i',
        'o', 'n', '/', 'j', 's', 'o', 'n',
        0x00U, 0x0eU, 'c', 'o', 'n', 't', 'e', 'n', 't', '-',
        'l', 'e', 'n', 'g', 't', 'h', 0x02U, '1', '1'
    };
    static const unsigned char increment_body[] = "{\"value\":9}";
    static const unsigned char trailer_block[] = {
        0x00U, 0x0aU,
        'x', '-', 'c', 'h', 'e', 'c', 'k', 's', 'u', 'm',
        0x04U, 't', 'e', 's', 't'
    };
    static const unsigned char extended_connect_block[] = {
        0x03U, 0x07U, 'C', 'O', 'N', 'N', 'E', 'C', 'T',
        0x87U,
        0x04U, 0x0aU, '/', 'w', 'e', 'b', 's', 'o', 'c', 'k', 'e', 't',
        0x01U, 0x09U, 'l', 'o', 'c', 'a', 'l', 'h', 'o', 's', 't',
        0x00U, 0x09U, ':', 'p', 'r', 'o', 't', 'o', 'c', 'o', 'l',
        0x09U, 'w', 'e', 'b', 's', 'o', 'c', 'k', 'e', 't'
    };
    static const unsigned char extended_ping[] = "ping";
    static const unsigned char extended_done[] = "done";
    static const unsigned char upload_block[] = {
        0x83U, 0x86U, 0x04U, 0x07U,
        '/', 'u', 'p', 'l', 'o', 'a', 'd',
        0x00U, 0x0eU, 'c', 'o', 'n', 't', 'e', 'n', 't', '-',
        'l', 'e', 'n', 'g', 't', 'h',
        0x07U, '2', '2', '0', '0', '0', '0', '9'
    };
    static const unsigned char oversized_upload_block[] = {
        0x83U, 0x86U, 0x04U, 0x07U,
        '/', 'u', 'p', 'l', 'o', 'a', 'd',
        0x00U, 0x0eU, 'c', 'o', 'n', 't', 'e', 'n', 't', '-',
        'l', 'e', 'n', 'g', 't', 'h',
        0x07U, '4', '0', '0', '0', '0', '0', '0'
    };
    static const size_t upload_size = 2200009U;
    struct http2_frame_parser parser;
    struct http2_hpack_decoder decoder;
    struct decoded_response decoded;
    unsigned char request_frame[128];
    unsigned char body[64];
    unsigned char large_body[80U * 1024U];
    size_t request_frame_size;
    size_t body_size = 0U;
    const unsigned char *selected = NULL;
    unsigned int selected_length = 0U;
    SSL_CTX *context = NULL;
    SSL *ssl = NULL;
    int client = -1;
    int result = -1;
    const char *stage = "initialize";
    memset(&parser, 0, sizeof(parser));
    memset(&decoder, 0, sizeof(decoder));
    memset(&decoded, 0, sizeof(decoded));
    if (http2_frame_parser_init(&parser) != 0 ||
        http2_hpack_decoder_init(
            &decoder, header_callback, &decoded, 4096U, 65536U) != 0)
        goto cleanup;
    stage = "connect";
    client = connect_client(port);
    context = SSL_CTX_new(TLS_client_method());
    if (client < 0 || context == NULL)
        goto cleanup;
    stage = "handshake";
    SSL_CTX_set_verify(context, SSL_VERIFY_NONE, NULL);
    if (SSL_CTX_set_min_proto_version(
            context, TLS1_2_VERSION) != 1 ||
        SSL_CTX_set_alpn_protos(
            context, alpn_h2, sizeof(alpn_h2) - 1U) != 0)
        goto cleanup;
    ssl = SSL_new(context);
    if (ssl == NULL || SSL_set_fd(ssl, client) != 1 ||
        SSL_connect(ssl) != 1)
        goto cleanup;
    stage = "preface";
    SSL_get0_alpn_selected(ssl, &selected, &selected_length);
    if (selected == NULL || selected_length != 2U ||
        memcmp(selected, "h2", 2U) != 0 ||
        SSL_write(
            ssl, preface, (int)(sizeof(preface) - 1U)) !=
            (int)(sizeof(preface) - 1U) ||
        send_frame(
            ssl, HTTP2_FRAME_TYPE_SETTINGS, 0U, 0U,
            NULL, 0U) != 0)
        goto cleanup;
    stage = "first request";
    request_frame_size = make_frame(
        request_frame, HTTP2_FRAME_TYPE_HEADERS,
        HTTP2_FRAME_FLAG_END_STREAM | HTTP2_FRAME_FLAG_END_HEADERS,
        1U, request_block, sizeof(request_block));
    if (request_frame_size == 0U ||
        SSL_write(
            ssl, request_frame, (int)request_frame_size) !=
            (int)request_frame_size)
        goto cleanup;
    stage = "first response";
    if (read_response(
            ssl, &parser, &decoder, &decoded, 1U,
            body, sizeof(body), &body_size) != 0 ||
        strcmp(decoded.status, "200") != 0 ||
        strcmp(decoded.content_type, "text/plain") != 0 ||
        body_size != 8U || memcmp(body, "hello-h2", 8U) != 0)
        goto cleanup;
    stage = "second request";
    request_frame_size = make_frame(
        request_frame, HTTP2_FRAME_TYPE_HEADERS,
        HTTP2_FRAME_FLAG_END_HEADERS, 3U,
        post_block, sizeof(post_block));
    if (request_frame_size == 0U ||
        SSL_write(
            ssl, request_frame, (int)request_frame_size) !=
            (int)request_frame_size ||
        send_frame(
            ssl, HTTP2_FRAME_TYPE_DATA,
            HTTP2_FRAME_FLAG_END_STREAM, 3U,
            post_body, sizeof(post_body) - 1U) != 0 ||
        read_response(
            ssl, &parser, &decoder, &decoded, 3U,
            body, sizeof(body), &body_size) != 0 ||
        strcmp(decoded.status, "200") != 0 ||
        strcmp(decoded.content_type, "application/json") != 0 ||
        body_size != sizeof(post_body) - 1U ||
        memcmp(body, post_body, sizeof(post_body) - 1U) != 0)
        goto cleanup;
    stage = "large request";
    request_frame_size = make_frame(
        request_frame, HTTP2_FRAME_TYPE_HEADERS,
        HTTP2_FRAME_FLAG_END_STREAM | HTTP2_FRAME_FLAG_END_HEADERS,
        5U, large_block, sizeof(large_block));
    if (request_frame_size == 0U ||
        SSL_write(
            ssl, request_frame, (int)request_frame_size) !=
            (int)request_frame_size ||
        (stage = "large response", 0) ||
        read_response(
            ssl, &parser, &decoder, &decoded, 5U,
            large_body, sizeof(large_body), &body_size) != 0 ||
        strcmp(decoded.status, "200") != 0 ||
        strcmp(decoded.content_type, "application/octet-stream") != 0 ||
        body_size != sizeof(large_body))
        goto cleanup;
    {
        size_t index;
        for (index = 0U; index < body_size; ++index) {
            if (large_body[index] != (unsigned char)(index & 0xffU))
                goto cleanup;
        }
    }
    stage = "schema request";
    request_frame_size = make_frame(
        request_frame, HTTP2_FRAME_TYPE_HEADERS,
        HTTP2_FRAME_FLAG_END_HEADERS, 7U,
        increment_block, sizeof(increment_block));
    if (request_frame_size == 0U ||
        SSL_write(
            ssl, request_frame, (int)request_frame_size) !=
            (int)request_frame_size ||
        send_frame(
            ssl, HTTP2_FRAME_TYPE_DATA,
            HTTP2_FRAME_FLAG_END_STREAM, 7U,
            increment_body, sizeof(increment_body) - 1U) != 0)
        goto cleanup;
    stage = "schema response";
    if (read_response(
            ssl, &parser, &decoder, &decoded, 7U,
            body, sizeof(body), &body_size) != 0 ||
        strcmp(decoded.status, "200") != 0 ||
        strcmp(decoded.content_type, "application/json") != 0 ||
        body_size != sizeof("{\"value\":10}") - 1U ||
        memcmp(body, "{\"value\":10}",
               sizeof("{\"value\":10}") - 1U) != 0)
        goto cleanup;
    stage = "upload request";
    request_frame_size = make_frame(
        request_frame, HTTP2_FRAME_TYPE_HEADERS,
        HTTP2_FRAME_FLAG_END_HEADERS, 9U,
        upload_block, sizeof(upload_block));
    if (request_frame_size == 0U ||
        SSL_write(
            ssl, request_frame, (int)request_frame_size) !=
            (int)request_frame_size)
        goto cleanup;
    {
        unsigned char upload_chunk[
            CONFIG_PKGTOOL_HTTP_SERVER_HTTP2_MAX_FRAME_SIZE];
        size_t offset = 0U;
        size_t index;
        for (index = 0U; index < sizeof(upload_chunk); ++index)
            upload_chunk[index] = (unsigned char)(index & 0xffU);
        while (offset < upload_size) {
            size_t take = upload_size - offset;
            int final;
            if (take > sizeof(upload_chunk))
                take = sizeof(upload_chunk);
            final = offset + take == upload_size;
            if (send_frame(
                    ssl, HTTP2_FRAME_TYPE_DATA,
                    final ? HTTP2_FRAME_FLAG_END_STREAM : 0U,
                    9U, upload_chunk, take) != 0)
                goto cleanup;
            offset += take;
        }
    }
    stage = "upload response";
    if (read_response(
            ssl, &parser, &decoder, &decoded, 9U,
            body, sizeof(body), &body_size) != 0 ||
        strcmp(decoded.status, "200") != 0 ||
        strcmp(decoded.content_type, "application/json") != 0 ||
        body_size != sizeof("{\"length\":2200009}") - 1U ||
        memcmp(body, "{\"length\":2200009}",
               sizeof("{\"length\":2200009}") - 1U) != 0)
        goto cleanup;
    stage = "oversized upload";
    request_frame_size = make_frame(
        request_frame, HTTP2_FRAME_TYPE_HEADERS,
        HTTP2_FRAME_FLAG_END_HEADERS, 11U,
        oversized_upload_block, sizeof(oversized_upload_block));
    if (request_frame_size == 0U ||
        SSL_write(
            ssl, request_frame, (int)request_frame_size) !=
            (int)request_frame_size ||
        read_response(
            ssl, &parser, &decoder, &decoded, 11U,
            body, sizeof(body), &body_size) != 0 ||
        strcmp(decoded.status, "413") != 0 ||
        body_size != sizeof("Payload Too Large") - 1U ||
        memcmp(body, "Payload Too Large",
               sizeof("Payload Too Large") - 1U) != 0)
        goto cleanup;
    stage = "post-rejection request";
    request_frame_size = make_frame(
        request_frame, HTTP2_FRAME_TYPE_HEADERS,
        HTTP2_FRAME_FLAG_END_STREAM | HTTP2_FRAME_FLAG_END_HEADERS,
        13U, request_block, sizeof(request_block));
    if (request_frame_size == 0U ||
        SSL_write(
            ssl, request_frame, (int)request_frame_size) !=
            (int)request_frame_size ||
        read_response(
            ssl, &parser, &decoder, &decoded, 13U,
            body, sizeof(body), &body_size) != 0 ||
        strcmp(decoded.status, "200") != 0 ||
        body_size != 8U || memcmp(body, "hello-h2", 8U) != 0)
        goto cleanup;
    stage = "trailer request headers";
    request_frame_size = make_frame(
        request_frame, HTTP2_FRAME_TYPE_HEADERS,
        HTTP2_FRAME_FLAG_END_HEADERS, 15U,
        post_block, sizeof(post_block));
    if (request_frame_size == 0U ||
        SSL_write(
            ssl, request_frame, (int)request_frame_size) !=
            (int)request_frame_size ||
        send_frame(
            ssl, HTTP2_FRAME_TYPE_DATA, 0U, 15U,
            post_body, sizeof(post_body) - 1U) != 0)
        goto cleanup;
    stage = "trailer block";
    request_frame_size = make_frame(
        request_frame, HTTP2_FRAME_TYPE_HEADERS,
        HTTP2_FRAME_FLAG_END_STREAM | HTTP2_FRAME_FLAG_END_HEADERS,
        15U, trailer_block, sizeof(trailer_block));
    if (request_frame_size == 0U ||
        SSL_write(
            ssl, request_frame, (int)request_frame_size) !=
            (int)request_frame_size)
        goto cleanup;
    stage = "trailer response";
    if (read_response(
            ssl, &parser, &decoder, &decoded, 15U,
            body, sizeof(body), &body_size) != 0 ||
        strcmp(decoded.status, "200") != 0 ||
        body_size != sizeof(post_body) - 1U ||
        memcmp(body, post_body, sizeof(post_body) - 1U) != 0)
        goto cleanup;
    stage = "multiplexed requests";
    {
        unsigned char multiplex_frames[128];
        struct multiplex_response first_response;
        struct multiplex_response second_response;
        size_t first_size = make_frame(
            multiplex_frames, HTTP2_FRAME_TYPE_HEADERS,
            HTTP2_FRAME_FLAG_END_STREAM |
                HTTP2_FRAME_FLAG_END_HEADERS,
            17U, request_block, sizeof(request_block));
        size_t second_size = make_frame(
            multiplex_frames + first_size, HTTP2_FRAME_TYPE_HEADERS,
            HTTP2_FRAME_FLAG_END_STREAM |
                HTTP2_FRAME_FLAG_END_HEADERS,
            19U, request_block, sizeof(request_block));
        if (first_size == 0U || second_size == 0U ||
            SSL_write(
                ssl, multiplex_frames,
                (int)(first_size + second_size)) !=
                (int)(first_size + second_size))
            goto cleanup;
        stage = "multiplexed responses";
        if (read_two_responses(
                ssl, &parser, &decoder, 17U, 19U,
                &first_response, &second_response) != 0 ||
            strcmp(first_response.decoded.status, "200") != 0 ||
            first_response.body_size != 8U ||
            memcmp(first_response.body, "hello-h2", 8U) != 0 ||
            strcmp(second_response.decoded.status, "200") != 0 ||
            second_response.body_size != 8U ||
            memcmp(second_response.body, "hello-h2", 8U) != 0) {
            goto cleanup;
        }
    }
    stage = "response trailers";
    request_frame_size = make_frame(
        request_frame, HTTP2_FRAME_TYPE_HEADERS,
        HTTP2_FRAME_FLAG_END_STREAM | HTTP2_FRAME_FLAG_END_HEADERS,
        21U, trailers_block, sizeof(trailers_block));
    if (request_frame_size == 0U ||
        SSL_write(
            ssl, request_frame, (int)request_frame_size) !=
            (int)request_frame_size ||
        read_response(
            ssl, &parser, &decoder, &decoded, 21U,
            body, sizeof(body), &body_size) != 0 ||
        strcmp(decoded.status, "200") != 0 ||
        body_size != sizeof("trailer-body") - 1U ||
        memcmp(body, "trailer-body",
               sizeof("trailer-body") - 1U) != 0 ||
        decoded.in_trailers != 1 ||
        strcmp(decoded.trailer_name, "x-trailer-ok") != 0 ||
        strcmp(decoded.trailer_value, "yes") != 0)
        goto cleanup;
    stage = "schema response trailers";
    request_frame_size = make_frame(
        request_frame, HTTP2_FRAME_TYPE_HEADERS,
        HTTP2_FRAME_FLAG_END_STREAM | HTTP2_FRAME_FLAG_END_HEADERS,
        23U, schema_trailer_block, sizeof(schema_trailer_block));
    if (request_frame_size == 0U ||
        SSL_write(
            ssl, request_frame, (int)request_frame_size) !=
            (int)request_frame_size ||
        read_response(
            ssl, &parser, &decoder, &decoded, 23U,
            body, sizeof(body), &body_size) != 0 ||
        strcmp(decoded.status, "200") != 0 ||
        body_size != sizeof("{\"value\":7}") - 1U ||
        memcmp(body, "{\"value\":7}",
               sizeof("{\"value\":7}") - 1U) != 0 ||
        decoded.in_trailers != 1 ||
        strcmp(decoded.trailer_name, "x-schema-trailer") != 0 ||
        strcmp(decoded.trailer_value, "schema-yes") != 0)
        goto cleanup;
    stage = "extended CONNECT tunnel";
    {
        unsigned char frames[256];
        size_t used = make_frame(
            frames, HTTP2_FRAME_TYPE_HEADERS,
            HTTP2_FRAME_FLAG_END_HEADERS, 25U,
            extended_connect_block, sizeof(extended_connect_block));
        size_t ping_size = used == 0U ? 0U : make_frame(
            frames + used,
            HTTP2_FRAME_TYPE_DATA, 0U, 25U,
            extended_ping, sizeof(extended_ping) - 1U);
        size_t done_size = ping_size == 0U ? 0U : make_frame(
            frames + used + ping_size,
            HTTP2_FRAME_TYPE_DATA, HTTP2_FRAME_FLAG_END_STREAM, 25U,
            extended_done, sizeof(extended_done) - 1U);
        size_t total = used + ping_size + done_size;
        suppress_window_updates = true;
        if (used == 0U || ping_size == 0U || done_size == 0U ||
            SSL_write(ssl, frames, (int)total) != (int)total ||
            read_response(
                ssl, &parser, &decoder, &decoded, 25U,
                body, sizeof(body), &body_size) != 0 ||
            strcmp(decoded.status, "200") != 0 ||
            body_size != sizeof("pingdonebye") - 1U ||
            memcmp(body, "pingdonebye", sizeof("pingdonebye") - 1U) != 0)
        {
            suppress_window_updates = false;
            goto cleanup;
        }
        suppress_window_updates = false;
    }
    stage = "server push";
    request_frame_size = make_frame(
        request_frame, HTTP2_FRAME_TYPE_HEADERS,
        HTTP2_FRAME_FLAG_END_STREAM | HTTP2_FRAME_FLAG_END_HEADERS,
        27U, push_request_block, sizeof(push_request_block));
    {
        struct multiplex_response parent_response;
        struct multiplex_response pushed_response;
        if (request_frame_size == 0U ||
            SSL_write(
                ssl, request_frame, (int)request_frame_size) !=
                (int)request_frame_size ||
            read_two_responses(
                ssl, &parser, &decoder, 27U, 2U,
                &parent_response, &pushed_response) != 0 ||
            strcmp(parent_response.decoded.status, "200") != 0 ||
            parent_response.body_size != sizeof("push-parent") - 1U ||
            memcmp(
                parent_response.body, "push-parent",
                sizeof("push-parent") - 1U) != 0 ||
            strcmp(pushed_response.decoded.status, "200") != 0 ||
            pushed_response.body_size != sizeof("pushed-body") - 1U ||
            memcmp(
                pushed_response.body, "pushed-body",
                sizeof("pushed-body") - 1U) != 0) {
            fprintf(
                stderr,
                "server push parent=%s/%zu pushed=%s/%zu\n",
                parent_response.decoded.status,
                parent_response.body_size,
                pushed_response.decoded.status,
                pushed_response.body_size);
            goto cleanup;
        }
    }
    stage = "server push disabled";
    request_frame_size = make_frame(
        request_frame, HTTP2_FRAME_TYPE_HEADERS,
        HTTP2_FRAME_FLAG_END_STREAM | HTTP2_FRAME_FLAG_END_HEADERS,
        29U, push_request_block, sizeof(push_request_block));
    if (send_frame(
            ssl, HTTP2_FRAME_TYPE_SETTINGS, 0U, 0U,
            disable_push_setting, sizeof(disable_push_setting)) != 0 ||
        request_frame_size == 0U ||
        SSL_write(
            ssl, request_frame, (int)request_frame_size) !=
            (int)request_frame_size ||
        read_response(
            ssl, &parser, &decoder, &decoded, 29U,
            body, sizeof(body), &body_size) != 0 ||
        strcmp(decoded.status, "200") != 0 ||
        body_size != sizeof("push-parent") - 1U ||
        memcmp(
            body, "push-parent", sizeof("push-parent") - 1U) != 0)
        goto cleanup;
    result = 0;

cleanup:
    if (result != 0) {
        fprintf(stderr, "https_h2 request stage: %s\n", stage);
        fprintf(stderr, "https_h2 client stage: %s\n",
                client_failure_stage);
        ERR_print_errors_fp(stderr);
    }
    (void)http2_hpack_decoder_release(&decoder);
    (void)http2_frame_parser_release(&parser);
    if (ssl != NULL) {
        (void)SSL_shutdown(ssl);
        SSL_free(ssl);
    }
    SSL_CTX_free(context);
    if (client >= 0)
        (void)close(client);
    return result;
}

/**
 * @brief Runs the real-loopback ALPN h2 smoke.
 *
 * @return 0 on success; 1 on failure.
 */
int main(void) {
    char certificate_path[] = "/tmp/pkgtool-h2-cert-XXXXXX";
    char private_key_path[] = "/tmp/pkgtool-h2-key-XXXXXX";
    struct http_server server_storage;
    struct http_server *server = &server_storage;
    struct http_route *connection;
    struct http_route *push_parent_connection;
    struct http_route *pushed_connection;
    struct http_route *echo_connection;
    struct http_route *large_connection;
    struct http_route *trailers_connection;
    struct pkgtool_http_field_rule request_fields[2];
    struct pkgtool_http_field_rule response_fields[2];
    struct pkgtool_http_field_rule upload_request_fields[2];
    struct pkgtool_http_field_rule upload_response_fields[2];
    struct pkgtool_http_field_rule trailer_request_fields[1];
    struct pkgtool_http_field_rule trailer_response_fields[3];
    struct pkgtool_http_registration registration;
    struct pkgtool_http_registration upload_registration;
    struct pkgtool_http_registration trailer_registration;
    struct http_extended_connect_registration extended_connect_registration;
    uint16_t port = 0U;
    int certificate_fd = -1;
    int key_fd = -1;
    int initialized = 0;
    int exit_code = 1;
    (void)signal(SIGPIPE, SIG_IGN);
    certificate_fd = mkstemp(certificate_path);
    key_fd = mkstemp(private_key_path);
    if (certificate_fd < 0 || key_fd < 0 ||
        generate_certificate(
            certificate_path, private_key_path) != 0) {
        fail("certificate generation", __LINE__);
        goto cleanup;
    }
    (void)close(certificate_fd);
    (void)close(key_fd);
    certificate_fd = -1;
    key_fd = -1;
    if (http_server_init(server, "https-h2-smoke") != 0) {
        fail("server init", __LINE__);
        goto cleanup;
    }
    initialized = 1;
    if (pkgtool_http_field_rule_init(&request_fields[0]) != 0 ||
        pkgtool_http_field_rule_init(&request_fields[1]) != 0 ||
        pkgtool_http_field_rule_init(&response_fields[0]) != 0 ||
        pkgtool_http_field_rule_init(&response_fields[1]) != 0 ||
        pkgtool_http_field_rule_init(&upload_request_fields[0]) != 0 ||
        pkgtool_http_field_rule_init(&upload_request_fields[1]) != 0 ||
        pkgtool_http_field_rule_init(&upload_response_fields[0]) != 0 ||
        pkgtool_http_field_rule_init(&upload_response_fields[1]) != 0 ||
        pkgtool_http_field_rule_init(&trailer_request_fields[0]) != 0 ||
        pkgtool_http_field_rule_init(&trailer_response_fields[0]) != 0 ||
        pkgtool_http_field_rule_init(&trailer_response_fields[1]) != 0 ||
        pkgtool_http_field_rule_init(&trailer_response_fields[2]) != 0 ||
        pkgtool_http_field_rule_set_request(
            &request_fields[0], "value", "int", "JSON", 1) != 0 ||
        pkgtool_http_field_rule_set_response(
            &response_fields[0], "value", "int",
            offsetof(struct increment_response, value), 0U) != 0 ||
        pkgtool_http_field_rule_set_request(
            &upload_request_fields[0],
            "file", "http_file", "BODY", 1) != 0 ||
        pkgtool_http_field_rule_set_response(
            &upload_response_fields[0], "length", "int",
            offsetof(struct upload_response, length), 0U) != 0 ||
        pkgtool_http_field_rule_set_response(
            &trailer_response_fields[0], "value", "int",
            offsetof(struct trailer_metadata_response, value), 0U) != 0 ||
        pkgtool_http_field_rule_set_response(
            &trailer_response_fields[1], "trailers", "http_trailer",
            offsetof(struct trailer_metadata_response, trailers), 0U) != 0 ||
        pkgtool_http_registration_init(
            &registration, "POST", "/inc",
            request_fields, response_fields,
            sizeof(struct increment_response),
            increment_handler, increment_end_handler) != 0 ||
        pkgtool_http_registration_init(
            &upload_registration, "POST", "/upload",
            upload_request_fields, upload_response_fields,
            sizeof(struct upload_response),
            upload_handler, increment_end_handler) != 0 ||
        pkgtool_http_registration_init(
            &trailer_registration, "GET", "/trailin",
            trailer_request_fields, trailer_response_fields,
            sizeof(struct trailer_metadata_response),
            trailer_metadata_handler,
            trailer_metadata_end_handler) != 0 ||
        http_extended_connect_registration_init(
            &extended_connect_registration, "/websocket",
            "websocket", extended_connect_handler, server) != 0 ||
        http_server_register(server, &registration) != 0 ||
        http_server_register(server, &upload_registration) != 0 ||
        http_server_register(server, &trailer_registration) != 0 ||
        http_server_register_extended_connect(
            server, &extended_connect_registration) != 0) {
        fail("schema registration", __LINE__);
        goto cleanup;
    }
    if (http_server_set_bind_address(server, "127.0.0.1") != 0 ||
        http_server_set_file_upload_limit(
            server, 3U * 1024U * 1024U) != 0 ||
        http_server_enable_tls(
            server, certificate_path, private_key_path) != 0 ||
        http_server_enable_http2_cleartext(server) == 0 ||
        http_server_enable_http2(server) != 0 ||
        http_server_enable_http2(server) != 0 ||
        !http_server_http2_enabled(server) ||
        http_server_start(server, &port) != 0 || port == 0U) {
        fail("server start", __LINE__);
        goto cleanup;
    }
    connection = http_server_route_request(
        server, h2_hook, "/h2", "GET", NULL);
    push_parent_connection = http_server_route_request(
        server, push_parent_hook, "/push", "GET", server);
    pushed_connection = http_server_route_request(
        server, pushed_hook, "/pushed", "GET", NULL);
    echo_connection = http_server_route_request(
        server, echo_hook, "/echo", "POST", NULL);
    large_connection = http_server_route_request(
        server, large_hook, "/large", "GET", NULL);
    trailers_connection = http_server_route_request(
        server, trailer_hook, "/trailers", "GET", NULL);
    if (connection == NULL ||
        push_parent_connection == NULL || pushed_connection == NULL ||
        echo_connection == NULL ||
        large_connection == NULL || trailers_connection == NULL ||
        request_h2(port) != 0 ||
        wait_for_idle(server) != 0) {
        fail("HTTP/2 request", __LINE__);
        goto cleanup;
    }
    if (http_server_stop(server) != 0 ||
        http_server_release(server) != 0) {
        fail("server release", __LINE__);
        goto cleanup;
    }
    initialized = 0;
    exit_code = 0;

cleanup:
    if (initialized) {
        if (http_server_get_started(server))
            (void)http_server_stop_force(server);
        (void)http_server_release(server);
    }
    if (certificate_fd >= 0)
        (void)close(certificate_fd);
    if (key_fd >= 0)
        (void)close(key_fd);
    (void)unlink(certificate_path);
    (void)unlink(private_key_path);
    return exit_code;
}
