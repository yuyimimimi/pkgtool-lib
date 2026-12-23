/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http_tls_session.h
 * @brief Defines one accepted OpenSSL TLS session over a pkgtool.network byte stream.
 * @note Memory BIOs adapt TLS records to network callback input and TCP send output.
 */
#ifndef _HTTP_TLS_SESSION_H_
#define _HTTP_TLS_SESSION_H_

#include <limits.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#include <openssl/err.h>
#include <openssl/ssl.h>

#include "pkgtool_network_port_0.1.0.h"

#include "../config/pkgtool_http_server_config.h"
#include "http_tls_context.h"

struct http_tls_session {
    SSL *ssl;
    bool handshake_complete;
    bool initialized;
};

/**
 * @brief Flushes pending TLS records through the network byte-stream handle.
 *
 * @param this TLS session; must not be NULL.
 * @param network_connection Active TCP connection.
 *
 * @return Returns 0 on success; -1 for invalid state or network failure.
 *
 * @note Called after handshake, read, and write operations.
 */
static inline int http_tls_session_flush(struct http_tls_session *this,
                                         struct connection_record *network_connection) {
    unsigned char output[CONFIG_PKGTOOL_HTTP_SERVER_TLS_IO_CAPACITY];
    BIO *write_bio;
    if (this == NULL || this->ssl == NULL || network_connection == NULL)
        return -1;
    write_bio = SSL_get_wbio(this->ssl);
    while (write_bio != NULL && BIO_ctrl_pending(write_bio) != 0U) {
        int size = BIO_read(write_bio, output, (int)sizeof(output));
        if (size <= 0 ||
            pkgtool_network_TCP_send(network_connection, output, (size_t)size, NULL) != 0) {
            return -1;
        }
    }
    return write_bio == NULL ? -1 : 0;
}

/**
 * @brief Advances the server-side TLS handshake.
 *
 * @param this TLS session; must not be NULL.
 * @param network_connection Active TCP connection.
 *
 * @return Returns 1 when complete; 0 when more input is needed; -1 on failure.
 *
 * @note Pending handshake output is flushed before returning.
 */
static inline int http_tls_session_handshake(struct http_tls_session *this,
                                             struct connection_record *network_connection) {
    int result;
    int error;
    if (this == NULL || this->ssl == NULL || network_connection == NULL)
        return -1;
    if (this->handshake_complete)
        return 1;
    result = SSL_do_handshake(this->ssl);
    error = result == 1 ? SSL_ERROR_NONE : SSL_get_error(this->ssl, result);
    if (http_tls_session_flush(this, network_connection) != 0)
        return -1;
    if (result == 1) {
        this->handshake_complete = true;
        return 1;
    }
    if (error == SSL_ERROR_WANT_READ || error == SSL_ERROR_WANT_WRITE)
        return 0;
    ERR_clear_error();
    return -1;
}

/**
 * @brief Reads the ALPN protocol selected during the TLS handshake.
 *
 * @param this TLS session.
 * @param protocol Output borrowed protocol bytes; may be NULL.
 * @param length Output protocol byte count; may be NULL.
 * @return 1 when a protocol was selected; 0 when no ALPN was negotiated;
 *         -1 for invalid input.
 */
static inline int http_tls_session_get_alpn_protocol(
    struct http_tls_session *this, const unsigned char **protocol,
    unsigned int *length) {
    const unsigned char *selected = NULL;
    unsigned int selected_length = 0U;
    if (protocol != NULL)
        *protocol = NULL;
    if (length != NULL)
        *length = 0U;
    if (this == NULL || this->ssl == NULL || !this->handshake_complete)
        return -1;
    SSL_get0_alpn_selected(
        this->ssl, &selected, &selected_length);
    if (protocol != NULL)
        *protocol = selected;
    if (length != NULL)
        *length = selected_length;
    return selected != NULL && selected_length != 0U ? 1 : 0;
}

/**
 * @brief Initializes one accepted TLS session from a server context.
 *
 * @param this TLS session; must not be NULL.
 * @param context Initialized TLS server context.
 *
 * @return Returns 0 on success; -1 for invalid input or allocation failure.
 *
 * @note BIO ownership transfers to SSL after SSL_set_bio succeeds.
 */
static inline int http_tls_session_init(struct http_tls_session *this,
                                        struct http_tls_context *context) {
    SSL *ssl;
    BIO *read_bio;
    BIO *write_bio;
    if (this == NULL || context == NULL || http_tls_context_get_ssl_context(context) == NULL)
        return -1;
    memset(this, 0, sizeof(*this));
    ssl = SSL_new(http_tls_context_get_ssl_context(context));
    if (ssl == NULL)
        return -1;
    read_bio = BIO_new(BIO_s_mem());
    write_bio = BIO_new(BIO_s_mem());
    if (read_bio == NULL || write_bio == NULL) {
        BIO_free(read_bio);
        BIO_free(write_bio);
        SSL_free(ssl);
        return -1;
    }
    SSL_set_bio(ssl, read_bio, write_bio);
    SSL_set_accept_state(ssl);
    this->ssl = ssl;
    this->initialized = true;
    return 0;
}

