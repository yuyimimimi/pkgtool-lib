/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http_server.h
 * @brief Defines one HTTP server with routes, TLS and temporary file transfer.
 * @note Logical services are represented by route base paths rather than public objects.
 */
#ifndef _HTTP_SERVER_H_
#define _HTTP_SERVER_H_

#include <pthread.h>
#include <stdbool.h>
#include <stdatomic.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "http_cookie.h"
#include "http_cors.h"
#include "http_file_pool.h"
#include "http_header.h"
#include "http_multipart_form.h"
#include "http_part.h"
#include "http_request_control.h"
#include "http_extended_connect_registration.h"
#include "pkgtool_network_port_0.1.0.h"
#include "pkgtool_http_registration.h"
#include "../internal/server/config/pkgtool_http_server_config.h"
#include "../internal/server/internal/http_server_cleanup_job.h"
#include "../internal/server/internal/http_route.h"
#include "../internal/server/internal/http_exchange.h"
#include "../internal/server/internal/http_handler_pool.h"
#include "../internal/server/internal/http_extended_connect_entry.h"
#include "../internal/server/internal/http_protocol_registry.h"
#include "../internal/server/internal/http_session.h"
#include "../internal/server/internal/http_tls_context.h"
#include "../internal/server/internal/http2_server_session.h"
#include "../internal/message/internal/pkgtool_http_message_route_registry.h"

struct http_server_subsystem;
struct listener_record;

/**
 * @brief Injected CORS policy callback.
 *
 * @param context User context owned by the server lifetime.
 * @param origin Request Origin header.
 * @param request_method Preflight requested method.
 * @param preflight Non-zero for OPTIONS preflight.
 * @param headers Output response-header collection.
 * @return 1 applied, 0 not applicable, -1 failure.
 */
typedef int (*http_cors_policy_callback)(
    void *context, const char *origin, const char *request_method,
    int preflight, struct http_header *headers);

/**
 * @brief Injected completed-request logging callback.
 *
 * @param context User context owned by the server lifetime.
 * @param request_id Per-connection request ID.
 * @param method HTTP method.
 * @param path Request path.
 * @param status Response status.
 * @param response_bytes Logical response body bytes.
 */
typedef void (*http_server_log_callback)(
    void *context, const char *request_id, const char *method,
    const char *path, int status, uint64_t response_bytes);

enum http_server_lifecycle_state {
    HTTP_SERVER_STATE_STOPPED = 0,
    HTTP_SERVER_STATE_STARTING,
    HTTP_SERVER_STATE_RUNNING,
    HTTP_SERVER_STATE_STOPPING
};

struct http_server {
    struct http_server_subsystem *owner;
    struct pkgtool_http_message_route_registry *route_registry;
    struct http_server *next;
    struct listener_record *network_listener;
    struct http_route *route_head;
    struct http_protocol_registry protocol_registry;
    struct http_session *session_head;
    struct http_exchange *exchange_head;
    struct http_server_cleanup_job *cleanup_head;
    struct http_server_cleanup_job *cleanup_tail;
    struct http_tls_context tls_context;
    struct http_file_pool file_pool;
    struct http_handler_pool handler_pool;
    struct http_extended_connect_entry extended_connects[
        CONFIG_PKGTOOL_HTTP_SERVER_MAX_EXTENDED_CONNECTS];
    pthread_t cleanup_thread;
    pthread_mutex_t mutex;
    pthread_cond_t cleanup_changed;
    size_t route_count;
    size_t session_count;
    size_t exchange_count;
    size_t pending_releases;
    size_t extended_connect_count;
    uint16_t port;
    int backlog;
    uint32_t connection_timeout_ms;
    uint32_t request_timeout_ms;
    uint32_t keep_alive_timeout_ms;
    size_t max_requests_per_connection;
    int keep_alive_enabled;
    size_t file_upload_limit;
    http_cors_policy_callback cors_policy_callback;
    void *cors_policy_context;
    http_server_log_callback log_callback;
    void *log_context;
    uint64_t next_request_id;
    char name[CONFIG_PKGTOOL_HTTP_SERVER_NAME_CAPACITY];
    char bind_address[CONFIG_PKGTOOL_HTTP_SERVER_BIND_ADDRESS_CAPACITY];
    _Atomic int lifecycle_state;
    int cleanup_thread_started;
    int cleanup_stop;
    bool http2_enabled;
    bool http2_cleartext_enabled;
    bool initialized;
};

static const struct http_protocol_provider http_server_http2_provider;

static inline void http_server_end_protocol_session(
    struct http_server *this, struct http_session *session);
static inline void http_server_dispatch_callback(
    void *context, struct http_exchange *exchange);
static inline void http_server_handler_worker_callback(
    void *context, struct http_handler_job *job);
static inline void http_server_handler_timeout_callback(
    void *context, struct http_exchange *exchange);
static inline int http_server_schedule_handler(
    struct http_server *this, struct http_exchange *exchange);
static inline int http_server_http2_push_pending(
    struct http_server *this, struct http_session *session,
    struct http_exchange *exchange);
static inline int http_server_http2_extended_data_callback(
    void *context, struct http_server *server, struct http_session *session,
    struct http_exchange *exchange, const void *data, size_t size,
    int end_stream);

/**
 * @brief Reads the owning subsystem.
 *
 * @param this Server; must not be NULL.
 *
 * @return Returns the subsystem.
 *
 * @note Read-only.
 */
static inline struct http_server_subsystem *http_server_get_owner(struct http_server *this) {
    return this->owner;
}

/**
 * @brief Sets the owning subsystem.
 *
 * @param this Server; must not be NULL.
 * @param owner Subsystem.
 *
 * @return Always returns 0.
 *
 * @note Write-only.
 */
static inline int http_server_set_owner(struct http_server *this,
                                        struct http_server_subsystem *owner) {
    this->owner = owner;
    return 0;
}

/** @brief Reads the shared route registry. @param this Server. @return Registry. */
static inline struct pkgtool_http_message_route_registry *
http_server_get_route_registry(struct http_server *this) {
    return this == NULL ? NULL : this->route_registry;
}

/** @brief Sets the shared route registry. @param this Server. @param registry Registry. @return 0/-1. */
static inline int http_server_set_route_registry(
    struct http_server *this,
    struct pkgtool_http_message_route_registry *registry) {
    if (this == NULL || registry == NULL)
        return -1;
    this->route_registry = registry;
    return 0;
}

/**
 * @brief Reads the next server.
 *
 * @param this Server; must not be NULL.
 *
 * @return Returns the next server or NULL.
 *
 * @note Read-only.
 */
static inline struct http_server *http_server_get_next(struct http_server *this) {
    return this->next;
}

/**
 * @brief Sets the next server.
 *
 * @param this Server; must not be NULL.
 * @param next Next server.
 *
 * @return Always returns 0.
 *
 * @note Write-only.
 */
static inline int http_server_set_next(struct http_server *this, struct http_server *next) {
    this->next = next;
    return 0;
}

/** @brief Reads the first route mapping. @param this Server. @return Route head. */
static inline struct http_route *http_server_get_route_head(
    const struct http_server *this) { return this->route_head; }
/** @brief Sets the first route mapping. @param this Server. @param value Head. @return 0. */
static inline int http_server_set_route_head(
    struct http_server *this, struct http_route *value) { this->route_head = value; return 0; }
/** @brief Reads the first active exchange. @param this Server. @return Exchange head. */
static inline struct http_exchange *http_server_get_exchange_head(
    const struct http_server *this) { return this->exchange_head; }
/** @brief Sets the first active exchange. @param this Server. @param value Head. @return 0. */
static inline int http_server_set_exchange_head(
    struct http_server *this, struct http_exchange *value) { this->exchange_head = value; return 0; }
/** @brief Reads first active session. @param this Server. @return Session head. */
static inline struct http_session *http_server_get_session_head(
    const struct http_server *this) { return this->session_head; }
/** @brief Sets first active session. @param this Server. @param value Head. @return 0. */
static inline int http_server_set_session_head(
    struct http_server *this, struct http_session *value) {
    this->session_head = value;
    return 0;
}
/** @brief Reads protocol registry. @param this Server. @return Registry. */
static inline struct http_protocol_registry *http_server_get_protocol_registry(
    struct http_server *this) {
    return this == NULL ? NULL : &this->protocol_registry;
}
/** @brief Reads active session count. @param this Server. @return Count. */
static inline size_t http_server_get_session_count(
    struct http_server *this) {
    size_t count;
    if (this == NULL)
        return 0U;
    pthread_mutex_lock(&this->mutex);
    count = this->session_count;
    pthread_mutex_unlock(&this->mutex);
    return count;
}
/** @brief Reads session count under caller-held mutex. @param this Server. @return Count. */
static inline size_t http_server_get_session_count_unlocked(
    const struct http_server *this) {
    return this->session_count;
}
/** @brief Reads the server mutex. @param this Server. @return Mutex. */
static inline pthread_mutex_t *http_server_get_mutex(
    struct http_server *this) { return &this->mutex; }
/** @brief Reads the cleanup condition variable. @param this Server. @return Condition. */
static inline pthread_cond_t *http_server_get_cleanup_changed(
    struct http_server *this) { return &this->cleanup_changed; }
/** @brief Reads lifecycle state. @param this Server. @return Explicit state. */
static inline enum http_server_lifecycle_state
http_server_get_lifecycle_state(const struct http_server *this) {
    return this == NULL ? HTTP_SERVER_STATE_STOPPED :
        (enum http_server_lifecycle_state)atomic_load(&this->lifecycle_state);
}

/**
 * @brief Atomically performs one explicit lifecycle transition.
 *
 * @param this Server.
 * @param from Expected current state.
 * @param to New state.
 * @return 0 when the expected state was observed; -1 otherwise.
 *
 * @note There is deliberately no unrestricted lifecycle setter. Start, rollback
 *       and stop paths must name both sides of the transition.
 */
static inline int http_server_transition_lifecycle_state(
    struct http_server *this,
    enum http_server_lifecycle_state from,
    enum http_server_lifecycle_state to) {
    int expected;
    if (this == NULL)
        return -1;
    expected = (int)from;
    return atomic_compare_exchange_strong(
        &this->lifecycle_state, &expected, (int)to) ? 0 : -1;
}

/** @brief Reads the running flag. @param this Server. @return Non-zero when running. */
static inline int http_server_get_started(
    const struct http_server *this) {
    return http_server_get_lifecycle_state(this) ==
        HTTP_SERVER_STATE_RUNNING;
}
/** @brief Reads the initialized lifecycle flag. @param this Server. @return Flag. */
static inline int http_server_get_initialized(
    const struct http_server *this) { return this->initialized; }

/** @brief Reads the embedded HTTP file-cache pool. @param this Server. @return Pool. */
static inline struct http_file_pool *http_server_get_file_pool(
    struct http_server *this) {
    return this == NULL ? NULL : &this->file_pool;
}

/** @brief Reads the file-cache memory capacity. @param this Server. @return Bytes. */
static inline size_t http_server_get_file_memory_cache_size(
    struct http_server *this) {
    struct http_file_pool *pool = http_server_get_file_pool(this);
    return pool == NULL ? 0U :
        http_file_pool_get_memory_cache_size(pool);
}

/** @brief Reads the temporary-file capacity. @param this Server. @return Bytes. */
static inline size_t http_server_get_file_cache_size(
    struct http_server *this) {
    struct http_file_pool *pool = http_server_get_file_pool(this);
    return pool == NULL ? 0U :
        http_file_pool_get_file_cache_size(pool);
}

/** @brief Reads the file block size. @param this Server. @return Bytes. */
static inline size_t http_server_get_file_block_size(
    struct http_server *this) {
    struct http_file_pool *pool = http_server_get_file_pool(this);
    return pool == NULL ? 0U : http_file_pool_get_block_size(pool);
}

/** @brief Reads the file page-table depth. @param this Server. @return Levels. */
static inline uint32_t http_server_get_file_table_levels(
    struct http_server *this) {
    struct http_file_pool *pool = http_server_get_file_pool(this);
    return pool == NULL ? 0U : http_file_pool_get_max_levels(pool);
}

/** @brief Reads the active file count. @param this Server. @return Count. */
static inline size_t http_server_get_file_count(struct http_server *this) {
    struct http_file_pool *pool = http_server_get_file_pool(this);
    return pool == NULL ? 0U : http_file_pool_get_file_count(pool);
}

/** @brief Sets the file-cache memory capacity. @param this Server. @param size Bytes. @return 0/-1. */
static inline int http_server_set_file_memory_cache_size(
    struct http_server *this, size_t size) {
    struct http_file_pool *pool = http_server_get_file_pool(this);
    return pool == NULL ? -1 :
        http_file_pool_set_memory_cache_size(pool, size);
}

/** @brief Sets the temporary-file capacity. @param this Server. @param size Bytes. @return 0/-1. */
static inline int http_server_set_file_cache_size(
    struct http_server *this, size_t size) {
    struct http_file_pool *pool = http_server_get_file_pool(this);
    return pool == NULL ? -1 :
        http_file_pool_set_file_cache_size(pool, size);
}

/** @brief Sets the file block size. @param this Server. @param size Bytes. @return 0/-1. */
static inline int http_server_set_file_block_size(
    struct http_server *this, size_t size) {
    struct http_file_pool *pool = http_server_get_file_pool(this);
    return pool == NULL ? -1 :
        http_file_pool_set_block_size(pool, size);
}

/** @brief Sets the file page-table depth. @param this Server. @param levels 1..8. @return 0/-1. */
static inline int http_server_set_file_table_levels(
    struct http_server *this, uint32_t levels) {
    struct http_file_pool *pool = http_server_get_file_pool(this);
    return pool == NULL ? -1 :
        http_file_pool_set_max_levels(pool, levels);
}

/**
 * @brief Returns the server name.
 *
 * @param this Server; may be NULL.
 *
 * @return Returns a read-only name or empty string.
 *
 * @note Read-only.
 */
static inline const char *http_server_get_name(struct http_server *this) {
    return this == NULL ? "" : this->name;
}

/**
 * @brief Returns the configured bind address.
 *
 * @param this Server; may be NULL.
 *
 * @return Returns the address; empty means wildcard.
 *
 * @note Read-only.
 */
static inline const char *http_server_get_bind_address(struct http_server *this) {
    return this == NULL ? "" : this->bind_address;
}

/**
 * @brief Sets the bind address before start.
 *
 * @param this Server; must not be NULL.
 * @param bind_address Address or empty string.
 *
 * @return Returns 0 on success; -1 for invalid state or oversized input.
 *
 * @note Rejected after start.
 */
static inline int http_server_set_bind_address(struct http_server *this, const char *bind_address) {
    const char *value = bind_address == NULL ? "" : bind_address;
    size_t length = strlen(value);
    if (this == NULL ||
        http_server_get_lifecycle_state(this) != HTTP_SERVER_STATE_STOPPED ||
        length >= sizeof(this->bind_address))
        return -1;
    memcpy(this->bind_address, value, length + 1U);
    return 0;
}

/**
 * @brief Returns the configured or actual port.
 *
 * @param this Server; may be NULL.
 *
 * @return Returns the port or 0.
 *
 * @note Read-only.
 */
static inline uint16_t http_server_get_port(struct http_server *this) {
    return this == NULL ? 0U : this->port;
}

/**
 * @brief Sets the port before start.
 *
 * @param this Server; must not be NULL.
 * @param port Port; 0 means automatic.
 *
 * @return Returns 0 on success; -1 after start.
 *
 * @note Start writes the actual port back.
 */
static inline int http_server_set_port(struct http_server *this, uint16_t port) {
    if (this == NULL ||
        http_server_get_lifecycle_state(this) != HTTP_SERVER_STATE_STOPPED)
        return -1;
    this->port = port;
    return 0;
}

/**
 * @brief Returns the listen backlog.
 *
 * @param this Server; may be NULL.
 *
 * @return Returns backlog or 0.
 *
 * @note Read-only.
 */
static inline int http_server_get_backlog(struct http_server *this) {
    return this == NULL ? 0 : this->backlog;
}

/**
 * @brief Sets backlog before start.
 *
 * @param this Server; must not be NULL.
 * @param backlog Positive backlog.
 *
 * @return Returns 0 on success; -1 for invalid state or value.
 *
 * @note Rejected after start.
 */
static inline int http_server_set_backlog(struct http_server *this, int backlog) {
    if (this == NULL ||
        http_server_get_lifecycle_state(this) != HTTP_SERVER_STATE_STOPPED ||
        backlog <= 0)
        return -1;
    this->backlog = backlog;
    return 0;
}

/**
 * @brief Returns the default accepted-connection timeout.
 *
 * @param this Server; may be NULL.
 *
 * @return Returns milliseconds; 0 disables it.
 *
 * @note Read-only.
 */
static inline uint32_t http_server_get_connection_timeout_ms(struct http_server *this) {
    return this == NULL ? 0U : this->connection_timeout_ms;
}

/** @brief Reads the default handler request timeout. @param this Server. @return Milliseconds. */
static inline uint32_t http_server_get_request_timeout_ms(
    struct http_server *this) {
    return this == NULL ? 0U : this->request_timeout_ms;
}

/** @brief Sets the default handler request timeout. @param this Server. @param value Milliseconds. @return 0/-1. */
static inline int http_server_set_request_timeout_ms(
    struct http_server *this, uint32_t value) {
    if (this == NULL)
        return -1;
    this->request_timeout_ms = value;
    return 0;
}

/** @brief Reads keep-alive enable flag. @param this Server. @return Flag. */
static inline int http_server_get_keep_alive_enabled(
    struct http_server *this) {
    return this == NULL ? 0 : this->keep_alive_enabled;
}

/** @brief Sets keep-alive enable flag. @param this Server. @param value Flag. @return 0/-1. */
static inline int http_server_set_keep_alive_enabled(
    struct http_server *this, int value) {
    if (this == NULL)
        return -1;
    this->keep_alive_enabled = value != 0;
    return 0;
}

/** @brief Reads keep-alive idle timeout. @param this Server. @return Milliseconds. */
static inline uint32_t http_server_get_keep_alive_timeout_ms(
    struct http_server *this) {
    return this == NULL ? 0U : this->keep_alive_timeout_ms;
}

/** @brief Sets keep-alive idle timeout. @param this Server. @param value Milliseconds. @return 0/-1. */
static inline int http_server_set_keep_alive_timeout_ms(
    struct http_server *this, uint32_t value) {
    if (this == NULL)
        return -1;
    this->keep_alive_timeout_ms = value;
    return 0;
}

