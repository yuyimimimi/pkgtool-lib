/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http_protocol_provider.h
 * @brief Defines one injected HTTP protocol adapter.
 * @note Provider objects are caller-owned and borrowed by the server registry.
 */
#ifndef HTTP_PROTOCOL_PROVIDER_H
#define HTTP_PROTOCOL_PROVIDER_H

#include <stddef.h>
#include <string.h>

#include "../config/pkgtool_http_server_config.h"

struct http_server;
struct http_session;

enum http_protocol_family {
    HTTP_PROTOCOL_HTTP1 = 1,
    HTTP_PROTOCOL_HTTP2 = 2
};

typedef int (*http_protocol_session_begin_callback)(
    void *context, struct http_server *server, struct http_session *session);

typedef int (*http_protocol_feed_callback)(
    void *context, struct http_server *server, struct http_session *session,
    const void *data, size_t size);

typedef void (*http_protocol_session_end_callback)(
    void *context, struct http_server *server, struct http_session *session);

struct http_protocol_provider {
    enum http_protocol_family family;
    char alpn_name[CONFIG_PKGTOOL_HTTP_SERVER_PROTOCOL_NAME_CAPACITY];
    void *context;
    http_protocol_session_begin_callback session_begin;
    http_protocol_feed_callback feed;
    http_protocol_session_end_callback session_end;
};

/**
 * @brief Initializes one caller-owned protocol provider.
 *
 * @param this Provider storage; must not be NULL.
 * @param family Protocol family.
 * @param alpn_name ALPN name; may be empty only for non-TLS protocol.
 * @param context Injected provider context.
 * @param session_begin Optional session initialization callback.
 * @param feed Required plaintext byte feed callback.
 * @param session_end Optional session cleanup callback.
 * @return 0 on success; -1 for invalid input.
 */
static inline int http_protocol_provider_init(
    struct http_protocol_provider *this,
    enum http_protocol_family family, const char *alpn_name,
    void *context, http_protocol_session_begin_callback session_begin,
    http_protocol_feed_callback feed,
    http_protocol_session_end_callback session_end) {
    size_t length;
    if (this == NULL || feed == NULL ||
        (family != HTTP_PROTOCOL_HTTP1 &&
         family != HTTP_PROTOCOL_HTTP2) ||
        alpn_name == NULL)
        return -1;
    length = strlen(alpn_name);
    if (length >= sizeof(this->alpn_name))
        return -1;
    memset(this, 0, sizeof(*this));
    this->family = family;
    memcpy(this->alpn_name, alpn_name, length + 1U);
    this->context = context;
    this->session_begin = session_begin;
    this->feed = feed;
    this->session_end = session_end;
    return 0;
}

/**
 * @brief Releases one borrowed provider object's internal metadata.
 *
 * @param this Provider; must not be NULL.
 * @return 0 on success; -1 for invalid input.
 *
 * @note The caller owns the provider body and injected context.
 */
static inline int http_protocol_provider_release(
    struct http_protocol_provider *this) {
    if (this == NULL)
        return -1;
    memset(this, 0, sizeof(*this));
    return 0;
}

/** @brief Reads protocol family. @param this Provider. @return Family. */
static inline enum http_protocol_family http_protocol_provider_get_family(
    const struct http_protocol_provider *this) {
    return this == NULL ? HTTP_PROTOCOL_HTTP1 : this->family;
}

/** @brief Reads ALPN name. @param this Provider. @return Name or empty. */
static inline const char *http_protocol_provider_get_alpn_name(
    const struct http_protocol_provider *this) {
    return this == NULL ? "" : this->alpn_name;
}

/** @brief Reads injected context. @param this Provider. @return Context. */
static inline void *http_protocol_provider_get_context(
    const struct http_protocol_provider *this) {
    return this == NULL ? NULL : this->context;
}

/** @brief Reads feed callback. @param this Provider. @return Callback. */
static inline http_protocol_feed_callback http_protocol_provider_get_feed(
    const struct http_protocol_provider *this) {
    return this == NULL ? NULL : this->feed;
}

/** @brief Reads session-begin callback. @param this Provider. @return Callback. */
static inline http_protocol_session_begin_callback
http_protocol_provider_get_session_begin(
    const struct http_protocol_provider *this) {
    return this == NULL ? NULL : this->session_begin;
}

/** @brief Reads session-end callback. @param this Provider. @return Callback. */
static inline http_protocol_session_end_callback
http_protocol_provider_get_session_end(
    const struct http_protocol_provider *this) {
    return this == NULL ? NULL : this->session_end;
}

#endif
