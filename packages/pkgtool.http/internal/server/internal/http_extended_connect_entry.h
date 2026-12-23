/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http_extended_connect_entry.h
 * @brief Defines one server-owned copied extended CONNECT registration.
 */
#ifndef HTTP_EXTENDED_CONNECT_ENTRY_H
#define HTTP_EXTENDED_CONNECT_ENTRY_H

#include <stddef.h>
#include <string.h>

#include "../../../include/http_extended_connect_registration.h"
#include "../config/pkgtool_http_server_config.h"

/**
 * @brief One bounded copied extended CONNECT route.
 */
struct http_extended_connect_entry {
    char path[CONFIG_PKGTOOL_HTTP_SERVER_PATH_CAPACITY];
    char protocol[CONFIG_PKGTOOL_HTTP_SERVER_EXTENDED_PROTOCOL_CAPACITY];
    http_extended_connect_handler handler;
    void *context;
};

/**
 * @brief Initializes one entry from a caller registration.
 *
 * @param this Entry storage supplied by the server.
 * @param registration Caller-owned borrowed route description.
 * @return 0 on success; -1 for NULL input, missing callback or oversized text.
 *
 * @note Path and protocol are copied into bounded entry-owned arrays. The
 *       callback context remains caller-owned and must outlive the server route.
 */
static inline int http_extended_connect_entry_init(
    struct http_extended_connect_entry *this,
    const struct http_extended_connect_registration *registration) {
    size_t path_length;
    size_t protocol_length;
    if (this == NULL || registration == NULL ||
        registration->path == NULL || registration->protocol == NULL ||
        registration->handler == NULL)
        return -1;
    path_length = strlen(registration->path);
    protocol_length = strlen(registration->protocol);
    if (path_length >= sizeof(this->path) ||
        protocol_length >= sizeof(this->protocol))
        return -1;
    memset(this, 0, sizeof(*this));
    memcpy(this->path, registration->path, path_length + 1U);
    memcpy(this->protocol, registration->protocol, protocol_length + 1U);
    this->handler = registration->handler;
    this->context = registration->context;
    return 0;
}

/**
 * @brief Releases one copied extended CONNECT route.
 *
 * @param this Entry.
 * @return 0 on success; -1 when this is NULL.
 *
 * @note The entry owns no heap allocation. Clearing removes copied text and
 *       callback pointers so a released entry cannot be dispatched accidentally.
 */
static inline int http_extended_connect_entry_release(
    struct http_extended_connect_entry *this) {
    if (this == NULL)
        return -1;
    memset(this, 0, sizeof(*this));
    return 0;
}

#endif