/** @brief Reads max requests per connection. @param this Server. @return Count. */
static inline size_t http_server_get_max_requests_per_connection(
    struct http_server *this) {
    return this == NULL ? 0U : this->max_requests_per_connection;
}

/** @brief Sets max requests per connection. @param this Server. @param value Count > 0. @return 0/-1. */
static inline int http_server_set_max_requests_per_connection(
    struct http_server *this, size_t value) {
    if (this == NULL || value == 0U)
        return -1;
    this->max_requests_per_connection = value;
    return 0;
}

/** @brief Reads the maximum streamed file-upload body size. @param this Server. @return Bytes. */
static inline size_t http_server_get_file_upload_limit(
    struct http_server *this) {
    return this == NULL ? 0U : this->file_upload_limit;
}

/** @brief Sets the maximum streamed file-upload body size. @param this Server. @param size Bytes. @return 0/-1. */
static inline int http_server_set_file_upload_limit(
    struct http_server *this, size_t size) {
    if (this == NULL || size == 0U)
        return -1;
    this->file_upload_limit = size;
    return 0;
}

/**
 * @brief Injects or clears one CORS policy provider.
 *
 * @param this Server.
 * @param callback Policy callback; NULL clears.
 * @param context Borrowed user context that must outlive the server.
 * @return 0 on success; -1 for invalid arguments.
 */
static inline int http_server_set_cors_policy(
    struct http_server *this, http_cors_policy_callback callback,
    void *context) {
    if (this == NULL || (callback == NULL && context != NULL))
        return -1;
    this->cors_policy_callback = callback;
    this->cors_policy_context = callback == NULL ? NULL : context;
    return 0;
}

/** @brief Reads the injected CORS callback. @param this Server. @return Callback or NULL. */
static inline http_cors_policy_callback http_server_get_cors_policy_callback(
    struct http_server *this) {
    return this == NULL ? NULL : this->cors_policy_callback;
}

/** @brief Reads the injected CORS context. @param this Server. @return Context. */
static inline void *http_server_get_cors_policy_context(
    struct http_server *this) {
    return this == NULL ? NULL : this->cors_policy_context;
}

/**
 * @brief Injects or clears the completed-request logger.
 *
 * @param this Server.
 * @param callback Logger callback; NULL clears.
 * @param context Borrowed user context outliving the server.
 * @return 0 on success; -1 for invalid arguments.
 */
static inline int http_server_set_log_callback(
    struct http_server *this, http_server_log_callback callback,
    void *context) {
    if (this == NULL || (callback == NULL && context != NULL))
        return -1;
    this->log_callback = callback;
    this->log_context = callback == NULL ? NULL : context;
    return 0;
}

/**
 * @brief Sets the default accepted-connection timeout.
 *
 * @param this Server; must not be NULL.
 * @param timeout_ms Milliseconds; 0 disables.
 *
 * @return Returns 0 on success; -1 for invalid input.
 *
 * @note Applied before parsing the request.
 */
static inline int http_server_set_connection_timeout_ms(struct http_server *this,
                                                        uint32_t timeout_ms) {
    if (this == NULL)
        return -1;
    this->connection_timeout_ms = timeout_ms;
    return 0;
}

/**
 * @brief Enables HTTPS for the next server start.
 *
 * @param this Server; must not be NULL.
 * @param certificate_path PEM certificate-chain path.
 * @param private_key_path PEM private-key path.
 *
 * @return Returns 0 on success; -1 for invalid input or started state.
 *
 * @note Files are loaded when the server starts.
 */
static inline int http_server_enable_tls(struct http_server *this, const char *certificate_path,
                                         const char *private_key_path) {
    if (this == NULL || this->http2_cleartext_enabled ||
        http_server_get_lifecycle_state(this) != HTTP_SERVER_STATE_STOPPED)
        return -1;
    return http_tls_context_configure(&this->tls_context, certificate_path, private_key_path);
}

/**
 * @brief Returns whether HTTPS certificate configuration is present.
 *
 * @param this Server; may be NULL.
 *
 * @return Returns true when TLS has been configured.
 *
 * @note A configured server may still be HTTP until start succeeds.
 */
static inline bool http_server_tls_enabled(struct http_server *this) {
    return this != NULL && http_tls_context_is_configured(&this->tls_context);
}

/**
 * @brief Enables the built-in self-owned HTTP/2 provider for TLS ALPN `h2`.
 *
 * @param this Server with configured TLS; must be stopped.
 * @return 0 on success; -1 for invalid state or registry failure.
 *
 * @note Enabling is idempotent. This does not enable h2c prior knowledge.
 */
static inline int http_server_enable_http2(struct http_server *this) {
    if (this == NULL || !this->initialized || !http_server_tls_enabled(this) ||
        http_server_get_lifecycle_state(this) != HTTP_SERVER_STATE_STOPPED)
        return -1;
    if (this->http2_enabled)
        return 0;
    if (http_protocol_registry_register(
            &this->protocol_registry,
            &http_server_http2_provider) != 0)
        return -1;
    this->http2_enabled = true;
    return 0;
}

/**
 * @brief Reports whether the built-in HTTP/2 provider is registered.
 *
 * @param this Server; may be NULL.
 * @return Non-zero when `h2` is enabled.
 */
static inline bool http_server_http2_enabled(struct http_server *this) {
    return this != NULL && this->http2_enabled;
}

/**
 * @brief Enables HTTP/2 prior-knowledge mode on a plaintext listener.
 *
 * @param this Initialized server without TLS.
 * @return 0 on success; -1 for invalid state/TLS/registry failure.
 *
 * @note This is h2c prior knowledge only. HTTP/1.1 Upgrade is not implemented.
 */
static inline int http_server_enable_http2_cleartext(
    struct http_server *this) {
    if (this == NULL || !this->initialized ||
        http_server_tls_enabled(this) ||
        http_server_get_lifecycle_state(this) != HTTP_SERVER_STATE_STOPPED)
        return -1;
    if (this->http2_cleartext_enabled)
        return 0;
    if (http_protocol_registry_register(
            &this->protocol_registry,
            &http_server_http2_provider) != 0)
        return -1;
    this->http2_enabled = true;
    this->http2_cleartext_enabled = true;
    return 0;
}

/**
 * @brief Returns the number of registered mappings.
 *
 * @param this Server; may be NULL.
 *
 * @return Returns the mapping count.
 *
 * @note Mutex-protected.
 */
static inline size_t http_server_get_route_count(struct http_server *this) {
    size_t count;
    if (this == NULL)
        return 0U;
    pthread_mutex_lock(&this->mutex);
    count = this->route_count;
    pthread_mutex_unlock(&this->mutex);
    return count;
}

/** @brief Reads the route count while the caller owns the server mutex. @param this Server. @return Count. */
static inline size_t http_server_get_route_count_unlocked(
    const struct http_server *this) { return this->route_count; }

/**
 * @brief Returns the number of active exchanges.
 *
 * @param this Server; may be NULL.
 *
 * @return Returns the active count.
 *
 * @note Mutex-protected.
 */
static inline size_t http_server_get_exchange_count(struct http_server *this) {
    size_t count;
    if (this == NULL)
        return 0U;
    pthread_mutex_lock(&this->mutex);
    count = this->exchange_count;
    pthread_mutex_unlock(&this->mutex);
    return count;
}

/** @brief Reads the exchange count while the caller owns the server mutex. @param this Server. @return Count. */
static inline size_t http_server_get_exchange_count_unlocked(
    const struct http_server *this) { return this->exchange_count; }

/**
 * @brief Registers one required request mapping directly on the server.
 *
 * @param this Server; must not be NULL.
 * @param hook Request hook.
 * @param path Service-relative path.
 * @param method GET, HEAD, POST, PUT, PATCH, DELETE or OPTIONS.
 * @param context Hook context.
 *
 * @return Returns the mapping or NULL.
 *
 * @note Duplicate base path, method and path mappings are rejected using priority semantics
 *       only when explicit priority differs after creation.
 */
static inline struct http_route *http_server_route_request(
    struct http_server *this, void (*hook)(void *, struct http_exchange *),
    const char *path, const char *method, void *context) {
    struct http_route *route;
    struct http_route *current;
    struct http_path_parameter path_shape;
    if (this == NULL || hook == NULL || path == NULL || path[0] != '/')
        return NULL;
    if (http_path_parameter_pattern_validate(&path_shape, path, NULL) != 0)
        return NULL;
    route = calloc(1U, sizeof(*route));
    if (route == NULL)
        return NULL;
    if (http_route_init(route, method, path, hook, context) != 0) {
        (void)http_route_release(route);
        free(route);
        return NULL;
    }
    pthread_mutex_lock(&this->mutex);
    if (this->route_count >= CONFIG_PKGTOOL_HTTP_SERVER_MAX_ROUTES) {
        pthread_mutex_unlock(&this->mutex);
        (void)http_route_release(route);
        free(route);
        return NULL;
    }
    for (current = this->route_head; current != NULL;
         current = http_route_get_next(current)) {
        if (http_route_get_method(current) ==
                http_route_get_method(route) &&
            strcmp(http_route_get_base_path(current), "/") == 0 &&
            http_path_parameter_pattern_equal(
                &path_shape, http_route_get_path(current), path) == 1) {
            pthread_mutex_unlock(&this->mutex);
            (void)http_route_release(route);
            free(route);
            return NULL;
        }
    }
    (void)http_route_set_next(route, this->route_head);
    this->route_head = route;
    this->route_count += 1U;
    pthread_mutex_unlock(&this->mutex);
    return route;
}

/**
 * @brief Parses one supported HTTP method without constructing a route mapping.
 *
 * @param this Server used for object-style dispatch.
 * @param text Method text.
 * @param method Output method enum.
 * @return 0 on success; -1 for NULL, unsupported or invalid input.
 */
static inline int http_server_parse_route_method(
    struct http_server *this, const char *text,
    enum http_route_method *method) {
    (void)this;
    if (text == NULL || method == NULL)
        return -1;
    if (strcmp(text, "GET") == 0)
        *method = HTTP_ROUTE_METHOD_GET;
    else if (strcmp(text, "HEAD") == 0)
        *method = HTTP_ROUTE_METHOD_HEAD;
    else if (strcmp(text, "POST") == 0)
        *method = HTTP_ROUTE_METHOD_POST;
    else if (strcmp(text, "PUT") == 0)
        *method = HTTP_ROUTE_METHOD_PUT;
    else if (strcmp(text, "PATCH") == 0)
        *method = HTTP_ROUTE_METHOD_PATCH;
    else if (strcmp(text, "DELETE") == 0)
        *method = HTTP_ROUTE_METHOD_DELETE;
    else if (strcmp(text, "OPTIONS") == 0)
        *method = HTTP_ROUTE_METHOD_OPTIONS;
    else
        return -1;
    return 0;
}

/**
 * @brief Dispatches one parsed exchange to the best route mapping.
 *
 * @param this Server.
 * @param exchange Parsed exchange.
 *
 * @return Returns 1 when a hook ran; 0 when no mapping matched.
 *
 * @note Longest base path wins, then route priority.
 */
static inline int http_server_dispatch(struct http_server *this, struct http_exchange *exchange) {
    struct http_route *route;
    struct http_route *selected = NULL;
    enum http_route_method method;
    char selected_path[CONFIG_PKGTOOL_HTTP_SERVER_PATH_CAPACITY * 2U] = "";
    size_t selected_base_length = 0U;
    size_t selected_literals = 0U;
    if (this == NULL || exchange == NULL)
        return 0;
    if (http_server_parse_route_method(
            this, http_exchange_get_method(exchange), &method) != 0) {
        return 0;
    }
    {
        struct pkgtool_http_message_route *route;
        struct http_path_parameter parameters;
        route = pkgtool_http_message_route_registry_match(
            http_server_get_route_registry(this), this,
            http_exchange_get_method(exchange),
            http_exchange_get_path(exchange), &parameters);
        if (route != NULL) {
            (void)http_path_parameter_release(&parameters);
            http_server_dispatch_callback(this, exchange);
            return 1;
        }
        (void)http_path_parameter_release(&parameters);
    }
    pthread_mutex_lock(&this->mutex);
    for (;;) {
        selected = NULL;
        selected_base_length = 0U;
        selected_literals = 0U;
        for (route = this->route_head; route != NULL;
             route = http_route_get_next(route)) {
            struct http_path_parameter parameters;
            const char *base_path;
            const char *full_path;
            size_t base_length;
            size_t literals = 0U;
            int matched;
            base_path = http_route_get_base_path(route);
            if (http_route_get_method(route) != method ||
                strcmp(base_path, selected_path) == 0)
                continue;
            base_length = http_route_get_base_path_length(route);
            full_path = http_route_get_full_path(route);
            matched = http_path_parameter_match(
                &parameters, full_path, http_exchange_get_path(exchange),
                &literals);
            if (matched != 1) {
                (void)http_path_parameter_release(&parameters);
                continue;
            }
            if (selected == NULL ||
                base_length > selected_base_length ||
                (base_length == selected_base_length &&
                 (literals > selected_literals ||
                  (literals == selected_literals &&
                   http_route_get_priority(route) >
                       http_route_get_priority(selected))))) {
                selected = route;
                selected_base_length = base_length;
                selected_literals = literals;
            }
            (void)http_path_parameter_release(&parameters);
        }
        if (selected == NULL) {
            pthread_mutex_unlock(&this->mutex);
            return 0;
        }
        (void)snprintf(selected_path, sizeof(selected_path), "%s",
                       http_route_get_base_path(selected));
        {
            void (*hook)(void *, struct http_exchange *) = http_route_get_hook(selected);
            void *context = http_route_get_hook_context(selected);
            pthread_mutex_unlock(&this->mutex);
            if (hook != NULL)
                hook(context, exchange);
            return 1;
        }
    }
}

/**
 * @brief Adds one accepted transport session.
 *
 * @param this Server.
 * @param session Session.
 *
 * @return Returns 0 on success; -1 for capacity or invalid input.
 *
 * @note Session count tracks accepted TCP/TLS connections.
 */
static inline int http_server_add_session(
    struct http_server *this, struct http_session *session) {
    if (this == NULL || session == NULL)
        return -1;
    pthread_mutex_lock(&this->mutex);
    if (http_server_get_lifecycle_state(this) != HTTP_SERVER_STATE_RUNNING ||
        this->session_count >= CONFIG_PKGTOOL_HTTP_SERVER_MAX_CONNECTIONS) {
        pthread_mutex_unlock(&this->mutex);
        return -1;
    }
    (void)http_session_set_next(session, this->session_head);
    this->session_head = session;
    this->session_count += 1U;
    pthread_mutex_unlock(&this->mutex);
    return 0;
}

/**
 * @brief Removes one session from the server list.
 *
 * @param this Server.
 * @param session Session.
 * @return 0 on success; -1 when not found.
 */
static inline int http_server_remove_session(
    struct http_server *this, struct http_session *session) {
    struct http_session *previous = NULL;
    struct http_session *current;
    if (this == NULL || session == NULL)
        return -1;
    pthread_mutex_lock(&this->mutex);
    for (current = this->session_head; current != NULL;
         current = http_session_get_next(current)) {
        if (current == session) {
            if (previous == NULL) {
                this->session_head = http_session_get_next(current);
            } else {
                (void)http_session_set_next(
                    previous, http_session_get_next(current));
            }
            if (this->session_count > 0U)
                this->session_count -= 1U;
            pthread_cond_broadcast(&this->cleanup_changed);
            pthread_mutex_unlock(&this->mutex);
            return 0;
        }
        previous = current;
    }
    pthread_mutex_unlock(&this->mutex);
    return -1;
}

/**
 * @brief Unlinks one exchange from the server intrusive list.
 *
 * @param this Server whose mutex is held by the caller.
 * @param exchange Linked exchange.
 * @return 0 on success; -1 when the exchange is not currently linked.
 *
 * @note Previous/next pointers and the active exchange count are updated in
 *       O(1). The caller owns all deferred-release accounting and detach flags.
 */
static inline int http_server_unlink_exchange_locked(
    struct http_server *this, struct http_exchange *exchange) {
    struct http_exchange *previous;
    struct http_exchange *next;
    if (this == NULL || exchange == NULL ||
        !http_exchange_get_server_listed(exchange))
        return -1;
    previous = http_exchange_get_previous(exchange);
    next = http_exchange_get_next(exchange);
    if (previous == NULL)
        this->exchange_head = next;
    else
        (void)http_exchange_set_next(previous, next);
    if (next != NULL)
        (void)http_exchange_set_previous(next, previous);
    if (this->exchange_count > 0U)
        this->exchange_count -= 1U;
    (void)http_exchange_set_next(exchange, NULL);
    (void)http_exchange_set_previous(exchange, NULL);
    (void)http_exchange_set_server_listed(exchange, 0);
    return 0;
}

/**
 * @brief Adds one accepted exchange.
 *
 * @param this Server.
 * @param exchange Exchange.
 *
 * @return Returns 0 on success; -1 for capacity or invalid input.
 *
 * @note Exchange count includes active HTTP streams, not just TCP connections.
 */
static inline int http_server_add_exchange(struct http_server *this,
                                           struct http_exchange *exchange) {
    if (this == NULL || exchange == NULL)
        return -1;
    pthread_mutex_lock(&this->mutex);
    if (http_server_get_lifecycle_state(this) != HTTP_SERVER_STATE_RUNNING ||
        this->exchange_count >= CONFIG_PKGTOOL_HTTP_SERVER_MAX_CONNECTIONS) {
        pthread_mutex_unlock(&this->mutex);
        return -1;
    }
    if (this->exchange_head != NULL)
        (void)http_exchange_set_previous(this->exchange_head, exchange);
    (void)http_exchange_set_previous(exchange, NULL);
    (void)http_exchange_set_next(exchange, this->exchange_head);
    (void)http_exchange_set_server_listed(exchange, 1);
    this->exchange_head = exchange;
    this->exchange_count += 1U;
    pthread_mutex_unlock(&this->mutex);
    return 0;
}

/**
 * @brief Removes one exchange and reserves its deferred release.
 *
 * @param this Server.
 * @param exchange Exchange.
 *
 * @return Returns 0 on success; -1 when not found.
 *
 * @note Removal and pending-release accounting share one critical section so stop
 *       cannot miss a disconnect that is already running.
 */
