/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file pkgtool_http_runtime.h
 * @brief Defines the per-translation-unit shared runtime of header-only HTTP objects.
 */
#ifndef PKGTOOL_HTTP_RUNTIME_H
#define PKGTOOL_HTTP_RUNTIME_H

#include <stddef.h>

#include "pkgtool_network_port_0.1.0.h"
#include "http_server_subsystem.h"
#include "message/internal/pkgtool_http_message_route_registry.h"

/**
 * @brief Shared dependency and route state used by header-only HTTP applications.
 */
struct pkgtool_http_runtime {
    int initialized;
    size_t active_objects;
    struct pkgtool_http_message_route_registry routes;
    struct http_server_subsystem server;
};

/**
 * @brief Reads the initialized flag.
 *
 * @param this Runtime; must not be NULL.
 *
 * @return Non-zero when initialized.
 */
static inline int pkgtool_http_runtime_get_initialized(
    struct pkgtool_http_runtime *this) {
    return this->initialized;
}

/**
 * @brief Sets the initialized flag.
 *
 * @param this Runtime; must not be NULL.
 * @param initialized Initialized flag.
 *
 * @return Always returns 0.
 */
static inline int pkgtool_http_runtime_set_initialized(
    struct pkgtool_http_runtime *this, int initialized) {
    this->initialized = initialized != 0;
    return 0;
}

/**
 * @brief Reads the active object count.
 *
 * @param this Runtime; must not be NULL.
 *
 * @return Active object count.
 */
static inline size_t pkgtool_http_runtime_get_active_objects(
    struct pkgtool_http_runtime *this) {
    return this->active_objects;
}

/**
 * @brief Sets the active object count.
 *
 * @param this Runtime; must not be NULL.
 * @param count Active object count.
 *
 * @return Always returns 0.
 */
static inline int pkgtool_http_runtime_set_active_objects(
    struct pkgtool_http_runtime *this, size_t count) {
    this->active_objects = count;
    return 0;
}

/**
 * @brief Reads the owned route registry.
 *
 * @param this Runtime; must not be NULL.
 *
 * @return Route registry.
 */
static inline struct pkgtool_http_message_route_registry *
pkgtool_http_runtime_get_routes(struct pkgtool_http_runtime *this) {
    return &this->routes;
}

/**
 * @brief Reads the owned server subsystem.
 *
 * @param this Runtime; must not be NULL.
 *
 * @return Server subsystem.
 */
static inline struct http_server_subsystem *
pkgtool_http_runtime_get_server(struct pkgtool_http_runtime *this) {
    return &this->server;
}

/**
 * @brief Initializes runtime bookkeeping.
 *
 * @param this Runtime; must not be NULL.
 *
 * @return 0 success; -1 invalid input.
 */
static inline int pkgtool_http_runtime_init(
    struct pkgtool_http_runtime *this) {
    if (this == NULL)
        return -1;
    this->initialized = 0;
    this->active_objects = 0U;
    if (pkgtool_network_init() != 0)
        return -1;
    if (pkgtool_http_message_route_registry_init(&this->routes) != 0)
    {
        pkgtool_network_release();
        return -1;
    }
    if (http_server_subsystem_init(&this->server) != 0) {
        (void)pkgtool_http_message_route_registry_release(&this->routes);
        pkgtool_network_release();
        return -1;
    }
    this->initialized = 1;
    return 0;
}

/**
 * @brief Releases runtime dependencies and children.
 *
 * @param this Runtime; must not be NULL.
 *
 * @return 0 success; -1 when a child or dependency cannot be released.
 */
static inline int pkgtool_http_runtime_release(
    struct pkgtool_http_runtime *this) {
    int result = 0;
    if (this == NULL)
        return -1;
    if (pkgtool_http_message_route_registry_release(&this->routes) != 0)
        result = -1;
    if (http_server_subsystem_get_initialized(&this->server) &&
        http_server_subsystem_release(&this->server) != 0)
        result = -1;
    pkgtool_network_release();
    this->initialized = 0;
    this->active_objects = 0U;
    return result;
}

/**
 * @brief Acquires one runtime reference.
 *
 * @param this Runtime; must not be NULL.
 *
 * @return 0 success; -1 initialization failure.
 */
static inline int pkgtool_http_runtime_retain(
    struct pkgtool_http_runtime *this) {
    if (this == NULL)
        return -1;
    if (this->initialized) {
        ++this->active_objects;
        return 0;
    }
    if (pkgtool_http_runtime_init(this) != 0)
        return -1;
    this->active_objects = 1U;
    return 0;
}

/**
 * @brief Releases one runtime reference.
 *
 * @param this Runtime; must not be NULL.
 *
 * @return 0 success; -1 when the final release fails.
 */
static inline int pkgtool_http_runtime_unretain(
    struct pkgtool_http_runtime *this) {
    if (this == NULL || !this->initialized)
        return -1;
    if (this->active_objects > 1U) {
        --this->active_objects;
        return 0;
    }
    return pkgtool_http_runtime_release(this);
}

static struct pkgtool_http_runtime pkgtool_http_runtime;

#endif
