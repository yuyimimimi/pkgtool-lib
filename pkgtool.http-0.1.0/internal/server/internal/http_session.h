/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http_session.h
 * @brief Defines one transport session shared by one or more HTTP streams.
 * @note The session owns network/TLS/protocol state; exchanges own requests.
 */
#ifndef HTTP_SESSION_H
#define HTTP_SESSION_H

#include <stddef.h>
#include <stdbool.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>

#include "http_protocol_provider.h"
#include "http_tls_session.h"
#include "pkgtool_network_port_0.1.0.h"

struct http_server;
struct http_exchange;

struct http_session {
    struct http_server *server;
    struct http_session *next;
    struct connection_record *network_connection;
    struct http_tls_session *tls_session;
    const struct http_protocol_provider *protocol_provider;
    void *protocol_context;
    struct http_exchange *active_exchange;
    size_t completed_request_count;
    enum http_protocol_family protocol;
    _Atomic size_t reference_count;
    _Atomic bool closed;
    pthread_mutex_t execution_mutex;
    bool execution_mutex_initialized;
    bool protocol_started;
};

/**
 * @brief Initializes one caller-owned transport session.
 *
 * @param this Session storage; must not be NULL.
 * @param server Owning HTTP server; must not be NULL.
 * @param network_connection Accepted network connection; must not be NULL.
 * @param protocol Selected HTTP protocol family.
 * @return 0 on success; -1 for invalid input.
 */
static inline int http_session_init(
    struct http_session *this, struct http_server *server,
    struct connection_record *network_connection,
    enum http_protocol_family protocol) {
    if (this == NULL || server == NULL || network_connection == NULL ||
        (protocol != HTTP_PROTOCOL_HTTP1 &&
         protocol != HTTP_PROTOCOL_HTTP2))
        return -1;
    memset(this, 0, sizeof(*this));
    atomic_init(&this->reference_count, 1U);
    atomic_init(&this->closed, false);
    if (pthread_mutex_init(&this->execution_mutex, NULL) != 0)
        return -1;
    this->execution_mutex_initialized = true;
    this->server = server;
    this->network_connection = network_connection;
    this->protocol = protocol;
    return 0;
}

/**
 * @brief Releases session-owned TLS state.
 *
 * @param this Session; must not be NULL.
 * @return 0 on success; -1 for invalid input.
 *
 * @note The caller frees the session body and must not retain active exchanges.
 */
static inline int http_session_release(struct http_session *this) {
    if (this == NULL)
        return -1;
    if (this->tls_session != NULL) {
        (void)http_tls_session_release(this->tls_session);
        free(this->tls_session);
        this->tls_session = NULL;
    }
    this->active_exchange = NULL;
    this->protocol_provider = NULL;
    this->protocol_context = NULL;
    this->protocol_started = false;
    this->network_connection = NULL;
    this->server = NULL;
    if (this->execution_mutex_initialized) {
        (void)pthread_mutex_destroy(&this->execution_mutex);
        this->execution_mutex_initialized = false;
    }
    atomic_store(&this->reference_count, 0U);
    return 0;
}

/**
 * @brief Retains one transport session for an asynchronous operation.
 *
 * @param this Session.
 * @return The retained session, or NULL.
 */
static inline struct http_session *http_session_retain(
    struct http_session *this) {
    if (this == NULL)
        return NULL;
    (void)atomic_fetch_add(&this->reference_count, 1U);
    return this;
}

/**
 * @brief Releases one transport-session reference and frees on zero.
 *
 * @param this Session.
 * @return 0 on success; -1 for invalid input.
 */
static inline int http_session_unretain(struct http_session *this) {
    size_t previous;
    int result;
    if (this == NULL)
        return -1;
    previous = atomic_fetch_sub(&this->reference_count, 1U);
    if (previous != 1U)
        return 0;
    result = http_session_release(this);
    free(this);
    return result;
}

/**
 * @brief Marks one session closed while its execution mutex is held.
 *
 * @param this Session.
 * @return 0 on success; -1 for invalid input.
 */
static inline int http_session_set_closed(
    struct http_session *this, bool value) {
    if (this == NULL)
        return -1;
    atomic_store(&this->closed, value);
    return 0;
}

/**
 * @brief Reads the closed flag.
 *
 * @param this Session.
 * @return Non-zero when closed.
 */
static inline bool http_session_get_closed(struct http_session *this) {
    return this != NULL && atomic_load(&this->closed);
}

/**
 * @brief Locks one session execution mutex.
 *
 * @param this Session.
 * @return 0 on success; -1 for invalid input or lock failure.
 */
static inline int http_session_lock_execution(struct http_session *this) {
    return this == NULL || !this->execution_mutex_initialized
        ? -1 : pthread_mutex_lock(&this->execution_mutex);
}