static inline int http_server_remove_exchange_for_release(struct http_server *this,
                                                          struct http_exchange *exchange) {
    if (this == NULL || exchange == NULL)
        return -1;
    pthread_mutex_lock(&this->mutex);
    if (http_server_unlink_exchange_locked(this, exchange) != 0) {
        pthread_mutex_unlock(&this->mutex);
        return -1;
    }
    this->pending_releases += 1U;
    pthread_mutex_unlock(&this->mutex);
    return 0;
}

/**
 * @brief Removes one exchange without reserving a connection release.
 *
 * @param this Server.
 * @param exchange Exchange.
 * @return 0 on success; -1 when not found.
 *
 * @note Used when a session owns the single connection-release reservation.
 */
static inline int http_server_remove_exchange_without_release(
    struct http_server *this, struct http_exchange *exchange) {
    if (this == NULL || exchange == NULL)
        return -1;
    pthread_mutex_lock(&this->mutex);
    if (http_server_unlink_exchange_locked(this, exchange) != 0) {
        pthread_mutex_unlock(&this->mutex);
        return -1;
    }
    (void)http_exchange_set_detached(exchange, 1);
    pthread_mutex_unlock(&this->mutex);
    return 0;
}

/**
 * @brief Detaches the first exchange belonging to one transport session.
 *
 * @param this Server.
 * @param session Session.
 * @return Detached exchange or NULL.
 *
 * @note Used while one session-level connection-release reservation already
 *       covers every stream belonging to that session.
 */
static inline struct http_exchange *http_server_take_exchange_for_session(
    struct http_server *this, struct http_session *session) {
    struct http_exchange *current;
    if (this == NULL || session == NULL)
        return NULL;
    pthread_mutex_lock(&this->mutex);
    for (current = this->exchange_head; current != NULL;
         current = http_exchange_get_next(current)) {
        if (http_exchange_get_session(current) == session) {
            (void)http_server_unlink_exchange_locked(this, current);
            (void)http_exchange_set_detached(current, 1);
            pthread_mutex_unlock(&this->mutex);
            return current;
        }
    }
    pthread_mutex_unlock(&this->mutex);
    return NULL;
}

/**
 * @brief Runs the server's single deferred connection reaper.
 *
 * @param argument Owning server.
 * @return Always returns NULL.
 *
 * @note Each job leaves the network receive callback before
 *       pkgtool_network_TCP_release_connection is called.
 */
static inline void *http_server_cleanup_worker_callback(void *argument) {
    struct http_server *this = (struct http_server *)argument;
    for (;;) {
        struct http_server_cleanup_job *job;
        struct connection_record *connection;
        pthread_mutex_lock(&this->mutex);
        while (this->cleanup_head == NULL && !this->cleanup_stop)
            pthread_cond_wait(&this->cleanup_changed, &this->mutex);
        if (this->cleanup_head == NULL && this->cleanup_stop) {
            pthread_mutex_unlock(&this->mutex);
            break;
        }
        job = this->cleanup_head;
        this->cleanup_head = http_server_cleanup_job_get_next(job);
        if (this->cleanup_head == NULL)
            this->cleanup_tail = NULL;
        pthread_mutex_unlock(&this->mutex);
        connection = http_server_cleanup_job_get_network_connection(job);
        (void)pkgtool_network_TCP_release_connection(connection);
        (void)http_server_cleanup_job_release(job);
        free(job);
        pthread_mutex_lock(&this->mutex);
        if (this->pending_releases > 0U)
            this->pending_releases -= 1U;
        pthread_cond_broadcast(&this->cleanup_changed);
        pthread_mutex_unlock(&this->mutex);
    }
    return NULL;
}

/**
 * @brief Starts the server's deferred connection reaper.
 *
 * @param this Server with initialized mutex and condition variable.
 * @return 0 on success; -1 when the worker thread cannot be created.
 */
static inline int http_server_cleanup_worker_start(
    struct http_server *this) {
    int create_result;
    if (this == NULL || this->cleanup_thread_started)
        return -1;
    pthread_mutex_lock(&this->mutex);
    this->cleanup_stop = 0;
    pthread_mutex_unlock(&this->mutex);
    create_result = pthread_create(
        &this->cleanup_thread, NULL,
        http_server_cleanup_worker_callback, this);
    if (create_result != 0) {
        pthread_mutex_lock(&this->mutex);
        this->cleanup_stop = 1;
        pthread_mutex_unlock(&this->mutex);
        return -1;
    }
    this->cleanup_thread_started = 1;
    return 0;
}

/**
 * @brief Drains the queue, stops and joins the deferred connection reaper.
 *
 * @param this Server.
 * @return 0 on success; -1 when the worker cannot be joined.
 *
 * @note The caller must wait for pending_releases to reach zero first.
 */
static inline int http_server_cleanup_worker_stop(
    struct http_server *this) {
    if (this == NULL)
        return -1;
    if (!this->cleanup_thread_started)
        return 0;
    pthread_mutex_lock(&this->mutex);
    this->cleanup_stop = 1;
    pthread_cond_broadcast(&this->cleanup_changed);
    pthread_mutex_unlock(&this->mutex);
    if (pthread_join(this->cleanup_thread, NULL) != 0)
        return -1;
    this->cleanup_thread_started = 0;
    pthread_mutex_lock(&this->mutex);
    this->cleanup_stop = 0;
    pthread_mutex_unlock(&this->mutex);
    return 0;
}

/**
 * @brief Cancels one reserved deferred connection release.
 *
 * @param this Server; may be NULL.
 *
 * @return No return value.
 *
 * @note Used when the release job cannot be created after the exchange was detached.
 */
static inline void http_server_cancel_connection_release(struct http_server *this) {
    if (this == NULL)
        return;
    pthread_mutex_lock(&this->mutex);
    if (this->pending_releases > 0U)
        this->pending_releases -= 1U;
    pthread_cond_broadcast(&this->cleanup_changed);
    pthread_mutex_unlock(&this->mutex);
}

/**
 * @brief Reserves one asynchronous connection-release accounting slot.
 *
 * @param this Server.
 * @return 0 on success; -1 for invalid input.
 *
 * @note Used for accepted connections that could not become exchanges.
 */
static inline int http_server_reserve_connection_release(
    struct http_server *this) {
    if (this == NULL)
        return -1;
    pthread_mutex_lock(&this->mutex);
    this->pending_releases += 1U;
    pthread_mutex_unlock(&this->mutex);
    return 0;
}

/**
 * @brief Schedules deferred release of one network connection.
 *
 * @param this Server.
 * @param connection Network connection.
 *
 * @return Returns 0 on success; -1 on allocation or pthread failure.
 *
 * @note The caller must have reserved one pending release with
 *       http_server_remove_exchange_for_release or
 *       http_server_reserve_connection_release.
 */
static inline int http_server_schedule_connection_release(struct http_server *this,
                                                          struct connection_record *connection) {
    struct http_server_cleanup_job *job;
    if (this == NULL || connection == NULL) {
        http_server_cancel_connection_release(this);
        return -1;
    }
    job = malloc(sizeof(*job));
    if (job == NULL ||
        http_server_cleanup_job_init(job, connection) != 0) {
        free(job);
        http_server_cancel_connection_release(this);
        return -1;
    }
    pthread_mutex_lock(&this->mutex);
    if (this->cleanup_tail == NULL) {
        this->cleanup_head = job;
    } else {
        (void)http_server_cleanup_job_set_next(this->cleanup_tail, job);
    }
    this->cleanup_tail = job;
    pthread_cond_broadcast(&this->cleanup_changed);
    pthread_mutex_unlock(&this->mutex);
    return 0;
}

/**
 * @brief Detaches the first transport session for forced release.
 *
 * @param this Server.
 * @return Detached session or NULL.
 *
 * @note One pending connection-release slot is reserved for the session.
 */
static inline struct http_session *http_server_take_session_for_release(
    struct http_server *this) {
    struct http_session *session;
    if (this == NULL)
        return NULL;
    pthread_mutex_lock(&this->mutex);
    session = this->session_head;
    if (session != NULL) {
        this->session_head = http_session_get_next(session);
        (void)http_session_set_next(session, NULL);
        if (this->session_count > 0U)
            this->session_count -= 1U;
        this->pending_releases += 1U;
    }
    pthread_mutex_unlock(&this->mutex);
    return session;
}

/**
 * @brief Restores one detached session after network close failure.
 *
 * @param this Server.
 * @param session Session.
 * @return 0 on success; -1 for invalid input.
 */
static inline int http_server_restore_session(
    struct http_server *this, struct http_session *session) {
    if (this == NULL || session == NULL)
        return -1;
    pthread_mutex_lock(&this->mutex);
    if (this->pending_releases > 0U)
        this->pending_releases -= 1U;
    (void)http_session_set_next(session, this->session_head);
    this->session_head = session;
    this->session_count += 1U;
    pthread_cond_broadcast(&this->cleanup_changed);
    pthread_mutex_unlock(&this->mutex);
    return 0;
}

/**
 * @brief Force-releases one detached transport session.
 *
 * @param this Server.
 * @param session Detached session.
 * @return 0 on success; -1 when network close failed and session was restored.
 */
static inline int http_server_force_release_session(
    struct http_server *this, struct http_session *session) {
    struct connection_record *connection;
    struct http_exchange *exchange;
    struct http_file *file;
    if (this == NULL || session == NULL)
        return -1;
    connection = http_session_get_network_connection(session);
    if (connection != NULL &&
        pkgtool_network_TCP_release_connection(connection) != 0) {
        (void)http_server_restore_session(this, session);
        return -1;
    }
    if (http_session_lock_execution(session) != 0)
        return -1;
    (void)http_session_set_closed(session, true);
    http_server_end_protocol_session(this, session);
    while ((exchange =
                http_server_take_exchange_for_session(
                    this, session)) != NULL) {
        if (http_exchange_get_request_control(exchange) != NULL)
            (void)http_request_control_cancel(
                http_exchange_get_request_control(exchange),
                HTTP_REQUEST_CANCEL_SERVER_STOPPING);
        if (!http_exchange_get_handler_active(exchange) &&
            !http_exchange_get_handler_cleanup_complete(exchange)) {
            file = http_exchange_take_request_file(exchange);
            if (file != NULL)
                (void)http_file_pool_release_file(http_server_get_file_pool(this), file);
            (void)http_exchange_finish_deferred_response(exchange);
        }
        (void)http_exchange_unretain(exchange);
    }
    (void)http_session_unlock_execution(session);
    (void)http_session_unretain(session);
    pthread_mutex_lock(&this->mutex);
    if (this->pending_releases > 0U)
        this->pending_releases -= 1U;
    pthread_cond_broadcast(&this->cleanup_changed);
    pthread_mutex_unlock(&this->mutex);
    return 0;
}

/**
 * @brief Force-closes every detached transport session.
 *
 * @param this Server with listener already stopped.
 * @return 0 on success; -1 when a network worker could not be stopped.
 */
static inline int http_server_force_close_sessions(
    struct http_server *this) {
    struct http_session *session;
    if (this == NULL)
        return -1;
    while ((session = http_server_take_session_for_release(this)) != NULL) {
        if (http_server_force_release_session(this, session) != 0)
            return -1;
    }
    pthread_mutex_lock(&this->mutex);
    while (this->pending_releases != 0U)
        pthread_cond_wait(&this->cleanup_changed, &this->mutex);
    pthread_mutex_unlock(&this->mutex);
    return 0;
}

/**
 * @brief Appends one header collection as CRLF lines.
 *
 * @param this Server used for object-style call.
 * @param headers Header collection.
 * @param output Growable output.
 * @return 0 on success; -1 on invalid data/allocation failure.
 */
static inline int http_server_append_header_lines(
    struct http_server *this, const struct http_header *headers,
    struct pkgtool_http_message_response_output *output) {
    size_t count;
    size_t index;
    if (this == NULL || headers == NULL || output == NULL)
        return -1;
    count = http_header_count((struct http_header *)headers);
    for (index = 0U; index < count; ++index) {
        const char *name;
        const char *value;
        size_t name_length;
        size_t value_length;
        if (http_header_get_at(
                (struct http_header *)headers, index,
                &name, &name_length, &value, &value_length) != 0 ||
            !http_header_name_valid(headers, name, name_length) ||
            !http_header_value_valid(headers, value, value_length) ||
            pkgtool_http_message_response_output_append(
                output, name, name_length) != 0 ||
            pkgtool_http_message_response_output_append(
                output, ": ", 2U) != 0 ||
            pkgtool_http_message_response_output_append(
                output, value, value_length) != 0 ||
            pkgtool_http_message_response_output_append(
                output, "\r\n", 2U) != 0)
            return -1;
    }
    return 0;
}

/**
 * @brief Applies injected CORS headers to one exchange.
 *
 * @param this Server.
 * @param exchange Exchange.
 * @param preflight Non-zero for OPTIONS preflight.
 * @return 1 applied, 0 not applicable, -1 failure.
 */
static inline int http_server_apply_cors_to_exchange(
    struct http_server *this, struct http_exchange *exchange,
    int preflight) {
    struct pkgtool_http_message_response_output output = {NULL, 0U, 0U};
    struct http_header headers;
    const char *origin;
    const char *existing;
    size_t existing_size = 0U;
    int result;
    if (this == NULL || exchange == NULL ||
        this->cors_policy_callback == NULL)
        return 0;
    origin = http_exchange_get_cors_origin(exchange);
    if (origin == NULL || origin[0] == '\0')
        return 0;
    if (http_header_init(&headers) != 0)
        return -1;
    result = this->cors_policy_callback(
        this->cors_policy_context, origin,
        http_exchange_get_cors_request_method(exchange),
        preflight, &headers);
    if (result <= 0) {
        (void)http_header_release(&headers);
        return result;
    }
    existing = http_exchange_get_response_headers(
        exchange, &existing_size);
    if ((existing != NULL && existing_size != 0U &&
         pkgtool_http_message_response_output_append(
             &output, existing, existing_size) != 0) ||
        http_server_append_header_lines(this, &headers, &output) != 0 ||
        http_exchange_set_response_headers(
            exchange, output.data,
            pkgtool_http_message_response_output_get_length(&output)) != 0) {
        free(output.data);
        (void)http_header_release(&headers);
        return -1;
    }
    free(output.data);
    (void)http_header_release(&headers);
    return 1;
}

/**
 * @brief Assigns a unique request ID once headers identify the request.
 *
 * @param this Server.
 * @param exchange Exchange.
 * @return 0 on success; -1 on failure.
 */
static inline int http_server_assign_request_id(
    struct http_server *this, struct http_exchange *exchange) {
    char request_id[CONFIG_PKGTOOL_HTTP_SERVER_REQUEST_ID_CAPACITY];
    uint64_t sequence;
    if (this == NULL || exchange == NULL)
        return -1;
    if (http_exchange_get_request_id(exchange)[0] != '\0')
        return 0;
    if (pthread_mutex_lock(&this->mutex) != 0)
        return -1;
    sequence = ++this->next_request_id;
    (void)pthread_mutex_unlock(&this->mutex);
    (void)snprintf(
        request_id, sizeof(request_id), "req-%016llx",
        (unsigned long long)sequence);
    return http_exchange_set_request_id(exchange, request_id);
}

/**
 * @brief Emits one logger callback for a completed exchange.
 *
 * @param this Server.
 * @param exchange Exchange.
 */
static inline void http_server_log_exchange(
    struct http_server *this, struct http_exchange *exchange) {
    if (this == NULL || exchange == NULL || this->log_callback == NULL)
        return;
    this->log_callback(
        this->log_context, http_exchange_get_request_id(exchange),
        http_exchange_get_method(exchange), http_exchange_get_path(exchange),
        http_exchange_get_response_status(exchange),
        http_exchange_get_response_body_size(exchange));
}

/**
 * @brief Fail-closes one transport session through the reactor timeout path.
 *
 * @param this Server.
 * @param session Transport session.
 */
static inline void http_server_fail_session_transport(
    struct http_server *this, struct http_session *session) {
    struct connection_record *connection;
    if (this == NULL || session == NULL)
        return;
    connection = http_session_get_network_connection(session);
    if (connection != NULL)
        (void)pkgtool_network_TCP_connection_set_timeout(connection, 1U);
}

/**
 * @brief Fail-closes one exchange through the reactor timeout path.
 *
 * @param this Server.
 * @param exchange Exchange whose TLS or HTTP transport failed.
 *
 * @note A one-millisecond deadline is used instead of closing the network
 *       connection inside its reactor callback. The disconnected event then
 *       follows the normal exchange cleanup and deferred-release lifecycle.
 */
static inline void http_server_fail_exchange_transport(
    struct http_server *this, struct http_exchange *exchange) {
    struct connection_record *connection;
    if (this == NULL || exchange == NULL)
        return;
    (void)http_exchange_set_keep_alive(exchange, 0);
    connection = http_exchange_get_network_connection(exchange);
    if (connection != NULL)
        (void)pkgtool_network_TCP_connection_set_timeout(connection, 1U);
}

/**
 * @brief Completes one request cycle and resets reusable request state.
 *
 * @param this Server.
 * @param exchange Exchange.
 * @param send_ok Non-zero when response transmission succeeded.
 * @return 1 when the same connection will serve another request; otherwise 0.
 */
static inline int http_server_complete_exchange_cycle(
    struct http_server *this, struct http_exchange *exchange, int send_ok) {
    int keep_alive;
    if (this == NULL || exchange == NULL)
        return 0;
    keep_alive = send_ok &&
        http_server_get_lifecycle_state(this) == HTTP_SERVER_STATE_RUNNING &&
        http_exchange_get_keep_alive(exchange);
    (void)http_exchange_increment_completed_request_count(exchange);
    if (!keep_alive)
        return 0;
    if (http_exchange_reset_request(exchange) != 0) {
        (void)http_exchange_set_keep_alive(exchange, 0);
        return 0;
    }
    if (http_exchange_get_network_connection(exchange) != NULL) {
        uint32_t timeout = this->keep_alive_timeout_ms != 0U
            ? this->keep_alive_timeout_ms : this->connection_timeout_ms;
        (void)pkgtool_network_TCP_connection_set_timeout(
            http_exchange_get_network_connection(exchange), timeout);
    }
    return 1;
}

/**
 * @brief Sends, logs and completes one response through the shared lifecycle.
 *
 * @param this Server.
 * @param exchange Exchange containing the pending response.
 * @return 1 when the connection remains reusable; otherwise 0.
 *
 * @note Success, parser rejection, CORS preflight and handler responses all use
 *       this single finalization path.
 */