/**
 * @brief Feeds encrypted network bytes into the TLS engine.
 *
 * @param this TLS session; must not be NULL.
 * @param network_connection Active TCP connection.
 * @param data Encrypted bytes.
 * @param size Encrypted byte count.
 *
 * @return Returns 1 after the handshake is complete; 0 when more input is needed;
 *         -1 for invalid input or TLS failure.
 *
 * @note Handshake records produced by the feed are flushed immediately.
 */
static inline int http_tls_session_feed(struct http_tls_session *this,
                                        struct connection_record *network_connection,
                                        const void *data, size_t size) {
    BIO *read_bio;
    int written;
    if (this == NULL || this->ssl == NULL || network_connection == NULL || data == NULL ||
        size == 0U || size > (size_t)INT_MAX) {
        return -1;
    }
    read_bio = SSL_get_rbio(this->ssl);
    written = read_bio == NULL ? -1 : BIO_write(read_bio, data, (int)size);
    if (written != (int)size)
        return -1;
    return http_tls_session_handshake(this, network_connection);
}

/**
 * @brief Reads one decrypted application-data chunk.
 *
 * @param this TLS session with a completed handshake.
 * @param network_connection Active TCP connection.
 * @param output Plaintext destination.
 * @param capacity Destination capacity.
 * @param output_size Output plaintext byte count.
 *
 * @return Returns 1 for plaintext; 0 when more input is needed; -1 on failure.
 *
 * @note The function never blocks; memory-BIO state controls readiness.
 */
static inline int http_tls_session_read(struct http_tls_session *this,
                                        struct connection_record *network_connection, void *output,
                                        size_t capacity, size_t *output_size) {
    int result;
    int error;
    if (output_size != NULL)
        *output_size = 0U;
    if (this == NULL || this->ssl == NULL || network_connection == NULL || output == NULL ||
        capacity == 0U || capacity > (size_t)INT_MAX || !this->handshake_complete) {
        return -1;
    }
    result = SSL_read(this->ssl, output, (int)capacity);
    error = result > 0 ? SSL_ERROR_NONE : SSL_get_error(this->ssl, result);
    if (http_tls_session_flush(this, network_connection) != 0)
        return -1;
    if (result > 0) {
        if (output_size != NULL)
            *output_size = (size_t)result;
        return 1;
    }
    if (error == SSL_ERROR_WANT_READ || error == SSL_ERROR_WANT_WRITE ||
        error == SSL_ERROR_ZERO_RETURN) {
        ERR_clear_error();
        return 0;
    }
    ERR_clear_error();
    return -1;
}

/**
 * @brief Encrypts and sends one application-data buffer.
 *
 * @param this TLS session with a completed handshake.
 * @param network_connection Active TCP connection.
 * @param data Plaintext bytes.
 * @param size Plaintext byte count.
 *
 * @return Returns 0 when all bytes are sent; -1 on invalid input or TLS failure.
 *
 * @note Partial SSL_write calls are retried after flushing pending records.
 */
static inline int http_tls_session_write(struct http_tls_session *this,
                                         struct connection_record *network_connection,
                                         const void *data, size_t size) {
    const unsigned char *bytes = data;
    size_t sent = 0U;
    size_t retries = 0U;
    if (this == NULL || this->ssl == NULL || network_connection == NULL ||
        (data == NULL && size != 0U) || !this->handshake_complete) {
        return -1;
    }
    while (sent < size) {
        size_t remaining = size - sent;
        int chunk = remaining > (size_t)INT_MAX ? INT_MAX : (int)remaining;
        int result = SSL_write(this->ssl, bytes + sent, chunk);
        int error = result > 0 ? SSL_ERROR_NONE : SSL_get_error(this->ssl, result);
        if (http_tls_session_flush(this, network_connection) != 0)
            return -1;
        if (result > 0) {
            sent += (size_t)result;
            retries = 0U;
        } else if ((error == SSL_ERROR_WANT_READ || error == SSL_ERROR_WANT_WRITE) &&
                   retries < CONFIG_PKGTOOL_HTTP_SERVER_TLS_RETRY_LIMIT) {
            retries += 1U;
        } else {
            ERR_clear_error();
            return -1;
        }
    }
    return 0;
}

/**
 * @brief Releases one TLS session and its memory BIOs.
 *
 * @param this TLS session; must not be NULL.
 *
 * @return Always returns 0.
 *
 * @note Does not close the underlying network connection.
 */
static inline int http_tls_session_release(struct http_tls_session *this) {
    if (this == NULL)
        return -1;
    SSL_free(this->ssl);
    this->ssl = NULL;
    this->handshake_complete = false;
    this->initialized = false;
    return 0;
}

#endif
