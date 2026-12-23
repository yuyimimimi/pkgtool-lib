/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http_server_subsystem.h
 * @brief Defines the HTTP server composition root and caller-owned registry.
 * @note The subsystem links server bodies; callers own server storage.
 */
#ifndef _HTTP_SERVER_SUBSYSTEM_H_
#define _HTTP_SERVER_SUBSYSTEM_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "../config/pkgtool_http_server_config.h"
#include "http_server.h"

struct http_server_subsystem {
    struct http_server *server_head;
    size_t server_count;
    bool initialized;
};

/**
 * @brief Reads the initialized flag.
 *
 * @param this Subsystem; may be NULL.
 *
 * @return Non-zero when initialized.
 */
static inline bool http_server_subsystem_get_initialized(
    struct http_server_subsystem *this) {
    return this != NULL && this->initialized;
}

/**
 * @brief Sets the initialized flag.
 *
 * @param this Subsystem; must not be NULL.
 * @param initialized Initialized flag.
 *
 * @return Always returns 0.
 */
static inline int http_server_subsystem_set_initialized(
    struct http_server_subsystem *this, bool initialized) {
    this->initialized = initialized;
    return 0;
}

/**
 * @brief Reads the first server.
 *
 * @param this Target subsystem; must not be NULL.
 *
 * @return Returns the first server or NULL.
 *
 * @note Read-only accessor.
 */
static inline struct http_server *
http_server_subsystem_get_server_head(struct http_server_subsystem *this) {
    return this->server_head;
}

/**
 * @brief Sets the first server.
 *
 * @param this Target subsystem; must not be NULL.
 * @param head First server or NULL.
 *
 * @return Always returns 0.
 *
 * @note Write-only field accessor.
 */
static inline int http_server_subsystem_set_server_head(struct http_server_subsystem *this,
                                                        struct http_server *head) {
    this->server_head = head;
    return 0;
}

/**
 * @brief Reads the server count.
 *
 * @param this Target subsystem; may be NULL.
 *
 * @return Returns the server count.
 *
 * @note Read-only accessor.
 */
static inline size_t http_server_subsystem_get_server_count(struct http_server_subsystem *this) {
    return this == NULL ? 0U : this->server_count;
}

/**
 * @brief Tests whether one caller-owned server is attached.
 *
 * @param this Server subsystem.
 * @param server Server address.
 *
 * @return 1 when attached; otherwise 0 or -1 for invalid input.
 */
static inline int http_server_subsystem_contains(
    struct http_server_subsystem *this, const struct http_server *server) {
    struct http_server *current;
    if (this == NULL || server == NULL)
        return -1;
    for (current = this->server_head; current != NULL;
         current = http_server_get_next(current)) {
        if (current == server)
            return 1;
    }
    return 0;
}

/**
 * @brief Initializes the HTTP server composition root.
 *
 * @param this Target subsystem; must not be NULL.
 *
 * @return Returns 0 on success; -1 when already initialized.
 *
 * @note TCP resources are created only when a server starts.
 */
static inline int http_server_subsystem_init(struct http_server_subsystem *this) {
    if (this == NULL || this->initialized)
        return -1;
    memset(this, 0, sizeof(*this));
    this->initialized = true;
    return 0;
}

/**
 * @brief Attaches one caller-owned server body to the runtime subsystem.
 *
 * @param this HTTP server subsystem.
 * @param server Caller-owned initialized server storage.
 *
 * @return 0 success; -1 for invalid input, duplicate attachment or capacity.
 *
 * @note The subsystem links the object but never owns or frees its storage.
 */
static inline int http_server_subsystem_attach(
    struct http_server_subsystem *this, struct http_server *server) {
    if (this == NULL || !this->initialized ||
        server == NULL || !http_server_get_initialized(server) ||
        this->server_count >= CONFIG_PKGTOOL_HTTP_SERVER_MAX_LISTENERS) {
        return -1;
    }
    if (http_server_subsystem_contains(this, server) != 0)
        return -1;
    (void)http_server_set_next(server, this->server_head);
    (void)http_server_set_owner(server, this);
    this->server_head = server;
    this->server_count += 1U;
    return 0;
}

/**
 * @brief Detaches one caller-owned server without releasing its storage.
 *
 * @param this HTTP server subsystem.
 * @param target Server to detach.
 *
 * @return 0 success; -1 when the server is not attached.
 *
 * @note Server resources must be released separately.
 */
static inline int http_server_subsystem_detach(
    struct http_server_subsystem *this, struct http_server *target) {
    struct http_server *previous = NULL;
    struct http_server *server;
    if (this == NULL || target == NULL)
        return -1;
    for (server = this->server_head; server != NULL; server = http_server_get_next(server)) {
        if (server == target) {
            struct http_server *next = http_server_get_next(target);
            if (previous == NULL) {
                this->server_head = next;
            } else {
                (void)http_server_set_next(previous, next);
            }
            if (this->server_count > 0U)
                this->server_count -= 1U;
            (void)http_server_set_next(target, NULL);
            return 0;
        }
        previous = server;
    }
    return -1;
}

/**
 * @brief Releases the empty server subsystem bookkeeping.
 *
 * @param this HTTP server subsystem.
 *
 * @return Returns 0 on success; -1 while caller-owned servers remain attached.
 *
 * @note Server bodies are caller-owned and must have been detached already.
 */
static inline int http_server_subsystem_release(struct http_server_subsystem *this) {
    if (this == NULL || !this->initialized)
        return -1;
    if (this->server_head != NULL || this->server_count != 0U)
        return -1;
    memset(this, 0, sizeof(*this));
    return 0;
}

/**
 * @brief Checks server, connection and exchange count consistency.
 *
 * @param this HTTP server subsystem.
 *
 * @return Returns 0 when consistent; -1 otherwise.
 *
 * @note Read-only diagnostic.
 */
static inline int http_server_subsystem_debug_check(struct http_server_subsystem *this) {
    struct http_server *server;
    size_t server_count = 0U;
    if (this == NULL || !this->initialized)
        return -1;
    for (server = this->server_head; server != NULL; server = http_server_get_next(server)) {
        struct http_route *connection;
        size_t route_count = 0U;
        size_t exchange_count = 0U;
        struct http_exchange *exchange;
        if (http_server_get_owner(server) != this)
            return -1;
        pthread_mutex_lock(http_server_get_mutex(server));
        for (connection = http_server_get_route_head(server);
             connection != NULL;
             connection = http_route_get_next(connection)) {
            route_count += 1U;
        }
        for (exchange = http_server_get_exchange_head(server);
             exchange != NULL;
             exchange = http_exchange_get_next(exchange)) {
            if (http_exchange_get_server(exchange) != server) {
                pthread_mutex_unlock(http_server_get_mutex(server));
                return -1;
            }
            exchange_count += 1U;
        }
        if (route_count !=
                http_server_get_route_count_unlocked(server) ||
            exchange_count !=
                http_server_get_exchange_count_unlocked(server)) {
            pthread_mutex_unlock(http_server_get_mutex(server));
            return -1;
        }
        pthread_mutex_unlock(http_server_get_mutex(server));
        server_count += 1U;
    }
    return server_count == this->server_count ? 0 : -1;
}

#endif