static inline int http_server_finalize_exchange(
    struct http_server *this, struct http_exchange *exchange) {
    struct http_session *session;
    int send_result;
    if (this == NULL || exchange == NULL)
        return 0;
    session = http_exchange_get_session(exchange);
    if (session != NULL &&
        http_session_get_protocol(session) == HTTP_PROTOCOL_HTTP2) {
        struct http2_server_session *state =
            http_session_get_protocol_context(session);
        enum http2_response_sink_result result =
            http2_server_session_send_response(state, exchange);
        if (result == HTTP2_RESPONSE_SINK_BLOCKED)
            return 1;
        if (result == HTTP2_RESPONSE_SINK_ERROR) {
            http_server_fail_session_transport(
                this, session);
            return -1;
        }
        return 1;
    }
    send_result = http_exchange_send_response(exchange);
    if (send_result != 0)
        http_server_fail_exchange_transport(this, exchange);
    (void)http_exchange_finish_deferred_response(exchange);
    http_server_log_exchange(this, exchange);
    return http_server_complete_exchange_cycle(
        this, exchange, send_result == 0);
}

/**
 * @brief Appends one response header line to an owned header string.
 *
 * @param this Server used for object-style call.
 * @param headers Owned header string pointer.
 * @param headers_size Current byte count.
 * @param name Header name.
 * @param value Header value.
 * @return 0 on success; -1 on allocation/invalid input.
 */
static inline int http_server_append_response_header_text(
    struct http_server *this, char **headers, size_t *headers_size,
    const char *name, const char *value) {
    struct pkgtool_http_message_response_output output = {NULL, 0U, 0U};
    if (this == NULL || headers == NULL || headers_size == NULL ||
        name == NULL || value == NULL)
        return -1;
    if (*headers != NULL && *headers_size != 0U &&
        pkgtool_http_message_response_output_append(
            &output, *headers, *headers_size) != 0)
        goto failed;
    if (pkgtool_http_message_response_output_append(
            &output, name, strlen(name)) != 0 ||
        pkgtool_http_message_response_output_append(
            &output, ": ", 2U) != 0 ||
        pkgtool_http_message_response_output_append(
            &output, value, strlen(value)) != 0 ||
        pkgtool_http_message_response_output_append(
            &output, "\r\n", 2U) != 0)
        goto failed;
    free(*headers);
    *headers = output.data;
    *headers_size = output.length;
    return 0;

failed:
    free(output.data);
    return -1;
}

/**
 * @brief Finds one case-insensitive header in CRLF response metadata.
 *
 * @param this Server used for object-style call.
 * @param headers Header text.
 * @param headers_size Header byte count.
 * @param name Header name.
 * @param value Output borrowed value.
 * @param value_length Output value length.
 * @return 1 found, 0 missing, -1 invalid input.
 */
static inline int http_server_response_header_get(
    struct http_server *this, const char *headers, size_t headers_size,
    const char *name, const char **value, size_t *value_length) {
    size_t name_length;
    size_t cursor = 0U;
    (void)this;
    if (value != NULL)
        *value = NULL;
    if (value_length != NULL)
        *value_length = 0U;
    if (headers == NULL || name == NULL)
        return 0;
    name_length = strlen(name);
    while (cursor < headers_size) {
        size_t line_end = cursor;
        size_t colon = cursor;
        while (line_end + 1U < headers_size &&
               !(headers[line_end] == '\r' &&
                 headers[line_end + 1U] == '\n'))
            ++line_end;
        while (colon < line_end && headers[colon] != ':')
            ++colon;
        if (colon > cursor && colon - cursor == name_length &&
            strncasecmp(headers + cursor, name, name_length) == 0) {
            size_t start = colon + 1U;
            while (start < line_end &&
                   (headers[start] == ' ' || headers[start] == '\t'))
                ++start;
            if (value != NULL)
                *value = headers + start;
            if (value_length != NULL)
                *value_length = line_end - start;
            return 1;
        }
        cursor = line_end + 2U;
    }
    return 0;
}

/**
 * @brief Removes one case-insensitive header from CRLF response metadata.
 *
 * @param this Server used for object-style call.
 * @param headers Owned header string pointer.
 * @param headers_size Current byte count.
 * @param name Header name to remove.
 *
 * @return Returns 0 on success; -1 for invalid input or allocation failure.
 *
 * @note The original header string remains unchanged on failure.
 */
static inline int http_server_response_header_remove(
    struct http_server *this, char **headers, size_t *headers_size,
    const char *name) {
    struct pkgtool_http_message_response_output output = {NULL, 0U, 0U};
    size_t name_length;
    size_t cursor = 0U;
    int removed = 0;
    if (this == NULL || headers == NULL || headers_size == NULL ||
        name == NULL)
        return -1;
    if (*headers == NULL || *headers_size == 0U)
        return 0;
    name_length = strlen(name);
    while (cursor < *headers_size) {
        size_t line_end = cursor;
        size_t colon = cursor;
        while (line_end + 1U < *headers_size &&
               !((*headers)[line_end] == '\r' &&
                 (*headers)[line_end + 1U] == '\n'))
            ++line_end;
        while (colon < line_end && (*headers)[colon] != ':')
            ++colon;
        if (colon > cursor && colon - cursor == name_length &&
            strncasecmp(*headers + cursor, name, name_length) == 0) {
            removed = 1;
        } else if (pkgtool_http_message_response_output_append(
                       &output, *headers + cursor, line_end - cursor) != 0 ||
                   pkgtool_http_message_response_output_append(
                       &output, "\r\n", 2U) != 0) {
            free(output.data);
            return -1;
        }
        cursor = line_end + 2U;
    }
    if (!removed) {
        free(output.data);
        return 0;
    }
    free(*headers);
    *headers = output.data;
    *headers_size = output.length;
    return 0;
}

/**
 * @brief Tests weak If-None-Match equality against one response ETag.
 *
 * @param this Server used for object-style call.
 * @param if_none_match Request header value.
 * @param etag Response ETag.
 * @param etag_length ETag byte count.
 * @return 1 when any list member matches, otherwise 0.
 */
static inline int http_server_etag_matches(
    struct http_server *this, const char *if_none_match,
    const char *etag, size_t etag_length) {
    const char *cursor;
    (void)this;
    if (if_none_match == NULL || etag == NULL)
        return 0;
    if (strcmp(if_none_match, "*") == 0)
        return 1;
    if (etag_length >= 2U && etag[0] == 'W' && etag[1] == '/') {
        etag += 2;
        etag_length -= 2U;
    }
    cursor = if_none_match;
    while (*cursor != '\0') {
        const char *end;
        const char *token;
        size_t token_length;
        while (*cursor == ' ' || *cursor == '\t' || *cursor == ',')
            ++cursor;
        token = cursor;
        while (*cursor != '\0' && *cursor != ',')
            ++cursor;
        end = cursor;
        while (end > token &&
               (end[-1] == ' ' || end[-1] == '\t'))
            --end;
        if (end - token >= 2 && token[0] == 'W' && token[1] == '/') {
            token += 2;
        }
        token_length = (size_t)(end - token);
        if (token_length == etag_length &&
            memcmp(token, etag, token_length) == 0)
            return 1;
    }
    return 0;
}

/**
 * @brief Tests one case-insensitive comma-separated header token.
 *
 * @param this Server used for object-style call.
 * @param value Header value.
 * @param token Target token.
 * @return 1 present, otherwise 0.
 */
static inline int http_server_header_has_token(
    struct http_server *this, const char *value, const char *token) {
    size_t token_length;
    const char *cursor;
    (void)this;
    if (value == NULL || token == NULL)
        return 0;
    token_length = strlen(token);
    cursor = value;
    while (*cursor != '\0') {
        const char *start;
        const char *end;
        while (*cursor == ' ' || *cursor == '\t' || *cursor == ',')
            ++cursor;
        start = cursor;
        while (*cursor != '\0' && *cursor != ',')
            ++cursor;
        end = cursor;
        while (end > start &&
               (end[-1] == ' ' || end[-1] == '\t'))
            --end;
        if ((size_t)(end - start) == token_length &&
            strncasecmp(start, token, token_length) == 0)
            return 1;
    }
    return 0;
}

/**
 * @brief Tests whether one Expect header requests the 100-continue flow.
 *
 * @param this Server used for object-style call.
 * @param value Expect header value.
 * @return 1 when the complete trimmed value is 100-continue; otherwise 0.
 *
 * @note The comparison is case-insensitive. Other expectations are rejected by
 *       the caller with 417 because this server has no extension expectation
 *       handlers.
 */
static inline int http_server_expect_is_continue(
    struct http_server *this, const char *value) {
    static const char expected[] = "100-continue";
    const char *end;
    (void)this;
    if (value == NULL)
        return 0;
    while (*value == ' ' || *value == '\t')
        ++value;
    end = value + strlen(value);
    while (end > value && (end[-1] == ' ' || end[-1] == '\t'))
        --end;
    return (size_t)(end - value) == sizeof(expected) - 1U &&
           strncasecmp(value, expected, sizeof(expected) - 1U) == 0;
}

/**
 * @brief Classifies all Expect headers on one parsed request.
 *
 * @param this Server used for object-style call.
 * @param request Parsed request with complete headers.
 * @return 1 for one supported 100-continue, 0 when absent, -1 for duplicate or
 *         unsupported expectations.
 *
 * @note Rejecting duplicate Expect fields prevents a second value from being
 *       silently ignored by first-header lookup.
 */
static inline int http_server_expectation_status(
    struct http_server *this,
    const struct pkgtool_http_message_request *request) {
    const struct pkgtool_http_message *message;
    size_t index;
    int seen = 0;
    if (this == NULL || request == NULL)
        return -1;
    message = pkgtool_http_message_request_get_const_message(request);
    for (index = 0U;
         index < pkgtool_http_message_get_header_count(message);
         ++index) {
        const char *name = pkgtool_http_message_get_header_name(
            message, index);
        if (name == NULL || strcasecmp(name, "Expect") != 0)
            continue;
        if (seen ||
            !http_server_expect_is_continue(
                this, pkgtool_http_message_get_header_value(
                    message, index)))
            return -1;
        seen = 1;
    }
    return seen;
}

/**
 * @brief Sends one HTTP/1.1 100 Continue interim response.
 *
 * @param this Server used for object-style call.
 * @param exchange Accepted exchange with complete request headers.
 * @return 0 on success; -1 on transport or argument failure.
 *
 * @note The interim response has no Content-Length or Connection fields.
 */
static inline int http_server_send_continue(
    struct http_server *this, struct http_exchange *exchange) {
    static const char response[] = "HTTP/1.1 100 Continue\r\n\r\n";
    if (this == NULL || exchange == NULL)
        return -1;
    return http_exchange_write(exchange, response, sizeof(response) - 1U);
}

/**
 * @brief Negotiates keep-alive for the current request.
 *
 * @param this Server.
 * @param exchange Exchange with parsed headers.
 * @param request Parsed request.
 * @return 1 keep-alive, 0 close.
 */
static inline int http_server_negotiate_keep_alive(
    struct http_server *this, struct http_exchange *exchange,
    struct pkgtool_http_message_request *request) {
    const struct pkgtool_http_message *message;
    const char *version;
    size_t index;
    int close_seen = 0;
    int keep_alive_seen = 0;
    if (this == NULL || exchange == NULL || request == NULL ||
        !this->keep_alive_enabled ||
        http_exchange_get_completed_request_count(exchange) + 1U >=
            this->max_requests_per_connection)
        return 0;
    message = pkgtool_http_message_request_get_const_message(request);
    for (index = 0U;
         index < pkgtool_http_message_get_header_count(message);
         ++index) {
        const char *name = pkgtool_http_message_get_header_name(
            message, index);
        const char *value = pkgtool_http_message_get_header_value(
            message, index);
        if (name == NULL || strcasecmp(name, "Connection") != 0)
            continue;
        if (http_server_header_has_token(this, value, "close"))
            close_seen = 1;
        if (http_server_header_has_token(this, value, "keep-alive"))
            keep_alive_seen = 1;
    }
    if (close_seen)
        return 0;
    version = http_exchange_get_request_version(exchange);
    if (strcmp(version, "HTTP/1.1") == 0)
        return 1;
    return strcmp(version, "HTTP/1.0") == 0 &&
        keep_alive_seen;
}

/**
 * @brief Parses one single byte range from the request.
 *
 * @param this Server.
 * @param request Parsed request.
 * @param file_size Complete file size.
 * @param offset Output start byte.
 * @param size Output selected byte count.
 * @return 1 valid, 0 no single range to apply, -1 unsatisfiable/malformed.
 */
static inline int http_server_parse_byte_range(
    struct http_server *this, struct pkgtool_http_message_request *request,
    uint64_t file_size, uint64_t *offset, uint64_t *size) {
    const char *range;
    const char *dash;
    char *end = NULL;
    unsigned long long first;
    unsigned long long last;
    if (offset != NULL)
        *offset = 0U;
    if (size != NULL)
        *size = 0U;
    if (this == NULL || request == NULL || offset == NULL || size == NULL)
        return -1;
    range = pkgtool_http_message_request_header(request, "Range");
    if (range == NULL)
        return 0;
    if (strncmp(range, "bytes=", 6U) != 0)
        return -1;
    range += 6;
    if (strchr(range, ',') != NULL)
        return 0;
    dash = strchr(range, '-');
    if (dash == NULL || file_size == 0U)
        return -1;
    if (dash == range) {
        first = strtoull(dash + 1, &end, 10);
        if (end == dash + 1 || *end != '\0' || first == 0U)
            return -1;
        if ((uint64_t)first > file_size)
            first = file_size;
        *offset = file_size - (uint64_t)first;
        *size = (uint64_t)first;
        return 1;
    }
    first = strtoull(range, &end, 10);
    if (end != dash)
        return -1;
    if (dash[1] == '\0') {
        if ((uint64_t)first >= file_size)
            return -1;
        *offset = (uint64_t)first;
        *size = file_size - (uint64_t)first;
        return 1;
    }
    last = strtoull(dash + 1, &end, 10);
    if (end == dash + 1 || *end != '\0' ||
        (uint64_t)first > (uint64_t)last ||
        (uint64_t)first >= file_size)
        return -1;
    if ((uint64_t)last >= file_size)
        last = file_size - 1U;
    *offset = (uint64_t)first;
    *size = (uint64_t)last - (uint64_t)first + 1U;
    return 1;
}

/**
 * @brief Selects the schema route for one exchange without retaining captures.
 *
 * @param this Server.
 * @param method Request method.
 * @param path Request path.
 * @param route Output matched route.
 * @return 0 on success; -1 for invalid input/matcher failure.
 */
static inline int http_server_match_route(
    struct http_server *this, const char *method, const char *path,
    struct pkgtool_http_message_route **route) {
    struct http_path_parameter parameters;
    if (this == NULL || method == NULL || path == NULL || route == NULL)
        return -1;
    *route = pkgtool_http_message_route_registry_match(
        http_server_get_route_registry(this), this,
        method, path, &parameters);
    (void)http_path_parameter_release(&parameters);
    return 0;
}

/**
 * @brief Resolves the request deadline for one route.
 *
 * @param this Server.
 * @param route Matched route or NULL.
 * @return Milliseconds; zero disables the request deadline.
 */
static inline uint32_t http_server_effective_request_timeout_ms(
    struct http_server *this,
    const struct pkgtool_http_message_route *route) {
    uint32_t route_timeout;
    if (this == NULL)
        return 0U;
    route_timeout = route == NULL ? 0U :
        pkgtool_http_message_route_get_request_timeout_ms(route);
    return route_timeout != 0U ? route_timeout : this->request_timeout_ms;
}

/**
 * @brief Resolves one route lower bound against a server-level ceiling.
 *
 * @param this Server used for object-style dispatch.
 * @param route Matched route or NULL.
 * @param global_limit Server-level hard ceiling.
 * @return Effective byte limit.
 */
static inline size_t http_server_effective_body_limit(
    struct http_server *this,
    const struct pkgtool_http_message_route *route,
    size_t global_limit) {
    size_t route_limit;
    (void)this;
    route_limit = route == NULL ? 0U :
        pkgtool_http_message_route_get_request_body_limit(route);
    if (route_limit == 0U || route_limit > global_limit)
        return global_limit;
    return route_limit;
}

/**
 * @brief Starts one request deadline when headers and route are available.
 *
 * @param this Server.
 * @param exchange Exchange whose request headers are complete.
 * @return 0 on success; -1 on matcher/control failure.
 */
static inline int http_server_start_request_deadline(
    struct http_server *this, struct http_exchange *exchange) {
    struct pkgtool_http_message_route *route = NULL;
    uint32_t timeout;
    if (this == NULL || exchange == NULL ||
        http_server_match_route(
            this, http_exchange_get_method(exchange),
            http_exchange_get_path(exchange), &route) != 0)
        return -1;
    timeout = http_server_effective_request_timeout_ms(this, route);
    return http_request_control_start(
        http_exchange_get_request_control(exchange), timeout);
}

/**
 * @brief Rejects one incomplete request and releases a pending upload file.
 *
 * @param this Server.
 * @param exchange Exchange.
 * @param status HTTP status.
 * @param body Response body.
 * @param body_size Body size.
 */
static inline void http_server_reject_request(
    struct http_server *this, struct http_exchange *exchange, int status,
    const char *body, size_t body_size) {
    struct http_file *file;
    if (this == NULL || exchange == NULL)
        return;
    file = http_exchange_take_request_file(exchange);
    if (file != NULL)
        (void)http_file_pool_release_file(http_server_get_file_pool(this), file);
    (void)http_exchange_set_keep_alive(exchange, 0);
    (void)http_exchange_set_request_complete(exchange, 1);
    (void)http_server_apply_cors_to_exchange(this, exchange, 0);
    (void)http_exchange_set_response(
        exchange, status, "text/plain; charset=utf-8", body, body_size);
    (void)http_server_finalize_exchange(this, exchange);
}

/**
 * @brief Appends plaintext HTTP bytes and dispatches one completed request.
 *
 * Header completion selects whether request-body bytes stay in the bounded
 * exchange buffer or stream directly into an http_file.
 *
 * @param this Server.
 * @param exchange Active exchange.
 * @param data Plaintext bytes.
 * @param data_size Plaintext byte count.
 */
