/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http_tls_context.h
 * @brief Defines one OpenSSL server context shared by one HTTP server.
 * @note The context owns certificate paths and the TLS server configuration.
 */
#ifndef _HTTP_TLS_CONTEXT_H_
#define _HTTP_TLS_CONTEXT_H_

#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#include <openssl/err.h>
#include <openssl/ssl.h>

#include "../config/pkgtool_http_server_config.h"
#include "http_protocol_registry.h"

struct http_tls_context {
    SSL_CTX *ssl_context;
    char certificate_path[CONFIG_PKGTOOL_HTTP_SERVER_TLS_PATH_CAPACITY];
    char private_key_path[CONFIG_PKGTOOL_HTTP_SERVER_TLS_PATH_CAPACITY];
    struct http_protocol_registry *protocol_registry;
    unsigned char alpn_wire[
        CONFIG_PKGTOOL_HTTP_SERVER_ALPN_WIRE_CAPACITY];
    unsigned int alpn_wire_size;
    bool configured;
    bool initialized;
};

/**
 * @brief Builds the persistent server-preference ALPN wire list.
 *
 * @param this TLS context.
 * @return 0 on success; -1 for invalid/oversized provider names.
 *
 * @note OpenSSL may retain the selected pointer beyond the callback, so the
 *       wire list belongs to the TLS context rather than the callback stack.
 */
static inline int http_tls_context_build_alpn_wire(
    struct http_tls_context *this) {
    size_t index;
    size_t supported_size = 0U;
    if (this == NULL || this->protocol_registry == NULL)
        return -1;
    for (index = http_protocol_registry_count(this->protocol_registry);
         index > 0U; --index) {
        const struct http_protocol_provider *provider =
            http_protocol_registry_get(this->protocol_registry, index - 1U);
        const char *name = provider == NULL ? "" :
            http_protocol_provider_get_alpn_name(provider);
        size_t length = strlen(name);
        if (length == 0U)
            continue;
        if (length > 255U ||
            supported_size + 1U + length > sizeof(this->alpn_wire))
            return -1;
        this->alpn_wire[supported_size++] = (unsigned char)length;
        memcpy(this->alpn_wire + supported_size, name, length);
        supported_size += length;
    }
    this->alpn_wire_size = (unsigned int)supported_size;
    return supported_size == 0U ? -1 : 0;
}

/**
 * @brief Selects one supported ALPN protocol from the client list.
 *
 * @param ssl OpenSSL handshake object.
 * @param out Selected protocol bytes.
 * @param out_length Selected byte count.
 * @param input Client protocol wire list.
 * @param input_length Client wire byte count.
 * @param argument Owning TLS context.
 * @return OpenSSL ALPN selection result.
 *
 * @note Only http/1.1 is currently registered. A client offering h2 without
 *       http/1.1 fails the handshake instead of entering the wrong parser.
 */
static inline int http_tls_context_alpn_select_callback(
    SSL *ssl, const unsigned char **out, unsigned char *out_length,
    const unsigned char *input, unsigned int input_length, void *argument) {
    struct http_tls_context *context = argument;
    int selected;
    (void)ssl;
    if (out == NULL || out_length == NULL ||
        input == NULL || input_length == 0U || context == NULL ||
        context->alpn_wire_size == 0U)
        return SSL_TLSEXT_ERR_ALERT_FATAL;
    selected = SSL_select_next_proto(
        (unsigned char **)out, out_length,
        context->alpn_wire, context->alpn_wire_size,
        input, input_length);
    return selected == OPENSSL_NPN_NEGOTIATED
        ? SSL_TLSEXT_ERR_OK : SSL_TLSEXT_ERR_ALERT_FATAL;
}

/**
 * @brief Sets the borrowed protocol registry used for ALPN selection.
 *
 * @param this TLS context.
 * @param registry Registry; must not be NULL.
 * @return 0 on success; -1 for invalid/initialized state.
 */
static inline int http_tls_context_set_protocol_registry(
    struct http_tls_context *this,
    struct http_protocol_registry *registry) {
    if (this == NULL || registry == NULL || this->initialized)
        return -1;
    this->protocol_registry = registry;
    return 0;
}

/**
 * @brief Copies one TLS filesystem path with exact-capacity rejection.
 *
 * @param target Destination path buffer.
 * @param capacity Destination capacity.
 * @param value Source path; must not be empty.
 *
 * @return Returns 0 on success; -1 for invalid or oversized input.
 *
 * @note The path is copied as configuration metadata and is not opened here.
 */
static inline int http_tls_context_copy_path(
    struct http_tls_context *this, char *target, size_t capacity,
    const char *value) {
    size_t length;
    (void)this;
    if (target == NULL || value == NULL || capacity == 0U || value[0] == '\0')
        return -1;
    length = strlen(value);
    if (length >= capacity)
        return -1;
    memcpy(target, value, length + 1U);
    return 0;
}

