/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http_extended_connect_registration.h
 * @brief Defines one HTTP/2 extended CONNECT tunnel registration.
 */
#ifndef HTTP_EXTENDED_CONNECT_REGISTRATION_H
#define HTTP_EXTENDED_CONNECT_REGISTRATION_H

#include <stddef.h>
#include <string.h>

struct http_exchange;

enum http_extended_connect_event {
    HTTP_EXTENDED_CONNECT_OPEN = 0,
    HTTP_EXTENDED_CONNECT_DATA = 1,
    HTTP_EXTENDED_CONNECT_CLOSE = 2
};

/**
 * @brief Handles one extended CONNECT lifecycle event.
 *
 * @param context User context.
 * @param exchange HTTP/2 stream exchange.
 * @param event Lifecycle event.
 * @param data Borrowed DATA bytes; NULL outside DATA events.
 * @param size DATA byte count.
 * @return OPEN: 1 accept, 0 not found, -1 failure; DATA/CLOSE: 0 success, -1 failure.
 */
typedef int (*http_extended_connect_handler)(
    void *context, struct http_exchange *exchange,
    enum http_extended_connect_event event,
    const void *data, size_t size);

/**
 * @brief One copied extended CONNECT route registration.
 */
struct http_extended_connect_registration {
    const char *path;
    const char *protocol;
    http_extended_connect_handler handler;
    void *context;
};

/**
 * @brief Initializes one extended CONNECT registration.
 *
 * @param this Registration.
 * @param path Absolute request path.
 * @param protocol `:protocol` token.
 * @param handler Event handler.
 * @param context User context.
 * @return 0 on success; -1 for invalid input.
 */
static inline int http_extended_connect_registration_init(
    struct http_extended_connect_registration *this, const char *path,
    const char *protocol, http_extended_connect_handler handler,
    void *context) {
    if (this == NULL || path == NULL || path[0] != '/' ||
        protocol == NULL || protocol[0] == '\0' || handler == NULL)
        return -1;
    this->path = path;
    this->protocol = protocol;
    this->handler = handler;
    this->context = context;
    return 0;
}

/**
 * @brief Releases one borrowed registration description.
 *
 * @param this Registration.
 * @return 0 on success; -1 for invalid input.
 */
static inline int http_extended_connect_registration_release(
    struct http_extended_connect_registration *this) {
    if (this == NULL)
        return -1;
    memset(this, 0, sizeof(*this));
    return 0;
}

#endif