static inline void http_server_process_plaintext(
    struct http_server *this, struct http_exchange *exchange,
    const void *data, size_t data_size) {
    size_t consumed = 0U;
    int result;
    int expect_continue = 0;
    if (this == NULL || exchange == NULL || data == NULL ||
        data_size == 0U || http_exchange_get_request_complete(exchange))
        return;
    if (http_exchange_get_request_size(exchange) == 0U &&
        this->connection_timeout_ms != 0U) {
        (void)pkgtool_network_TCP_connection_set_timeout(
            http_exchange_get_network_connection(exchange),
            this->connection_timeout_ms);
    }
    if (!http_exchange_get_headers_complete(exchange)) {
        result = http_exchange_append_headers(
            exchange, data, data_size, &consumed);
        if (result < 0) {
            (void)http_server_assign_request_id(this, exchange);
            http_server_reject_request(
                this, exchange, 400, "Bad Request", 11U);
            return;
        }
        if (result == 0)
            return;
        data = (const unsigned char *)data + consumed;
        data_size -= consumed;
        if (http_server_assign_request_id(this, exchange) != 0) {
            http_server_reject_request(
                this, exchange, 500,
                "Internal Server Error", 21U);
            return;
        }
        if (http_server_start_request_deadline(this, exchange) != 0) {
            http_server_reject_request(
                this, exchange, 500,
                "Internal Server Error", 21U);
            return;
        }
        {
            struct pkgtool_http_message_request negotiation;
            int expectation;
            const void *request_data =
                http_exchange_get_request_data(exchange, NULL);
            size_t request_size = http_exchange_get_request_size(exchange);
            if (pkgtool_http_message_request_init(
                    &negotiation, (const char *)request_data,
                    request_size) != 0) {
                http_server_reject_request(
                    this, exchange, 400, "Bad Request", 11U);
                return;
            }
            expectation = http_server_expectation_status(
                this, &negotiation);
            if (expectation < 0) {
                (void)pkgtool_http_message_request_release(&negotiation);
                http_server_reject_request(
                    this, exchange, 417, "Expectation Failed", 18U);
                return;
            }
            expect_continue = expectation > 0;
            (void)http_exchange_set_keep_alive(
                exchange,
                http_server_negotiate_keep_alive(
                    this, exchange, &negotiation));
            (void)pkgtool_http_message_request_release(&negotiation);
        }
        if (strcmp(http_exchange_get_method(exchange), "OPTIONS") == 0 &&
            http_exchange_get_cors_origin(exchange)[0] != '\0' &&
            http_exchange_get_cors_request_method(exchange)[0] != '\0') {
            result = http_server_apply_cors_to_exchange(
                this, exchange, 1);
            if (result < 0) {
                http_server_reject_request(
                    this, exchange, 500,
                    "Internal Server Error", 21U);
                return;
            }
            if (result > 0) {
                (void)http_exchange_set_request_complete(exchange, 1);
                (void)http_exchange_set_response(
                    exchange, 204, "text/plain", NULL, 0U);
                (void)http_server_finalize_exchange(this, exchange);
                return;
            }
        }
        {
            struct pkgtool_http_message_route *route = NULL;
            size_t effective_limit;
            size_t memory_limit;
            (void)http_server_match_route(
                this, http_exchange_get_method(exchange),
                http_exchange_get_path(exchange), &route);
            effective_limit = http_server_effective_body_limit(
                this, route, this->file_upload_limit);
            memory_limit = http_server_effective_body_limit(
                this, route, CONFIG_PKGTOOL_HTTP_SERVER_BODY_CAPACITY);
            if (route != NULL &&
                pkgtool_http_message_route_has_request_file(route)) {
            struct http_file *file;
            size_t declared =
                http_exchange_get_declared_body_size(exchange);
            if (declared > effective_limit) {
                http_server_reject_request(
                    this, exchange, 413, "Payload Too Large", 17U);
                return;
            }
            (void)http_exchange_set_request_body_limit(
                exchange, effective_limit);
            file = http_file_pool_request_file_auto(http_server_get_file_pool(this));
            if (file == NULL ||
                http_exchange_set_request_file(exchange, file) != 0) {
                if (file != NULL)
                    (void)http_file_pool_release_file(
                        http_server_get_file_pool(this), file);
                http_server_reject_request(
                    this, exchange, 500,
                    "Internal Server Error", 21U);
                return;
            }
            } else if (http_exchange_get_declared_body_size(exchange) >
                       memory_limit &&
                   !http_exchange_get_transfer_chunked(exchange)) {
                http_server_reject_request(
                    this, exchange, 413, "Payload Too Large", 17U);
                return;
            } else {
                (void)http_exchange_set_request_body_limit(
                    exchange, memory_limit);
            }
        }
        if (expect_continue &&
            strcmp(http_exchange_get_request_version(exchange),
                   "HTTP/1.1") == 0 &&
            (http_exchange_get_declared_body_size(exchange) != 0U ||
             http_exchange_get_transfer_chunked(exchange)) &&
            http_server_send_continue(this, exchange) != 0) {
            http_server_reject_request(
                this, exchange, 500,
                "Internal Server Error", 21U);
            return;
        }
    }
    if (http_exchange_get_transfer_chunked(exchange)) {
        size_t limit = http_exchange_get_request_body_limit(exchange);
        if (limit == 0U)
            limit = http_exchange_get_file_upload_mode(exchange)
                ? this->file_upload_limit
                : CONFIG_PKGTOOL_HTTP_SERVER_BODY_CAPACITY;
        if (data_size == 0U)
            return;
        result = http_exchange_append_chunked_body(
            exchange, data, data_size, limit);
        if (result < 0) {
            int status = result == -2 ? 413 :
                         result == -3 ? 500 : 400;
            const char *body = status == 413 ? "Payload Too Large" :
                               status == 500 ? "Internal Server Error" :
                                               "Bad Request";
            size_t body_size = status == 413 ? 17U :
                               status == 500 ? 21U : 11U;
            http_server_reject_request(
                this, exchange, status, body, body_size);
            return;
        }
        if (result == 0)
            return;
        if (result == 2) {
            (void)http_exchange_set_keep_alive(exchange, 0);
            result = 1;
        }
    } else if (http_exchange_get_declared_body_size(exchange) != 0U) {
        if (data_size == 0U)
            return;
        result = http_exchange_get_file_upload_mode(exchange)
            ? http_exchange_append_file_body(exchange, data, data_size)
            : http_exchange_append_body(exchange, data, data_size);
        if (result < 0) {
            http_server_reject_request(
                this, exchange,
                http_exchange_get_file_upload_mode(exchange) ? 413 : 400,
                http_exchange_get_file_upload_mode(exchange)
                    ? "Payload Too Large" : "Bad Request",
                http_exchange_get_file_upload_mode(exchange) ? 17U : 11U);
            return;
        }
        if (result == 0)
            return;
    }
    if (http_exchange_get_file_upload_mode(exchange)) {
        struct http_file *file = http_exchange_get_request_file(exchange);
        if (file == NULL) {
            http_server_reject_request(
                this, exchange, 500,
                "Internal Server Error", 21U);
            return;
        }
        (void)http_file_set_read_only(file, 1);
    }
    (void)http_exchange_set_request_complete(exchange, 1);
    (void)http_exchange_set_state(exchange, HTTP_EXCHANGE_DISPATCHED);
    if (http_server_schedule_handler(this, exchange) != 0) {
        (void)http_exchange_set_response(
            exchange, 503, "text/plain; charset=utf-8",
            "Service Unavailable", 19U);
        (void)http_server_apply_cors_to_exchange(this, exchange, 0);
        (void)http_server_finalize_exchange(this, exchange);
    }
}

/**
 * @brief Begins one HTTP/1.1 provider session.
 *
 * @param context Provider context.
 * @param server HTTP server.
 * @param session Transport session.
 * @return 0 when an active HTTP/1 exchange exists; -1 otherwise.
 */
static inline int http_server_http1_session_begin_callback(
    void *context, struct http_server *server,
    struct http_session *session) {
    struct http_exchange *exchange;
    (void)context;
    if (server == NULL || session == NULL ||
        http_session_get_active_exchange(session) != NULL)
        return -1;
    exchange = calloc(1U, sizeof(*exchange));
    if (exchange == NULL ||
        http_exchange_init(exchange, session) != 0 ||
        http_server_add_exchange(server, exchange) != 0) {
        (void)http_exchange_unretain(exchange);
        return -1;
    }
    (void)http_session_set_active_exchange(session, exchange);
    return 0;
}

/**
 * @brief Feeds plaintext HTTP/1.1 bytes into the active exchange.
 *
 * @param context Provider context.
 * @param server HTTP server.
 * @param session Transport session.
 * @param data Plaintext bytes.
 * @param size Byte count.
 * @return 0 when accepted; -1 for invalid session state.
 */
static inline int http_server_http1_feed_callback(
    void *context, struct http_server *server,
    struct http_session *session, const void *data, size_t size) {
    struct http_exchange *exchange;
    int result = 0;
    (void)context;
    if (server == NULL || session == NULL)
        return -1;
    if (http_session_lock_execution(session) != 0)
        return -1;
    exchange = http_session_get_active_exchange(session);
    if (http_session_get_closed(session) || exchange == NULL) {
        (void)http_session_unlock_execution(session);
        return -1;
    }
    http_server_process_plaintext(server, exchange, data, size);
    (void)http_session_unlock_execution(session);
    return result;
}

/**
 * @brief Ends one HTTP/1.1 provider session.
 *
 * @param context Provider context.
 * @param server HTTP server.
 * @param session Transport session.
 */
static inline void http_server_http1_session_end_callback(
    void *context, struct http_server *server,
    struct http_session *session) {
    (void)context;
    (void)server;
    (void)session;
}

/**
 * @brief Parses HTTP/2 Content-Length request metadata.
 *
 * @param this Server used for object-style call.
 * @param exchange Structured HTTP/2 exchange.
 * @param declared_size Output declared size.
 * @param present Output presence flag.
 * @return 0 on success; -1 for duplicate/malformed input.
 */
static inline int http_server_http2_content_length(
    struct http_server *this, struct http_exchange *exchange,
    size_t *declared_size, int *present) {
    struct pkgtool_http_message_request *request;
    const struct pkgtool_http_message *message;
    const char *value;
    char *end = NULL;
    unsigned long long parsed;
    size_t count = 0U;
    size_t index;
    (void)this;
    if (declared_size == NULL || present == NULL)
        return -1;
    *declared_size = 0U;
    *present = 0;
    request = http_exchange_get_structured_request(exchange);
    if (request == NULL)
        return -1;
    message = pkgtool_http_message_request_get_const_message(request);
    for (index = 0U;
         index < pkgtool_http_message_get_header_count(message);
         ++index) {
        const char *name = pkgtool_http_message_get_header_name(
            message, index);
        if (name != NULL && strcasecmp(name, "content-length") == 0)
            count += 1U;
    }
    if (count > 1U)
        return -1;
    value = pkgtool_http_message_request_header(
        request, "content-length");
    if (value == NULL)
        return 0;
    if (value[0] == '\0' || value[0] == '-' ||
        (value[0] < '0' || value[0] > '9'))
        return -1;
    parsed = strtoull(value, &end, 10);
    if (end == value || *end != '\0' ||
        parsed > (unsigned long long)SIZE_MAX)
        return -1;
    *declared_size = (size_t)parsed;
    *present = 1;
    return 0;
}

/**
 * @brief Selects memory or http_file storage before HTTP/2 DATA arrives.
 *
 * @param context Server.
 * @param server Server.
 * @param session Transport session.
 * @param exchange HTTP/2 exchange with complete headers.
 * @return 0 on success; -1 for malformed or over-limit content length.
 */
static inline int http_server_http2_body_begin_callback(
    void *context, struct http_server *server, struct http_session *session,
    struct http_exchange *exchange) {
    size_t declared_size = 0U;
    struct pkgtool_http_message_route *route = NULL;
    size_t file_limit;
    size_t memory_limit;
    int present = 0;
    int uses_file;
    (void)context;
    (void)session;
    if (server == NULL || exchange == NULL ||
        http_server_http2_content_length(
            server, exchange, &declared_size, &present) != 0)
        return -1;
    if (http_server_match_route(
            server,
            http_exchange_get_method(exchange),
            http_exchange_get_path(exchange), &route) != 0 ||
        http_server_start_request_deadline(server, exchange) != 0)
        return -1;
    uses_file = route != NULL &&
        pkgtool_http_message_route_has_request_file(route);
    file_limit = http_server_effective_body_limit(
        server, route, server->file_upload_limit);
    memory_limit = http_server_effective_body_limit(
        server, route, CONFIG_PKGTOOL_HTTP_SERVER_BODY_CAPACITY);
    (void)http_exchange_set_request_body_limit(
        exchange, uses_file ? file_limit : memory_limit);
    if (uses_file) {
        struct http_file *file;
        if (present && declared_size > file_limit) {
            (void)http_exchange_set_response(
                exchange, 413, "text/plain; charset=utf-8",
                "Payload Too Large", 17U);
            return 1;
        }
        file = http_file_pool_request_file_auto(http_server_get_file_pool(server));
        if (file == NULL ||
            http_exchange_set_request_file(exchange, file) != 0) {
            if (file != NULL)
                (void)http_file_pool_release_file(
                    http_server_get_file_pool(server), file);
            return -1;
        }
        if (http_exchange_set_h2_body_limit(
                exchange, file_limit) != 0)
            return -1;
        return http_exchange_set_h2_declared_body_size(
            exchange, present ? declared_size : 0U);
    }
    if (present && declared_size > memory_limit) {
        (void)http_exchange_set_response(
            exchange, 413, "text/plain; charset=utf-8",
            "Payload Too Large", 17U);
        return 1;
    }
    if (http_exchange_set_h2_body_limit(
            exchange, memory_limit) != 0)
        return -1;
    return http_exchange_set_h2_declared_body_size(
        exchange, declared_size);
}

/**
 * @brief Allocates and indexes one HTTP/2 stream exchange.
 *
 * @param context Server.
 * @param server Server.
 * @param session Transport session.
 * @param stream_id Stream id.
 * @param method :method.
 * @param target :path.
 * @param exchange Output exchange.
 * @return 0 on success; -1 on allocation/capacity failure.
 */
static inline int http_server_http2_acquire_exchange_callback(
    void *context, struct http_server *server, struct http_session *session,
    uint32_t stream_id, const char *method, const char *target,
    struct http_exchange **exchange) {
    struct http_exchange *created;
    (void)context;
    if (exchange != NULL)
        *exchange = NULL;
    if (server == NULL || session == NULL || exchange == NULL)
        return -1;
    created = calloc(1U, sizeof(*created));
    if (created == NULL ||
        http_exchange_init_h2_request(
            created, session, stream_id, method, target) != 0 ||
        http_server_add_exchange(server, created) != 0) {
        (void)http_exchange_unretain(created);
        return -1;
    }
    *exchange = created;
    return 0;
}

/**
 * @brief Finds one copied extended CONNECT route.
 */
static inline struct http_extended_connect_entry *
http_server_find_extended_connect(
    struct http_server *this, const char *path, const char *protocol) {
    size_t index;
    if (this == NULL || path == NULL || protocol == NULL)
        return NULL;
    for (index = 0U; index < this->extended_connect_count; ++index) {
        if (strcmp(this->extended_connects[index].path, path) == 0 &&
            strcmp(this->extended_connects[index].protocol, protocol) == 0)
            return &this->extended_connects[index];
    }
    return NULL;
}

/**
 * @brief Opens one extended CONNECT route.
 */
static inline int http_server_http2_extended_open_callback(
    struct http_server *server, struct http_session *session,
    struct http_exchange *exchange) {
    struct http_extended_connect_entry *entry;
    int result;
    if (server == NULL || session == NULL || exchange == NULL)
        return -1;
    entry = http_server_find_extended_connect(
        server, http_exchange_get_path(exchange),
        http_exchange_get_connect_protocol(exchange));
    if (entry == NULL) {
        (void)http_exchange_set_response(
            exchange, 404, "text/plain; charset=utf-8",
            "Not Found", 9U);
        (void)http_server_finalize_exchange(server, exchange);
        return 0;
    }
    result = entry->handler(
        entry->context, exchange,
        HTTP_EXTENDED_CONNECT_OPEN, NULL, 0U);
    if (result != 1) {
        (void)http_exchange_set_response(
            exchange, result == 0 ? 404 : 500,
            "text/plain; charset=utf-8",
            result == 0 ? "Not Found" : "Internal Server Error",
            result == 0 ? 9U : 21U);
        (void)http_server_finalize_exchange(server, exchange);
        return 0;
    }
    (void)http_exchange_set_response(
        exchange, 200, "application/octet-stream", NULL, 0U);
    (void)http_exchange_set_extended_connect_accepted(exchange, 1);
    return http2_server_session_start_extended_connect(
        http_session_get_protocol_context(session), exchange);
}

/**
 * @brief Delivers one extended CONNECT DATA or close event.
 */
static inline int http_server_http2_extended_data_callback(
    void *context, struct http_server *server, struct http_session *session,
    struct http_exchange *exchange, const void *data, size_t size,
    int end_stream) {
    struct http_extended_connect_entry *entry;
    int result = 0;
    int retained;
    (void)context;
    if (server == NULL || session == NULL || exchange == NULL ||
        !http_exchange_get_extended_connect_accepted(exchange))
        return -1;
    if (http_exchange_retain(exchange) == NULL)
        return -1;
    retained = 1;
    entry = http_server_find_extended_connect(
        server, http_exchange_get_path(exchange),
        http_exchange_get_connect_protocol(exchange));
    if (entry == NULL) {
        result = -1;
        goto cleanup;
    }
    if (data != NULL || size != 0U)
        result = entry->handler(
            entry->context, exchange,
            HTTP_EXTENDED_CONNECT_DATA, data, size);
    if (result == 0 && end_stream)
        result = entry->handler(
            entry->context, exchange,
            HTTP_EXTENDED_CONNECT_CLOSE, NULL, 0U);
    if (result == 0 && end_stream &&
        !http_exchange_get_extended_connect_send_closed(exchange)) {
        (void)http2_server_session_send_extended_data(
            http_session_get_protocol_context(session), exchange,
            NULL, 0U, 1);
    }
cleanup:
    if (retained != 0)
        (void)http_exchange_unretain(exchange);
    return result;
}

/**
 * @brief Dispatches one complete HTTP/2 request through shared routes.
 *
 * @param context Server.
 * @param server Server.
 * @param session Transport session.
 * @param exchange Complete exchange.
 * @return 0 when response work was started; -1 on failure.
 */
