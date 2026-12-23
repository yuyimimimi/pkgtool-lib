/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http_protocol_registry.h
 * @brief Defines one bounded registry of borrowed HTTP protocol providers.
 * @note The registry selects plain HTTP and TLS ALPN providers.
 */
#ifndef HTTP_PROTOCOL_REGISTRY_H
#define HTTP_PROTOCOL_REGISTRY_H

#include <stddef.h>
#include <string.h>
#include <strings.h>

#include "../config/pkgtool_http_server_config.h"
#include "http_protocol_provider.h"

struct http_protocol_registry {
    const struct http_protocol_provider *providers[
        CONFIG_PKGTOOL_HTTP_SERVER_MAX_PROTOCOLS];
    size_t count;
};

/**
 * @brief Initializes one empty protocol registry.
 *
 * @param this Registry; must not be NULL.
 * @return 0 on success; -1 for invalid input.
 */
static inline int http_protocol_registry_init(
    struct http_protocol_registry *this) {
    if (this == NULL)
        return -1;
    memset(this, 0, sizeof(*this));
    return 0;
}

/**
 * @brief Releases borrowed provider references.
 *
 * @param this Registry; must not be NULL.
 * @return 0 on success; -1 for invalid input.
 */
static inline int http_protocol_registry_release(
    struct http_protocol_registry *this) {
    if (this == NULL)
        return -1;
    memset(this, 0, sizeof(*this));
    return 0;
}

/**
 * @brief Registers one borrowed provider.
 *
 * @param this Registry.
 * @param provider Provider.
 * @return 0 on success; -1 for full/invalid/duplicate registry.
 */
static inline int http_protocol_registry_register(
    struct http_protocol_registry *this,
    const struct http_protocol_provider *provider) {
    size_t index;
    if (this == NULL || provider == NULL ||
        http_protocol_provider_get_feed(provider) == NULL ||
        this->count >= CONFIG_PKGTOOL_HTTP_SERVER_MAX_PROTOCOLS)
        return -1;
    for (index = 0U; index < this->count; ++index) {
        if (this->providers[index] == NULL ||
            http_protocol_provider_get_family(this->providers[index]) ==
                http_protocol_provider_get_family(provider) ||
            strcasecmp(
                http_protocol_provider_get_alpn_name(this->providers[index]),
                http_protocol_provider_get_alpn_name(provider)) == 0)
            return -1;
    }
    this->providers[this->count++] = provider;
    return 0;
}

/** @brief Reads provider count. @param this Registry. @return Count. */
static inline size_t http_protocol_registry_count(
    const struct http_protocol_registry *this) {
    return this == NULL ? 0U : this->count;
}

/** @brief Reads provider by index. @param this Registry. @param index Index. @return Provider. */
static inline const struct http_protocol_provider *
http_protocol_registry_get(
    const struct http_protocol_registry *this, size_t index) {
    return this == NULL || index >= this->count ? NULL :
        this->providers[index];
}

/**
 * @brief Finds one provider by protocol family.
 *
 * @param this Registry.
 * @param family Family.
 * @return Provider or NULL.
 */
static inline const struct http_protocol_provider *
http_protocol_registry_find_family(
    const struct http_protocol_registry *this,
    enum http_protocol_family family) {
    size_t index;
    if (this == NULL)
        return NULL;
    for (index = 0U; index < this->count; ++index) {
        if (this->providers[index] != NULL &&
            http_protocol_provider_get_family(this->providers[index]) ==
                family)
            return this->providers[index];
    }
    return NULL;
}

/**
 * @brief Finds one provider by ALPN protocol name.
 *
 * @param this Registry.
 * @param name NUL-terminated ALPN name.
 * @param length ALPN byte count.
 * @return Provider or NULL.
 */
static inline const struct http_protocol_provider *
http_protocol_registry_find_alpn(
    const struct http_protocol_registry *this, const char *name,
    size_t length) {
    size_t index;
    if (this == NULL || name == NULL)
        return NULL;
    for (index = 0U; index < this->count; ++index) {
        const struct http_protocol_provider *provider =
            this->providers[index];
        const char *alpn;
        if (provider == NULL)
            continue;
        alpn = http_protocol_provider_get_alpn_name(provider);
        if (strlen(alpn) == length &&
            memcmp(alpn, name, length) == 0)
            return provider;
    }
    return NULL;
}

#endif