/**
 * @brief Returns whether TLS was configured for the server.
 *
 * @param this Context; may be NULL.
 *
 * @return Returns true when certificate and key paths are configured.
 *
 * @note Read-only accessor.
 */
static inline bool http_tls_context_is_configured(struct http_tls_context *this) {
    return this != NULL && this->configured;
}

/**
 * @brief Returns the configured certificate-chain path.
 *
 * @param this Context; may be NULL.
 *
 * @return Returns a read-only path or an empty string.
 *
 * @note Read-only accessor.
 */
static inline const char *http_tls_context_get_certificate_path(struct http_tls_context *this) {
    return this == NULL ? "" : this->certificate_path;
}

/**
 * @brief Returns the configured private-key path.
 *
 * @param this Context; may be NULL.
 *
 * @return Returns a read-only path or an empty string.
 *
 * @note Read-only accessor.
 */
static inline const char *http_tls_context_get_private_key_path(struct http_tls_context *this) {
    return this == NULL ? "" : this->private_key_path;
}

/**
 * @brief Returns the initialized OpenSSL server context.
 *
 * @param this TLS context; must not be NULL.
 *
 * @return Returns the SSL_CTX pointer or NULL when TLS is disabled.
 *
 * @note The server owns the returned context.
 */
static inline SSL_CTX *http_tls_context_get_ssl_context(struct http_tls_context *this) {
    return this->ssl_context;
}

/**
 * @brief Configures certificate and private-key paths without loading them.
 *
 * @param this TLS context; must not be NULL.
 * @param certificate_path PEM certificate chain path.
 * @param private_key_path PEM private-key path.
 *
 * @return Returns 0 on success; -1 for invalid input or initialized state.
 *
 * @note TLS files are loaded by http_tls_context_init during server start.
 */
static inline int http_tls_context_configure(struct http_tls_context *this,
                                             const char *certificate_path,
                                             const char *private_key_path) {
    if (this == NULL || this->initialized ||
        http_tls_context_copy_path(this, this->certificate_path,
                                   sizeof(this->certificate_path),
                                   certificate_path) != 0 ||
        http_tls_context_copy_path(this, this->private_key_path,
                                   sizeof(this->private_key_path),
                                   private_key_path) != 0) {
        return -1;
    }
    this->configured = true;
    return 0;
}

/**
 * @brief Loads the configured certificate chain and private key.
 *
 * @param this TLS context; must not be NULL.
 *
 * @return Returns 0 when disabled or loaded; -1 for invalid state or OpenSSL failure.
 *
 * @note TLS 1.2 is the minimum accepted protocol; TLS 1.3 remains enabled.
 */
static inline int http_tls_context_init(struct http_tls_context *this) {
    SSL_CTX *ssl_context;
    if (this == NULL)
        return -1;
    if (!this->configured)
        return 0;
    if (this->initialized ||
        http_tls_context_build_alpn_wire(this) != 0)
        return -1;
    ssl_context = SSL_CTX_new(TLS_server_method());
    if (ssl_context == NULL)
        return -1;
    SSL_CTX_set_alpn_select_cb(
        ssl_context, http_tls_context_alpn_select_callback,
        this);
    if (SSL_CTX_set_min_proto_version(ssl_context, TLS1_2_VERSION) != 1 ||
        SSL_CTX_use_certificate_chain_file(ssl_context, this->certificate_path) != 1 ||
        SSL_CTX_use_PrivateKey_file(ssl_context, this->private_key_path, SSL_FILETYPE_PEM) != 1 ||
        SSL_CTX_check_private_key(ssl_context) != 1) {
        SSL_CTX_free(ssl_context);
        ERR_clear_error();
        return -1;
    }
#ifdef SSL_OP_NO_COMPRESSION
    (void)SSL_CTX_set_options(ssl_context, SSL_OP_NO_COMPRESSION);
#endif
#ifdef SSL_OP_NO_RENEGOTIATION
    (void)SSL_CTX_set_options(ssl_context, SSL_OP_NO_RENEGOTIATION);
#endif
    (void)SSL_CTX_set_mode(ssl_context,
                           SSL_MODE_ACCEPT_MOVING_WRITE_BUFFER | SSL_MODE_ENABLE_PARTIAL_WRITE);
    this->ssl_context = ssl_context;
    this->initialized = true;
    return 0;
}

/**
 * @brief Releases the OpenSSL server context.
 *
 * @param this TLS context; must not be NULL.
 *
 * @return Always returns 0.
 *
 * @note All accepted TLS sessions must already be released.
 */
static inline int http_tls_context_release(struct http_tls_context *this) {
    if (this == NULL)
        return -1;
    SSL_CTX_free(this->ssl_context);
    this->ssl_context = NULL;
    memset(this->alpn_wire, 0, sizeof(this->alpn_wire));
    this->alpn_wire_size = 0U;
    this->initialized = false;
    this->protocol_registry = NULL;
    return 0;
}

#endif