static inline int http_server_http2_dispatch_callback(
    void *context, struct http_server *server, struct http_session *session,
    struct http_exchange *exchange) {
    int result;
    (void)context;
    (void)session;
    if (server == NULL || exchange == NULL)
        return -1;
    if (http_exchange_get_extended_connect(exchange))
        return http_server_http2_extended_open_callback(
            server, session, exchange);
    if (http_server_schedule_handler(server, exchange) != 0) {
        (void)http_exchange_set_response(
            exchange, 503, "text/plain; charset=utf-8",
            "Service Unavailable", 19U);
        result = http_server_finalize_exchange(server, exchange);
    } else {
        result = 0;
    }
    return result < 0 ? -1 : 0;
}

/**
 * @brief Completes one successfully or unsuccessfully transmitted H2 stream.
 *
 * @param context Server.
 * @param server Server.
 * @param session Transport session.
 * @param exchange Exchange.
 * @param send_ok Send-success flag.
 * @return 0 on success; -1 on cleanup failure.
 */
static inline int http_server_http2_complete_callback(
    void *context, struct http_server *server, struct http_session *session,
    struct http_exchange *exchange, int send_ok) {
    struct http_file *pending;
    (void)context;
    if (server == NULL || session == NULL || exchange == NULL)
        return -1;
    if (http_exchange_get_handler_active(exchange) ||
        http_exchange_get_handler_cleanup_complete(exchange)) {
        (void)http_exchange_set_detached(exchange, 1);
        if (http_server_remove_exchange_without_release(
                server, exchange) != 0)
            return -1;
        return http_exchange_unretain(exchange);
    }
    pending = http_exchange_take_request_file(exchange);
    if (pending != NULL)
        (void)http_file_pool_release_file(
            http_server_get_file_pool(server), pending);
    (void)http_exchange_finish_deferred_response(exchange);
    http_server_log_exchange(server, exchange);
    (void)http_session_increment_completed_request_count(session);
    if (http_server_remove_exchange_without_release(
            server, exchange) != 0) {
        return -1;
    }
    (void)http_exchange_unretain(exchange);
    (void)send_ok;
    return 0;
}

/**
 * @brief Begins one self-owned HTTP/2 provider session.
 *
 * @param context Provider context; unused.
 * @param server Server.
 * @param session Transport session.
 * @return 0 on success; -1 on allocation/init failure.
 */
static inline int http_server_http2_session_begin_callback(
    void *context, struct http_server *server, struct http_session *session) {
    struct http2_server_session *state;
    (void)context;
    if (server == NULL || session == NULL ||
        !server->http2_enabled ||
        http_session_get_protocol_context(session) != NULL)
        return -1;
    state = calloc(1U, sizeof(*state));
    if (state == NULL ||
        http2_server_session_init(
            state, server, session,
            http_server_http2_acquire_exchange_callback,
            http_server_http2_dispatch_callback,
            http_server_http2_body_begin_callback,
            http_server_http2_complete_callback,
            http_server_http2_extended_data_callback, NULL) != 0) {
        if (state != NULL) {
            (void)http2_server_session_release(state);
            free(state);
        }
        return -1;
    }
    (void)http_session_set_protocol_context(session, state);
    return 0;
}

/**
 * @brief Feeds decrypted bytes into one HTTP/2 provider session.
 *
 * @param context Provider context; unused.
 * @param server Server.
 * @param session Transport session.
 * @param data Bytes.
 * @param size Byte count.
 * @return 0 on success; -1 on protocol failure.
 */
static inline int http_server_http2_feed_callback(
    void *context, struct http_server *server, struct http_session *session,
    const void *data, size_t size) {
    struct http2_server_session *state;
    int result;
    (void)context;
    if (server == NULL || session == NULL)
        return -1;
    state = http_session_get_protocol_context(session);
    if (state == NULL ||
        http_session_lock_execution(session) != 0)
        return -1;
    result = http_session_get_closed(session) ? -1 :
        http2_server_session_feed(state, data, size);
    (void)http_session_unlock_execution(session);
    return result;
}

/**
 * @brief Ends one HTTP/2 provider session.
 *
 * @param context Provider context; unused.
 * @param server Server.
 * @param session Transport session.
 */
static inline void http_server_http2_session_end_callback(
    void *context, struct http_server *server, struct http_session *session) {
    struct http2_server_session *state;
    (void)context;
    (void)server;
    if (session == NULL)
        return;
    state = http_session_get_protocol_context(session);
    if (state != NULL) {
        (void)http2_server_session_release(state);
        free(state);
        (void)http_session_set_protocol_context(session, NULL);
    }
}

static const struct http_protocol_provider http_server_http1_provider = {
    .family = HTTP_PROTOCOL_HTTP1,
    .alpn_name = "http/1.1",
    .context = NULL,
    .session_begin = http_server_http1_session_begin_callback,
    .feed = http_server_http1_feed_callback,
    .session_end = http_server_http1_session_end_callback
};

static const struct http_protocol_provider http_server_http2_provider = {
    .family = HTTP_PROTOCOL_HTTP2,
    .alpn_name = "h2",
    .context = NULL,
    .session_begin = http_server_http2_session_begin_callback,
    .feed = http_server_http2_feed_callback,
    .session_end = http_server_http2_session_end_callback
};

/**
 * @brief Selects and starts one protocol provider on a session.
 *
 * @param this HTTP server.
 * @param session Transport session.
 * @param family Selected protocol family.
 * @return 0 on success; -1 when provider is absent or session init fails.
 */
static inline int http_server_start_protocol_session(
    struct http_server *this, struct http_session *session,
    enum http_protocol_family family) {
    const struct http_protocol_provider *provider;
    http_protocol_session_begin_callback begin;
    if (this == NULL || session == NULL)
        return -1;
    if (http_session_get_protocol_started(session))
        return http_session_get_protocol(session) == family ? 0 : -1;
    provider = http_protocol_registry_find_family(
        &this->protocol_registry, family);
    if (provider == NULL)
        return -1;
    (void)http_session_set_protocol(session, family);
    (void)http_session_set_protocol_provider(session, provider);
    begin = http_protocol_provider_get_session_begin(provider);
    if (begin != NULL &&
        begin(http_protocol_provider_get_context(provider),
              this, session) != 0) {
        (void)http_session_set_protocol_provider(session, NULL);
        return -1;
    }
    (void)http_session_set_protocol_started(session, true);
    if (family == HTTP_PROTOCOL_HTTP2) {
        struct connection_record *network_connection =
            http_session_get_network_connection(session);
        /*
         * HTTP/2 multiplexes many streams over one long-lived connection, so
         * the HTTP/1.1-style idle deadline must not apply. The reactor treats
         * the deadline as an idle timeout and silently destroys the session
         * during client-side pauses (for example while the peer runs local Git
         * operations between requests). HTTP/2 liveness is handled with
         * PING-based keep-alive; until that is wired up, leave the deadline
         * disabled so a valid multiplexed session is never reaped.
         */
        if (network_connection != NULL)
            (void)pkgtool_network_TCP_connection_set_timeout(
                network_connection, 0U);
    }
    return 0;
}

/**
 * @brief Feeds plaintext bytes through the selected protocol provider.
 *
 * @param this HTTP server.
 * @param session Transport session.
 * @param data Plaintext bytes.
 * @param size Byte count.
 * @return 0 when accepted; -1 when provider state is invalid.
 */
static inline int http_server_feed_protocol_bytes(
    struct http_server *this, struct http_session *session,
    const void *data, size_t size) {
    const struct http_protocol_provider *provider;
    http_protocol_feed_callback feed;
    if (this == NULL || session == NULL)
        return -1;
    provider = http_session_get_protocol_provider(session);
    if (provider == NULL)
        return -1;
    feed = http_protocol_provider_get_feed(provider);
    return feed == NULL ? -1 : feed(
        http_protocol_provider_get_context(provider),
        this, session, data, size);
}

/**
 * @brief Ends the selected protocol provider on one session.
 *
 * @param this HTTP server.
 * @param session Transport session.
 */
static inline void http_server_end_protocol_session(
    struct http_server *this, struct http_session *session) {
    const struct http_protocol_provider *provider;
    http_protocol_session_end_callback end;
    if (this == NULL || session == NULL)
        return;
    provider = http_session_get_protocol_provider(session);
    if (provider == NULL)
        return;
    end = http_protocol_provider_get_session_end(provider);
    if (end != NULL)
        end(http_protocol_provider_get_context(provider), this, session);
    (void)http_session_set_protocol_provider(session, NULL);
    (void)http_session_set_protocol_started(session, false);
    (void)http_session_set_protocol_context(session, NULL);
}

/**
 * @brief Applies the negotiated ALPN protocol to one HTTP session.
 *
 * @param this Server used for object-style call.
 * @param session HTTP transport session.
 * @param tls_session Completed TLS session.
 * @return 0 when no ALPN or http/1.1 was selected; -1 for unsupported protocol.
 */
static inline int http_server_apply_tls_protocol(
    struct http_server *this, struct http_session *session,
    struct http_tls_session *tls_session) {
    static const unsigned char http11[] = "http/1.1";
    const unsigned char *protocol = NULL;
    unsigned int length = 0U;
    int selected;
    if (this == NULL || session == NULL || tls_session == NULL)
        return -1;
    selected = http_tls_session_get_alpn_protocol(
        tls_session, &protocol, &length);
    if (selected < 0)
        return -1;
    if (selected == 0) {
        return http_server_start_protocol_session(
            this, session, HTTP_PROTOCOL_HTTP1);
    }
    if (length == sizeof(http11) - 1U &&
        memcmp(protocol, http11, length) == 0) {
        return http_server_start_protocol_session(
            this, session, HTTP_PROTOCOL_HTTP1);
    }
    if (length == sizeof("h2") - 1U &&
        memcmp(protocol, "h2", length) == 0)
        return http_server_start_protocol_session(
            this, session, HTTP_PROTOCOL_HTTP2);
    return -1;
}

/**
 * @brief Handles accepted network events.
 *
 * @param context Server.
 * @param event Network event.
 * @param network_connection Accepted connection.
 * @param data Bytes.
 * @param data_size Byte count.
 * @param system_error Error.
 *
 * @return No return value.
 *
 * @note Applies timeout before parsing and parses one request.
 */
static inline void http_server_network_callback(
    void *context, int event, struct connection_record *network_connection,
    const void *data, size_t data_size, int system_error) {
    static const char unavailable_response[] =
        "HTTP/1.0 503 Service Unavailable\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
    struct http_server *this = context;
    struct http_session *session = NULL;
    int parse_result;
    int setup_failed = 0;
    (void)system_error;
    if (event == 0) {
        if (this->connection_timeout_ms != 0U) {
            (void)pkgtool_network_TCP_connection_set_timeout(network_connection,
                                                             this->connection_timeout_ms);
        }
        session = calloc(1U, sizeof(*session));
        if (session == NULL ||
            http_session_init(
                session, this, network_connection,
                HTTP_PROTOCOL_HTTP1) != 0 ||
            http_server_add_session(this, session) != 0) {
            if (session != NULL)
            (void)http_session_unretain(session);
            if (!http_server_tls_enabled(this))
                (void)pkgtool_network_TCP_send(
                    network_connection, unavailable_response,
                    sizeof(unavailable_response) - 1U, NULL);
            if (http_server_reserve_connection_release(this) == 0)
                (void)http_server_schedule_connection_release(
                    this, network_connection);
            return;
        }
        (void)pkgtool_network_TCP_connection_set_owner_context(
            network_connection, session);
        if (http_server_tls_enabled(this)) {
            struct http_tls_session *tls_session = calloc(1U, sizeof(*tls_session));
            if (tls_session == NULL ||
                http_tls_session_init(tls_session, &this->tls_context) != 0) {
                if (tls_session != NULL)
                    (void)http_tls_session_release(tls_session);
                free(tls_session);
                setup_failed = 1;
            } else {
                (void)http_session_set_tls_session(session, tls_session);
            }
        } else if (!this->http2_cleartext_enabled &&
                   http_server_start_protocol_session(
                       this, session, HTTP_PROTOCOL_HTTP1) != 0) {
            setup_failed = 1;
        }
        if (setup_failed)
            http_server_fail_session_transport(this, session);
        return;
    }
    if (event == 2) {
        struct http_session *session =
            (struct http_session *)
                pkgtool_network_TCP_connection_owner_context(
                network_connection);
        if (session == NULL || http_session_get_server(session) != this)
            return;
        if (http_server_tls_enabled(this)) {
            struct http_tls_session *tls_session =
                http_session_get_tls_session(session);
            unsigned char plaintext[CONFIG_PKGTOOL_HTTP_SERVER_TLS_IO_CAPACITY];
            if (tls_session == NULL) {
                http_server_fail_session_transport(this, session);
                return;
            }
            parse_result = http_tls_session_feed(tls_session, network_connection, data, data_size);
            if (parse_result < 0) {
                http_server_fail_session_transport(this, session);
                return;
            }
            if (parse_result == 0)
                return;
            if (http_server_apply_tls_protocol(
                    this, session, tls_session) != 0) {
                http_server_fail_session_transport(this, session);
                return;
            }
            for (;;) {
                size_t plaintext_size = 0U;
                parse_result = http_tls_session_read(tls_session, network_connection, plaintext,
                                                     sizeof(plaintext), &plaintext_size);
                if (parse_result < 0) {
                    http_server_fail_session_transport(this, session);
                    break;
                }
                if (parse_result == 0)
                    break;
                if (http_server_feed_protocol_bytes(
                        this, session, plaintext, plaintext_size) != 0) {
                    http_server_fail_session_transport(this, session);
                    break;
                }
            }
            return;
        }
        if (!http_session_get_protocol_started(session) &&
            http_server_start_protocol_session(
                this, session,
                this->http2_cleartext_enabled
                    ? HTTP_PROTOCOL_HTTP2
                    : HTTP_PROTOCOL_HTTP1) != 0) {
            http_server_fail_session_transport(this, session);
            return;
        }
        if (http_server_feed_protocol_bytes(
                this, session, data, data_size) != 0)
            http_server_fail_session_transport(this, session);
        return;
    }
    if (event == 3) {
        struct http_session *session =
            (struct http_session *)
                pkgtool_network_TCP_connection_owner_context(
                network_connection);
        if (session == NULL || http_session_get_server(session) != this)
            return;
        if (http_session_lock_execution(session) != 0)
            return;
        (void)http_session_set_closed(session, true);
        http_server_end_protocol_session(this, session);
        (void)http_server_remove_session(this, session);
        if (http_server_reserve_connection_release(this) != 0)
        {
            (void)http_session_unlock_execution(session);
            return;
        }
        (void)pkgtool_network_TCP_connection_set_owner_context(
            network_connection, NULL);
        for (;;) {
            struct http_exchange *exchange =
                http_server_take_exchange_for_session(this, session);
            struct http_file *pending;
            if (exchange == NULL)
                break;
            if (http_exchange_get_request_control(exchange) != NULL)
                (void)http_request_control_cancel(
                    http_exchange_get_request_control(exchange),
                    HTTP_REQUEST_CANCEL_CLIENT_DISCONNECTED);
            if (!http_exchange_get_handler_active(exchange) &&
                !http_exchange_get_handler_cleanup_complete(exchange)) {
                pending = http_exchange_take_request_file(exchange);
                if (pending != NULL)
                    (void)http_file_pool_release_file(
                        http_server_get_file_pool(this), pending);
                (void)http_exchange_finish_deferred_response(exchange);
            }
            (void)http_exchange_unretain(exchange);
        }
        (void)http_session_unlock_execution(session);
        if (http_server_schedule_connection_release(this, network_connection) != 0) {
            (void)http_session_unretain(session);
            return;
        }
        (void)http_session_unretain(session);
    }
}

/**
 * @brief Waits until all queued and in-progress connection releases finish.
 *
 * @param this Server with initialized cleanup condition variable.
 * @return 0 on success; -1 for invalid input.
 */
static inline int http_server_wait_pending_releases(
    struct http_server *this) {
    if (this == NULL)
        return -1;
    pthread_mutex_lock(&this->mutex);
    while (this->pending_releases != 0U)
        pthread_cond_wait(&this->cleanup_changed, &this->mutex);
    pthread_mutex_unlock(&this->mutex);
    return 0;
}

/**
 * @brief Starts the server listener.
 *
 * @param this Server.
 * @param out_port Output actual port.
 *
 * @return Returns 0 on success; -1 on invalid state or bind failure.
 *
 * @note Connections may be registered before or after start.
 */
static inline int http_server_start(struct http_server *this, uint16_t *out_port) {
    struct listener_record *listener;
    if (this == NULL || !this->initialized)
        return -1;
    if (http_server_transition_lifecycle_state(
            this, HTTP_SERVER_STATE_STOPPED,
            HTTP_SERVER_STATE_STARTING) != 0)
        return -1;
    if (http_tls_context_set_protocol_registry(
            &this->tls_context, &this->protocol_registry) != 0 ||
        http_tls_context_init(&this->tls_context) != 0) {
        (void)http_server_transition_lifecycle_state(
            this, HTTP_SERVER_STATE_STARTING,
            HTTP_SERVER_STATE_STOPPED);
        return -1;
    }
    if (http_server_cleanup_worker_start(this) != 0) {
        (void)http_tls_context_release(&this->tls_context);
        (void)http_server_transition_lifecycle_state(
            this, HTTP_SERVER_STATE_STARTING,
            HTTP_SERVER_STATE_STOPPED);
        return -1;
    }
    if (http_handler_pool_start(
            &this->handler_pool,
            http_server_handler_worker_callback, this,
            http_server_handler_timeout_callback) != 0) {
        (void)http_server_cleanup_worker_stop(this);
        (void)http_tls_context_release(&this->tls_context);
        (void)http_server_transition_lifecycle_state(
            this, HTTP_SERVER_STATE_STARTING,
            HTTP_SERVER_STATE_STOPPED);
        return -1;
    }
    (void)http_server_transition_lifecycle_state(
        this, HTTP_SERVER_STATE_STARTING,
        HTTP_SERVER_STATE_RUNNING);
    listener = pkgtool_network_TCP_request_listen(this->bind_address, this->port, this->backlog,
                                                  this->name, http_server_network_callback, this,
                                                  &this->port);
    if (listener == NULL) {
        (void)http_server_transition_lifecycle_state(
            this, HTTP_SERVER_STATE_RUNNING,
            HTTP_SERVER_STATE_STOPPING);
        (void)http_server_wait_pending_releases(this);
        (void)http_handler_pool_stop(&this->handler_pool);
        (void)http_server_cleanup_worker_stop(this);
        (void)http_tls_context_release(&this->tls_context);
        (void)http_server_transition_lifecycle_state(
            this, HTTP_SERVER_STATE_STOPPING,
            HTTP_SERVER_STATE_STOPPED);
        return -1;
    }
    this->network_listener = listener;
    if (out_port != NULL)
        *out_port = this->port;
    return 0;
}