/**
 * @brief Unlocks one session execution mutex.
 *
 * @param this Session.
 * @return 0 on success; -1 for invalid input or unlock failure.
 */
static inline int http_session_unlock_execution(
    struct http_session *this) {
    return this == NULL || !this->execution_mutex_initialized
        ? -1 : pthread_mutex_unlock(&this->execution_mutex);
}

/** @brief Reads session server. @param this Session. @return Server. */
static inline struct http_server *http_session_get_server(
    const struct http_session *this) {
    return this == NULL ? NULL : this->server;
}

/** @brief Reads next session. @param this Session. @return Next. */
static inline struct http_session *http_session_get_next(
    const struct http_session *this) {
    return this == NULL ? NULL : this->next;
}

/** @brief Sets next session. @param this Session. @param value Next. @return 0/-1. */
static inline int http_session_set_next(
    struct http_session *this, struct http_session *value) {
    if (this == NULL)
        return -1;
    this->next = value;
    return 0;
}

/** @brief Reads network connection. @param this Session. @return Connection. */
static inline struct connection_record *http_session_get_network_connection(
    const struct http_session *this) {
    return this == NULL ? NULL : this->network_connection;
}

/** @brief Reads TLS session. @param this Session. @return TLS session or NULL. */
static inline struct http_tls_session *http_session_get_tls_session(
    const struct http_session *this) {
    return this == NULL ? NULL : this->tls_session;
}

/** @brief Attaches owned TLS session. @param this Session. @param value TLS. @return 0/-1. */
static inline int http_session_set_tls_session(
    struct http_session *this, struct http_tls_session *value) {
    if (this == NULL)
        return -1;
    this->tls_session = value;
    return 0;
}

/** @brief Reads protocol provider. @param this Session. @return Provider or NULL. */
static inline const struct http_protocol_provider *
http_session_get_protocol_provider(const struct http_session *this) {
    return this == NULL ? NULL : this->protocol_provider;
}

/** @brief Sets protocol provider. @param this Session. @param value Provider. @return 0/-1. */
static inline int http_session_set_protocol_provider(
    struct http_session *this,
    const struct http_protocol_provider *value) {
    if (this == NULL)
        return -1;
    this->protocol_provider = value;
    return 0;
}

/** @brief Reads provider session context. @param this Session. @return Context. */
static inline void *http_session_get_protocol_context(
    const struct http_session *this) {
    return this == NULL ? NULL : this->protocol_context;
}

/** @brief Sets provider session context. @param this Session. @param value Context. @return 0/-1. */
static inline int http_session_set_protocol_context(
    struct http_session *this, void *value) {
    if (this == NULL)
        return -1;
    this->protocol_context = value;
    return 0;
}

/** @brief Reads protocol-started flag. @param this Session. @return Flag. */
static inline bool http_session_get_protocol_started(
    const struct http_session *this) {
    return this != NULL && this->protocol_started;
}

/** @brief Sets protocol-started flag. @param this Session. @param value Flag. @return 0/-1. */
static inline int http_session_set_protocol_started(
    struct http_session *this, bool value) {
    if (this == NULL)
        return -1;
    this->protocol_started = value;
    return 0;
}

/** @brief Reads active exchange. @param this Session. @return Exchange or NULL. */
static inline struct http_exchange *http_session_get_active_exchange(
    const struct http_session *this) {
    return this == NULL ? NULL : this->active_exchange;
}

/** @brief Sets active exchange. @param this Session. @param value Exchange. @return 0/-1. */
static inline int http_session_set_active_exchange(
    struct http_session *this, struct http_exchange *value) {
    if (this == NULL)
        return -1;
    this->active_exchange = value;
    return 0;
}

/** @brief Reads completed request count. @param this Session. @return Count. */
static inline size_t http_session_get_completed_request_count(
    const struct http_session *this) {
    return this == NULL ? 0U : this->completed_request_count;
}

/** @brief Increments completed request count. @param this Session. @return New count. */
static inline size_t http_session_increment_completed_request_count(
    struct http_session *this) {
    return this == NULL ? 0U : ++this->completed_request_count;
}

/** @brief Reads selected protocol. @param this Session. @return Protocol. */
static inline enum http_protocol_family http_session_get_protocol(
    const struct http_session *this) {
    return this == NULL ? HTTP_PROTOCOL_HTTP1 : this->protocol;
}

/** @brief Sets selected protocol. @param this Session. @param value Protocol. @return 0/-1. */
static inline int http_session_set_protocol(
    struct http_session *this, enum http_protocol_family value) {
    if (this == NULL)
        return -1;
    this->protocol = value;
    return 0;
}

#endif