/**
 * @brief Stops the server listener after exchanges and cleanup complete.
 *
 * @param this Server.
 *
 * @return Returns 0 on success; -1 on active resources or release failure.
 *
 * @note Connection mappings remain for restart.
 */
static inline int http_server_stop(struct http_server *this) {
    struct listener_record *listener;
    if (this == NULL)
        return -1;
    pthread_mutex_lock(&this->mutex);
    if (http_server_get_lifecycle_state(this) != HTTP_SERVER_STATE_RUNNING ||
        this->exchange_count != 0U || this->session_count != 0U) {
        pthread_mutex_unlock(&this->mutex);
        return -1;
    }
    if (http_server_transition_lifecycle_state(
            this, HTTP_SERVER_STATE_RUNNING,
            HTTP_SERVER_STATE_STOPPING) != 0) {
        pthread_mutex_unlock(&this->mutex);
        return -1;
    }
    listener = this->network_listener;
    this->network_listener = NULL;
    pthread_mutex_unlock(&this->mutex);
    if (listener != NULL && pkgtool_network_TCP_release_listener(listener) != 0) {
        pthread_mutex_lock(&this->mutex);
        this->network_listener = listener;
        (void)http_server_transition_lifecycle_state(
            this, HTTP_SERVER_STATE_STOPPING,
            HTTP_SERVER_STATE_RUNNING);
        pthread_mutex_unlock(&this->mutex);
        return -1;
    }
    (void)http_server_wait_pending_releases(this);
    if (http_handler_pool_stop(&this->handler_pool) != 0)
        return -1;
    if (http_server_cleanup_worker_stop(this) != 0)
        return -1;
    (void)http_tls_context_release(&this->tls_context);
    (void)http_server_transition_lifecycle_state(
        this, HTTP_SERVER_STATE_STOPPING,
        HTTP_SERVER_STATE_STOPPED);
    return 0;
}

/**
 * @brief Stops accepting and force-closes all active HTTP connections.
 *
 * @param this Initialized server.
 * @return 0 when listener, exchanges and cleanup jobs are fully stopped; -1
 *         when a worker cannot be stopped or the server is not initialized.
 *
 * @note Intended for process shutdown, configuration reload and operational
 *       cancellation. It must be called from a control thread, never from a
 *       registered handler or network callback. Registered routes remain and a
 *       successful forced stop can be followed by http_server_start.
 */
static inline int http_server_stop_force(struct http_server *this) {
    struct listener_record *listener;
    enum http_server_lifecycle_state prior_state;
    if (this == NULL || !this->initialized)
        return -1;
    pthread_mutex_lock(&this->mutex);
    prior_state = http_server_get_lifecycle_state(this);
    if (prior_state == HTTP_SERVER_STATE_STOPPED &&
        this->network_listener == NULL && this->exchange_count == 0U &&
        this->session_count == 0U && this->pending_releases == 0U &&
        this->cleanup_head == NULL &&
        !this->cleanup_thread_started) {
        pthread_mutex_unlock(&this->mutex);
        return 0;
    }
    if (prior_state == HTTP_SERVER_STATE_STARTING) {
        pthread_mutex_unlock(&this->mutex);
        return -1;
    }
    listener = this->network_listener;
    this->network_listener = NULL;
    if (prior_state != HTTP_SERVER_STATE_STOPPING &&
        http_server_transition_lifecycle_state(
            this, prior_state, HTTP_SERVER_STATE_STOPPING) != 0) {
        pthread_mutex_unlock(&this->mutex);
        return -1;
    }
    pthread_mutex_unlock(&this->mutex);
    if (listener != NULL &&
        pkgtool_network_TCP_release_listener(listener) != 0) {
        pthread_mutex_lock(&this->mutex);
        this->network_listener = listener;
        if (prior_state != HTTP_SERVER_STATE_STOPPING)
            (void)http_server_transition_lifecycle_state(
                this, HTTP_SERVER_STATE_STOPPING, prior_state);
        pthread_mutex_unlock(&this->mutex);
        return -1;
    }
    pthread_mutex_lock(&this->mutex);
    {
        struct http_exchange *exchange = this->exchange_head;
        while (exchange != NULL) {
            struct http_request_control *control =
                http_exchange_get_request_control(exchange);
            if (control != NULL)
                (void)http_request_control_cancel(
                    control, HTTP_REQUEST_CANCEL_SERVER_STOPPING);
            exchange = http_exchange_get_next(exchange);
        }
    }
    pthread_mutex_unlock(&this->mutex);
    if (http_handler_pool_stop(&this->handler_pool) != 0)
        return -1;
    if (http_server_force_close_sessions(this) != 0)
        return -1;
    (void)http_server_wait_pending_releases(this);
    if (http_server_cleanup_worker_stop(this) != 0)
        return -1;
    (void)http_tls_context_release(&this->tls_context);
    (void)http_server_transition_lifecycle_state(
        this, HTTP_SERVER_STATE_STOPPING,
        HTTP_SERVER_STATE_STOPPED);
    return 0;
}

/**
 * @brief Initializes one caller-owned HTTP server object.
 *
 * @param this Caller-owned server storage; must not be NULL.
 * @param name Server name.
 *
 * @return 0 success; -1 when runtime initialization or attachment fails.
 *
 * @note The caller owns the object body and must call http_server_release.
 */
static inline int http_server_init(struct http_server *this, const char *name);

/**
 * @brief Registers one caller-owned protocol provider before start.
 *
 * @param this HTTP server.
 * @param provider Borrowed provider; must outlive server usage.
 * @return 0 on success; -1 for invalid/full/duplicate/running state.
 */
static inline int http_server_register_protocol_provider(
    struct http_server *this,
    const struct http_protocol_provider *provider);

/**
 * @brief Registers one schema-bearing route on a concrete HTTP server.
 *
 * @param this Server.
 * @param registration Complete route registration.
 *
 * @return 0 success; -1 failure.
 */
static inline int http_server_register(
    struct http_server *this,
    const struct pkgtool_http_registration *registration);

/**
 * @brief Requests one user-owned temporary file from this server's cache.
 *
 * @param this Initialized server.
 * @return File pointer owned by the caller, or NULL.
 */
static inline struct http_file *http_server_request_file(
    struct http_server *this);

/**
 * @brief Returns one user-owned file to this server's cache.
 *
 * @param this Owning server.
 * @param file File previously requested from this server.
 * @return 0 on success; -1 when ownership or storage cleanup fails.
 */
static inline int http_server_release_file(
    struct http_server *this, struct http_file *file);

/**
 * @brief Releases one initialized caller-owned HTTP server object.
 *
 * @param this Caller-owned server storage.
 *
 * @return 0 success; -1 if active resources prevent release.
 *
 * @note The function never frees the object body.
 */
static inline int http_server_release(struct http_server *this);

/*
 * Header-library lifecycle and schema dispatch implementation. There is no
 * private .c translation unit and no wrapper object around struct http_server.
 */
#include "../internal/message/include/pkgtool_http_message_request.h"
#include "../internal/pkgtool_http_runtime.h"
#include "../internal/server/internal/http_server_subsystem.h"

/**
 * @brief Dispatches one exchange through the schema route registry.
 *
 * @param context Concrete server.
 * @param exchange Accepted exchange.
 *
 * @return No return value.
 */
static inline void http_server_dispatch_callback(
    void *context, struct http_exchange *exchange) {
    struct http_server *server = (struct http_server *)context;
    struct pkgtool_http_message_request local_request;
    struct pkgtool_http_message_request *request;
    const void *raw;
    size_t raw_length = 0U;
    char *body = NULL;
    const char *content_type = "application/json";
    size_t body_length = 0U;
    int status;
    int http_status;
    int handler_status = 200;
    struct http_file *response_file = NULL;
    void *deferred_response = NULL;
    pkgtool_http_end_handler deferred_end_handler = NULL;
    char *response_headers = NULL;
    size_t response_headers_length = 0U;
    char *response_trailers = NULL;
    size_t response_trailers_length = 0U;
    char file_content_type[256] = "application/octet-stream";
    int response_is_file = 0;
    int response_set = 0;
    int not_modified = 0;
    struct http_file *prebound_file;
    int request_owned = 0;
    request = http_exchange_get_structured_request(exchange);
    if (server == NULL) {
        (void)http_exchange_set_response(
            exchange, 500, "application/json", "{}", 2U);
        return;
    }
    if (request == NULL) {
        raw = http_exchange_get_request_data(exchange, &raw_length);
        if (raw == NULL || raw_length == 0U ||
            pkgtool_http_message_request_init(
                &local_request, (const char *)raw, raw_length) != 0) {
            (void)http_exchange_set_response(
                exchange, 500, "application/json", "{}", 2U);
            return;
        }
        request = &local_request;
        request_owned = 1;
    }
    (void)pkgtool_http_message_request_set_file_pool(
        request, http_server_get_file_pool(server));
    (void)pkgtool_http_message_request_set_request_control(
        request, http_exchange_get_request_control(exchange));
    prebound_file = http_exchange_take_request_file(exchange);
    if (prebound_file != NULL &&
        pkgtool_http_message_request_set_prebound_file(
            request, prebound_file) != 0) {
        (void)http_file_pool_release_file(
            http_server_get_file_pool(server), prebound_file);
        if (request_owned)
            (void)pkgtool_http_message_request_release(request);
        (void)http_exchange_set_response(
            exchange, 500, "application/json", "{}", 2U);
        return;
    }
    if (http_exchange_get_transfer_chunked(exchange)) {
        (void)pkgtool_http_message_set_state(
            pkgtool_http_message_request_get_message(request),
            PKGTOOL_HTTP_MESSAGE_COMPLETE);
        (void)pkgtool_http_message_set_body_length(
            pkgtool_http_message_request_get_message(request),
            prebound_file == NULL
                ? http_exchange_get_body_received(exchange) : 0U);
    }
    status = pkgtool_http_message_route_registry_dispatch_file_owned(
        pkgtool_http_runtime_get_routes(&pkgtool_http_runtime),
        request, NULL, CONFIG_PKGTOOL_HTTP_SERVER_RESPONSE_CAPACITY,
        &body_length, &content_type, &handler_status, &response_file,
        &deferred_response, &deferred_end_handler, &response_headers,
        &response_headers_length, &response_trailers,
        &response_trailers_length, &body, NULL, server);
    if (http_request_control_is_cancelled(
            http_exchange_get_request_control(exchange)) ||
        !http_exchange_claim_handler_completion(exchange)) {
        if (deferred_response != NULL && deferred_end_handler != NULL)
            (void)deferred_end_handler(deferred_response);
        free(body);
        free(response_headers);
        free(response_trailers);
        if (request_owned)
            (void)pkgtool_http_message_request_release(request);
        return;
    }
    http_status = status == 0 ? handler_status :
        status == -2 ? 404 :
        status == -3 ? 400 : 500;
    if (http_status < 100 || http_status > 599)
        http_status = 500;
    if (status == 0 && http_status >= 200 && http_status < 300 &&
        (strcmp(http_exchange_get_method(exchange), "GET") == 0 ||
         strcmp(http_exchange_get_method(exchange), "HEAD") == 0)) {
        const char *etag = NULL;
        size_t etag_length = 0U;
        const char *if_none_match =
            pkgtool_http_message_request_header(
                request, "If-None-Match");
        if (if_none_match != NULL &&
            http_server_response_header_get(
                server, response_headers, response_headers_length,
                "ETag", &etag, &etag_length) == 1 &&
            http_server_etag_matches(
                server, if_none_match, etag, etag_length)) {
            not_modified = 1;
            http_status = 304;
            body_length = 0U;
        }
    }
    if (status == 0 && not_modified && response_file != NULL) {
        if (http_file_get_owner(response_file) !=
                http_server_get_file_pool(server) ||
            http_exchange_set_response_file_range(
                exchange, 304, file_content_type,
                response_file, 0U, 0U) != 0 ||
            http_exchange_set_deferred_response(
                exchange, deferred_response,
                deferred_end_handler) != 0) {
            status = -5;
        } else {
            response_is_file = 1;
            deferred_response = NULL;
            deferred_end_handler = NULL;
        }
    } else if (status == 0 && response_file != NULL) {
        uint64_t file_size = http_file_get_size(response_file);
        uint64_t range_offset = 0U;
        uint64_t range_size = 0U;
        const char *declared_content_type = NULL;
        size_t declared_content_type_length = 0U;
        int range_result;
        if (http_file_get_owner(response_file) !=
                http_server_get_file_pool(server)) {
            status = -5;
        } else {
            int content_type_result = http_server_response_header_get(
                server, response_headers, response_headers_length,
                "Content-Type", &declared_content_type,
                &declared_content_type_length);
            if (content_type_result < 0 ||
                (content_type_result == 1 &&
                 (declared_content_type_length == 0U ||
                  declared_content_type_length >=
                      sizeof(file_content_type)))) {
                status = -5;
            } else if (content_type_result == 1) {
                memcpy(
                    file_content_type, declared_content_type,
                    declared_content_type_length);
                file_content_type[declared_content_type_length] = '\0';
                if (http_server_response_header_remove(
                        server, &response_headers,
                        &response_headers_length, "Content-Type") != 0)
                    status = -5;
            }
        }
        if (status == 0) {
            range_result = http_server_parse_byte_range(
                server, request, file_size, &range_offset, &range_size);
            if (range_result == 0) {
                if (http_server_append_response_header_text(
                        server, &response_headers,
                        &response_headers_length, "Accept-Ranges",
                        "bytes") != 0 ||
                    http_exchange_set_response_file(
                        exchange, http_status,
                        file_content_type, response_file) != 0)
                    status = -5;
            } else {
                char content_range[128];
                if (range_result > 0) {
                    (void)snprintf(
                        content_range, sizeof(content_range),
                        "bytes %llu-%llu/%llu",
                        (unsigned long long)range_offset,
                        (unsigned long long)(
                            range_offset + range_size - 1U),
                        (unsigned long long)file_size);
                    http_status = 206;
                } else {
                    (void)snprintf(
                        content_range, sizeof(content_range),
                        "bytes */%llu",
                        (unsigned long long)file_size);
                    http_status = 416;
                    range_offset = 0U;
                    range_size = 0U;
                }
                if (http_server_append_response_header_text(
                        server, &response_headers,
                        &response_headers_length, "Accept-Ranges",
                        "bytes") != 0 ||
                    http_server_append_response_header_text(
                        server, &response_headers,
                        &response_headers_length, "Content-Range",
                        content_range) != 0 ||
                    http_exchange_set_response_file_range(
                        exchange, http_status,
                        file_content_type, response_file,
                        range_offset, range_size) != 0)
                    status = -5;
            }
            if (status == 0) {
                if (http_exchange_set_deferred_response(
                        exchange, deferred_response,
                        deferred_end_handler) != 0) {
                    status = -5;
                } else {
                    response_is_file = 1;
                    deferred_response = NULL;
                    deferred_end_handler = NULL;
                }
            }
        }
    }
    if (status != 0) {
        if (deferred_response != NULL && deferred_end_handler != NULL)
            (void)deferred_end_handler(deferred_response);
        deferred_response = NULL;
        deferred_end_handler = NULL;
        free(body);
        body = NULL;
        body_length = 2U;
        content_type = "application/json";
    }
    if (status == 0 &&
        response_headers != NULL && response_headers_length != 0U) {
        if (http_exchange_set_response_headers(
                exchange, response_headers,
                response_headers_length) != 0) {
            status = -5;
            http_status = 500;
            free(body);
            body = NULL;
            body_length = 2U;
            content_type = "application/json";
        }
    }
    if (status == 0 &&
        response_trailers != NULL && response_trailers_length != 0U) {
        if (http_exchange_set_response_trailers(
                exchange, response_trailers,
                response_trailers_length) != 0) {
            status = -5;
            http_status = 500;
            free(body);
            body = NULL;
            body_length = 2U;
            content_type = "application/json";
        }
    }
    free(response_headers);
    response_headers = NULL;
    free(response_trailers);
    response_trailers = NULL;
    if (!response_is_file) {
        if (body != NULL) {
            if (http_exchange_set_response_owned(
                    exchange, http_status, content_type,
                    body, body_length) == 0) {
                response_set = 1;
                body = NULL;
            } else {
                free(body);
                body = NULL;
                body_length = 2U;
            }
        }
        if (!response_set) {
            (void)http_exchange_set_response(
                exchange, http_status, content_type,
                body_length == 0U ? NULL : "{}",
                body_length == 0U ? 0U : 2U);
        }
    }
    free(body);
    if (request_owned)
        (void)pkgtool_http_message_request_release(request);
}

/**
 * @brief Queues one complete request for asynchronous business dispatch.
 *
 * @param this Server.
 * @param exchange Complete exchange.
 * @return 0 when queued; -1 when the pool is unavailable or full.
 */
static inline int http_server_schedule_handler(
    struct http_server *this, struct http_exchange *exchange) {
    if (this == NULL || exchange == NULL)
        return -1;
    (void)http_exchange_set_handler_active(exchange, 1);
    if (http_handler_pool_enqueue(&this->handler_pool, exchange) != 0) {
        (void)http_exchange_set_handler_active(exchange, 0);
        return -1;
    }
    return 0;
}

/**
 * @brief Sends one queued server push and dispatches its promised request.
 */
static inline int http_server_http2_push_pending(
    struct http_server *this, struct http_session *session,
    struct http_exchange *exchange) {
    struct http2_server_session *state;
    struct http2_stream *stream;
    struct http_exchange *promised;
    struct pkgtool_http_message_request *parent_request;
    struct pkgtool_http_message_request *promised_request;
    const char *authority;
    int added_to_server = 0;
    int tracked_by_session = 0;
    int promise_sent = 0;
    uint32_t stream_id;
    if (this == NULL || session == NULL || exchange == NULL ||
        !http_exchange_get_push_requested(exchange))
        return 0;
    if (http_session_get_protocol(session) != HTTP_PROTOCOL_HTTP2)
        return 0;
    state = http_session_get_protocol_context(session);
    if (state == NULL)
        return -1;
    if (http2_connection_get_peer_enable_push(&state->connection) == 0U)
        return 0;
    stream = http2_connection_request_server_stream(&state->connection);
    if (stream == NULL)
        return 0;
    stream_id = http2_stream_get_identifier(stream);
    promised = (struct http_exchange *)calloc(1U, sizeof(*promised));
    if (promised == NULL)
        goto push_fail;
    if (http_exchange_init_h2_request(
            promised, session, stream_id, "GET",
            http_exchange_get_push_path(exchange)) != 0)
        goto push_fail;
    parent_request = http_exchange_get_structured_request(exchange);
    promised_request = http_exchange_get_structured_request(promised);
    authority = parent_request == NULL ? NULL :
        pkgtool_http_message_request_header(parent_request, "host");
    if (authority != NULL && authority[0] != '\0' &&
        (promised_request == NULL ||
         http_exchange_append_h2_header(
             promised, "host", 4U, authority, strlen(authority)) != 0))
        goto push_fail;
    if (http_exchange_finish_h2_headers(promised) != 0)
        goto push_fail;
    if (http_exchange_finish_h2_request(promised) != 0)
        goto push_fail;
    if (http_server_add_exchange(this, promised) != 0)
        goto push_fail;
    added_to_server = 1;
    if (http2_server_session_register_pushed_exchange(
            state, promised) != 0)
        goto push_fail;
    tracked_by_session = 1;
    if (http2_server_session_send_push_promise(
            state, exchange, promised) != 0)
        goto push_fail;
    promise_sent = 1;
    if (http_server_schedule_handler(this, promised) != 0)
        goto push_fail;
    return 0;

push_fail:
    if (tracked_by_session != 0)
        (void)http2_server_session_untrack_exchange(state, promised);
    if (added_to_server != 0)
        (void)http_server_remove_exchange_without_release(this, promised);
    if (promise_sent != 0)
        (void)http2_connection_write_rst_stream(
            &state->connection, stream_id, HTTP2_ERROR_INTERNAL);
    if (promised != NULL) {
        (void)http_exchange_unretain(promised);
        (void)http2_connection_release_stream_id(
            &state->connection, stream_id);
    }
    return -1;
}

/**
 * @brief Sends one timeout-owned response without touching handler cleanup.
 *
 * @param context Server.
 * @param exchange Retained timed-out exchange.
 */
static inline void http_server_handler_timeout_callback(
    void *context, struct http_exchange *exchange) {
    struct http_server *server = context;
    struct http_session *session;
    struct http_request_control *control;
    if (server == NULL || exchange == NULL ||
        !http_exchange_claim_handler_completion(exchange))
        return;
    control = http_exchange_get_request_control(exchange);
    if (control != NULL)
        (void)http_request_control_cancel(
            control, HTTP_REQUEST_CANCEL_TIMEOUT);
    if (http_exchange_set_timeout_response(exchange) != 0)
        return;
    (void)http_exchange_set_keep_alive(exchange, 0);
    session = http_exchange_get_session(exchange);
    if (session == NULL || http_session_lock_execution(session) != 0)
        return;
    if (!http_session_get_closed(session) &&
        !http_exchange_get_detached(exchange)) {
        if (http_session_get_protocol(session) == HTTP_PROTOCOL_HTTP2) {
            struct http2_server_session *state =
                http_session_get_protocol_context(session);
            if (state != NULL)
                (void)http2_server_session_send_response(state, exchange);
        } else {
            (void)http_exchange_send_response(exchange);
        }
        http_server_log_exchange(server, exchange);
    }
    (void)http_session_unlock_execution(session);
}

/**
 * @brief Releases handler-owned request resources while session lock is held.
 *
 * @param server Server.
 * @param exchange Handler exchange.
 */
static inline void http_server_cleanup_handler_resources_locked(
    struct http_server *server, struct http_exchange *exchange) {
    struct http_file *pending;
    if (server == NULL || exchange == NULL ||
        http_exchange_get_handler_cleanup_complete(exchange))
        return;
    pending = http_exchange_take_request_file(exchange);
    if (pending != NULL)
        (void)http_file_pool_release_file(http_server_get_file_pool(server), pending);
    (void)http_exchange_finish_deferred_response(exchange);
    (void)http_exchange_set_handler_active(exchange, 0);
    (void)http_exchange_set_handler_cleanup_complete(exchange, 1);
}

/**
 * @brief Executes one queued business handler and finalizes on its session.
 *
 * @param context Server.
 * @param job Ownership-transferred worker job.
 */
static inline void http_server_handler_worker_callback(
    void *context, struct http_handler_job *job) {
    struct http_server *server = context;
    struct http_exchange *exchange;
    struct http_session *session;
    int live = 0;
    if (server == NULL || job == NULL)
        return;
    exchange = job->exchange;
    session = job->session;
    if (http_exchange_get_completion_claimed(exchange))
        goto cleanup_without_response;
    if (http_request_control_is_cancelled(
            http_exchange_get_request_control(exchange))) {
        if (http_request_control_get_reason(
                http_exchange_get_request_control(exchange)) ==
            HTTP_REQUEST_CANCEL_TIMEOUT)
            http_server_handler_timeout_callback(server, exchange);
        else
            (void)http_exchange_claim_handler_completion(exchange);
        goto cleanup_without_response;
    }
    if (!http_server_dispatch(server, exchange) &&
        !http_exchange_get_completion_claimed(exchange))
        (void)http_exchange_set_response(
            exchange, 404, "text/plain; charset=utf-8",
            "Not Found", 9U);
    if (!http_exchange_claim_handler_completion(exchange) &&
        !http_exchange_get_completion_claimed(exchange))
        goto cleanup_without_response;
    if (http_exchange_get_response_frozen(exchange) &&
        http_request_control_is_cancelled(
            http_exchange_get_request_control(exchange)))
        goto cleanup_without_response;
    if (http_session_lock_execution(session) == 0) {
        live = !http_session_get_closed(session) &&
            !http_exchange_get_detached(exchange);
        if (live) {
            if (http_server_http2_push_pending(
                    server, session, exchange) != 0) {
                (void)http_exchange_set_response(
                    exchange, 500, "text/plain; charset=utf-8",
                    "Internal Server Error", 21U);
            }
            if (http_server_apply_cors_to_exchange(
                    server, exchange, 0) < 0) {
                (void)http_exchange_set_response(
                    exchange, 500, "text/plain; charset=utf-8",
                    "Internal Server Error", 21U);
            }
            (void)http_server_finalize_exchange(server, exchange);
        } else {
            (void)http_exchange_set_handler_active(exchange, 0);
        }
        http_server_cleanup_handler_resources_locked(server, exchange);
        (void)http_session_unlock_execution(session);
    } else {
        (void)http_exchange_set_handler_active(exchange, 0);
        http_server_cleanup_handler_resources_locked(server, exchange);
    }
    return;

cleanup_without_response:
    if (http_session_lock_execution(session) == 0) {
        http_server_cleanup_handler_resources_locked(server, exchange);
        (void)http_session_unlock_execution(session);
    } else {
        http_server_cleanup_handler_resources_locked(server, exchange);
    }
}

/**
 * @brief Initializes one server body supplied by the caller.
 *
 * @param this Caller-owned storage; must not be NULL.
 * @param name Server name.
 *
 * @return 0 success; -1 on runtime or attachment failure.
 */
static inline int http_server_init(struct http_server *this, const char *name) {
    const char *value = name == NULL ? "HTTP Server" : name;
    size_t length;
    if (this == NULL)
        return -1;
    length = strlen(value);
    if (length >= sizeof(this->name))
        return -1;
    if (pkgtool_http_runtime_retain(&pkgtool_http_runtime) != 0)
        return -1;
    if (http_server_subsystem_contains(
            pkgtool_http_runtime_get_server(&pkgtool_http_runtime),
            this) != 0) {
        (void)pkgtool_http_runtime_unretain(&pkgtool_http_runtime);
        return -1;
    }
    memset(this, 0, sizeof(*this));
    if (http_protocol_registry_init(&this->protocol_registry) != 0 ||
        http_protocol_registry_register(
            &this->protocol_registry,
            &http_server_http1_provider) != 0) {
        (void)pkgtool_http_runtime_unretain(&pkgtool_http_runtime);
        return -1;
    }
    (void)http_server_set_route_registry(
        this, pkgtool_http_runtime_get_routes(&pkgtool_http_runtime));
    if (pthread_mutex_init(&this->mutex, NULL) != 0) {
        (void)pkgtool_http_runtime_unretain(&pkgtool_http_runtime);
        return -1;
    }
    if (pthread_cond_init(&this->cleanup_changed, NULL) != 0) {
        (void)pthread_mutex_destroy(&this->mutex);
        (void)pkgtool_http_runtime_unretain(&pkgtool_http_runtime);
        return -1;
    }
    if (http_file_pool_init(
            &this->file_pool,
            CONFIG_PKGTOOL_HTTP_SERVER_FILE_DIRECTORY) != 0) {
        (void)pthread_cond_destroy(&this->cleanup_changed);
        (void)pthread_mutex_destroy(&this->mutex);
        (void)pkgtool_http_runtime_unretain(&pkgtool_http_runtime);
        return -1;
    }
    if (http_handler_pool_init(&this->handler_pool, this) != 0) {
        (void)http_file_pool_release(&this->file_pool);
        (void)pthread_cond_destroy(&this->cleanup_changed);
        (void)pthread_mutex_destroy(&this->mutex);
        (void)pkgtool_http_runtime_unretain(&pkgtool_http_runtime);
        return -1;
    }
    memcpy(this->name, value, length + 1U);
    this->port = CONFIG_PKGTOOL_HTTP_SERVER_DEFAULT_PORT;
    this->backlog = CONFIG_PKGTOOL_HTTP_SERVER_DEFAULT_ACCEPT_COUNT;
    this->connection_timeout_ms = CONFIG_PKGTOOL_HTTP_SERVER_DEFAULT_TIMEOUT_MS;
    this->request_timeout_ms =
        CONFIG_PKGTOOL_HTTP_SERVER_DEFAULT_REQUEST_TIMEOUT_MS;
    this->keep_alive_enabled =
        CONFIG_PKGTOOL_HTTP_SERVER_DEFAULT_KEEP_ALIVE_ENABLED;
    this->keep_alive_timeout_ms =
        CONFIG_PKGTOOL_HTTP_SERVER_DEFAULT_KEEP_ALIVE_TIMEOUT_MS;
    this->max_requests_per_connection =
        CONFIG_PKGTOOL_HTTP_SERVER_DEFAULT_MAX_REQUESTS_PER_CONNECTION;
    this->file_upload_limit =
        CONFIG_PKGTOOL_HTTP_SERVER_FILE_UPLOAD_CAPACITY;
    this->initialized = true;
    if (http_server_subsystem_attach(
            pkgtool_http_runtime_get_server(&pkgtool_http_runtime),
            this) != 0) {
        (void)http_server_release(this);
        return -1;
    }
    return 0;
}

/**
 * @brief Requests one user-owned temporary file from this server.
 *
 * @param this Initialized server.
 * @return Heap-owned file whose lifetime belongs to the caller.
 */
static inline struct http_file *http_server_request_file(
    struct http_server *this) {
    if (this == NULL || !this->initialized)
        return NULL;
    return http_file_pool_request_file_auto(&this->file_pool);
}

/**
 * @brief Returns one user-owned file to this server's cache.
 *
 * @param this Owning server.
 * @param file File requested from this server.
 * @return 0 on success; -1 on ownership mismatch or cleanup failure.
 */
static inline int http_server_release_file(
    struct http_server *this, struct http_file *file) {
    if (this == NULL || file == NULL ||
        http_file_get_owner(file) != &this->file_pool)
        return -1;
    return http_file_pool_release_file(&this->file_pool, file);
}

/**
 * @brief Registers one caller-owned protocol provider before start.
 *
 * @param this HTTP server.
 * @param provider Borrowed provider.
 * @return 0 on success; -1 for invalid state/provider.
 */
static inline int http_server_register_protocol_provider(
    struct http_server *this,
    const struct http_protocol_provider *provider) {
    if (this == NULL || provider == NULL || !this->initialized ||
        http_server_get_lifecycle_state(this) != HTTP_SERVER_STATE_STOPPED)
        return -1;
    return http_protocol_registry_register(
        &this->protocol_registry, provider);
}

/**
 * @brief Registers one HTTP/2 extended CONNECT route before start.
 *
 * @param this Server.
 * @param registration Copied path/protocol/callback description.
 * @return 0 on success; -1 for duplicate/full/invalid/running state.
 */
static inline int http_server_register_extended_connect(
    struct http_server *this,
    const struct http_extended_connect_registration *registration) {
    struct http_extended_connect_entry entry;
    size_t index;
    if (this == NULL || registration == NULL || !this->initialized ||
        http_server_get_lifecycle_state(this) != HTTP_SERVER_STATE_STOPPED ||
        http_extended_connect_entry_init(&entry, registration) != 0 ||
        this->extended_connect_count >=
            CONFIG_PKGTOOL_HTTP_SERVER_MAX_EXTENDED_CONNECTS)
        return -1;
    for (index = 0U; index < this->extended_connect_count; ++index) {
        if (strcmp(this->extended_connects[index].path, entry.path) == 0 &&
            strcmp(
                this->extended_connects[index].protocol,
                entry.protocol) == 0)
            return -1;
    }
    this->extended_connects[this->extended_connect_count++] = entry;
    return 0;
}

/**
 * @brief Requests one server-push path through the public server API.
 *
 * @param this Server that owns the exchange.
 * @param exchange HTTP/2 parent request exchange.
 * @param path Absolute promised path.
 * @return 0 on success; -1 for mismatched/invalid objects or oversized path.
 */
static inline int http_server_request_push(
    struct http_server *this, struct http_exchange *exchange,
    const char *path) {
    if (this == NULL || exchange == NULL ||
        http_exchange_get_server(exchange) != this)
        return -1;
    return http_exchange_request_push(exchange, path);
}

/**
 * @brief Sends one HTTP/2 extended CONNECT DATA/end event.
 *
 * @param this Server that owns the exchange.
 * @param exchange Accepted extended CONNECT exchange.
 * @param data DATA bytes; NULL with size 0 closes the send side.
 * @param size Byte count.
 * @param end_stream Non-zero to close after this payload.
 * @return 0 accepted, 1 flow blocked, -1 for invalid state.
 */
static inline int http_server_extended_connect_send(
    struct http_server *this, struct http_exchange *exchange,
    const void *data, size_t size,
    int end_stream) {
    struct http_session *session;
    struct http_server *server;
    int result;
    if (this == NULL || exchange == NULL ||
        http_exchange_get_server(exchange) != this ||
        !http_exchange_get_extended_connect_accepted(exchange))
        return -1;
    session = http_exchange_get_session(exchange);
    server = http_exchange_get_server(exchange);
    if (session == NULL || server == NULL ||
        http_session_get_protocol(session) != HTTP_PROTOCOL_HTTP2)
        return -1;
    result = http2_server_session_send_extended_data(
        http_session_get_protocol_context(session), exchange,
        data, size, end_stream);
    if (end_stream && result >= 0)
        (void)http_exchange_set_extended_connect_send_closed(exchange, 1);
    return result;
}

/**
 * @brief Registers one schema-bearing route on a concrete server.
 *
 * @param this Server.
 * @param registration Route description.
 *
 * @return 0 success; -1 failure.
 */
static inline int http_server_register(
    struct http_server *this,
    const struct pkgtool_http_registration *registration) {
    if (this == NULL || registration == NULL ||
        pkgtool_http_registration_get_method(registration) == NULL ||
        pkgtool_http_registration_get_path(registration) == NULL ||
        pkgtool_http_message_route_registry_count_owned(
            pkgtool_http_runtime_get_routes(&pkgtool_http_runtime),
            this) >= CONFIG_PKGTOOL_HTTP_SERVER_MAX_ROUTES)
        return -1;
    if (pkgtool_http_message_route_registry_register_owned(
            pkgtool_http_runtime_get_routes(&pkgtool_http_runtime),
            registration, this) != 0)
        return -1;
    return 0;
}

/**
 * @brief Releases one caller-owned server and detaches it from the runtime.
 *
 * @param this Caller-owned initialized server.
 *
 * @return 0 success; -1 if active resources prevent release.
 *
 * @note Object storage remains owned by the caller.
 */
static inline int http_server_release(struct http_server *this) {
    struct http_route *route;
    struct http_server_subsystem *owner;
    struct pkgtool_http_runtime *runtime = &pkgtool_http_runtime;
    enum http_server_lifecycle_state state;
    if (this == NULL || this->initialized == 0)
        return -1;
    if (http_server_get_file_count(this) != 0U)
        return -1;
    state = http_server_get_lifecycle_state(this);
    if (state == HTTP_SERVER_STATE_STARTING ||
        state == HTTP_SERVER_STATE_STOPPING)
        return -1;
    if (state == HTTP_SERVER_STATE_RUNNING && http_server_stop(this) != 0)
        return -1;
    owner = http_server_get_owner(this);
    (void)pkgtool_http_message_route_registry_unregister_owner(
        pkgtool_http_runtime_get_routes(runtime), this);
    {
        size_t index;
        for (index = 0U; index < this->extended_connect_count; ++index)
            (void)http_extended_connect_entry_release(
                &this->extended_connects[index]);
        this->extended_connect_count = 0U;
    }
    if (owner != NULL && http_server_subsystem_detach(owner, this) != 0)
        return -1;
    route = http_server_get_route_head(this);
    while (route != NULL) {
        struct http_route *next = http_route_get_next(route);
        (void)http_route_release(route);
        free(route);
        route = next;
    }
    (void)http_server_set_route_head(this, NULL);
    this->route_count = 0U;
    (void)http_tls_context_release(&this->tls_context);
    if (http_handler_pool_release(&this->handler_pool) != 0)
        return -1;
    if (http_file_pool_release(&this->file_pool) != 0)
        return -1;
    (void)http_protocol_registry_release(&this->protocol_registry);
    if (pthread_cond_destroy(&this->cleanup_changed) != 0)
        return -1;
    if (pthread_mutex_destroy(&this->mutex) != 0)
        return -1;
    this->initialized = false;
    this->cors_policy_callback = NULL;
    this->cors_policy_context = NULL;
    this->log_callback = NULL;
    this->log_context = NULL;
    this->route_registry = NULL;
    (void)http_server_set_owner(this, NULL);
    (void)http_server_set_next(this, NULL);
    return pkgtool_http_runtime_unretain(runtime);
}

#endif
