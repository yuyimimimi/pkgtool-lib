/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http_server_cleanup_job.h
 * @brief Defines one queued network-connection release request.
 * @note The owning server allocates, queues and frees this value object.
 */
#ifndef HTTP_SERVER_CLEANUP_JOB_H
#define HTTP_SERVER_CLEANUP_JOB_H

#include <stddef.h>
#include <string.h>

#include "pkgtool_network_port_0.1.0.h"

struct http_server_cleanup_job {
    struct http_server_cleanup_job *next;
    struct connection_record *network_connection;
};

/**
 * @brief Initializes one caller-owned cleanup job.
 *
 * @param this Job storage; must not be NULL.
 * @param network_connection Accepted connection to release; must not be NULL.
 * @return 0 on success; -1 for invalid input.
 */
static inline int http_server_cleanup_job_init(
    struct http_server_cleanup_job *this,
    struct connection_record *network_connection) {
    if (this == NULL || network_connection == NULL)
        return -1;
    memset(this, 0, sizeof(*this));
    this->network_connection = network_connection;
    return 0;
}

/**
 * @brief Releases one caller-owned cleanup job's borrowed references.
 *
 * @param this Job storage; must not be NULL.
 * @return 0 on success; -1 for invalid input.
 *
 * @note This function never frees the object body and never owns the network
 *       connection. The server frees the body after this call.
 */
static inline int http_server_cleanup_job_release(
    struct http_server_cleanup_job *this) {
    if (this == NULL)
        return -1;
    memset(this, 0, sizeof(*this));
    return 0;
}

/**
 * @brief Reads the next queued cleanup job.
 *
 * @param this Job; must not be NULL.
 * @return Next job or NULL.
 */
static inline struct http_server_cleanup_job *
http_server_cleanup_job_get_next(
    const struct http_server_cleanup_job *this) {
    return this == NULL ? NULL : this->next;
}

/**
 * @brief Sets the next queued cleanup job.
 *
 * @param this Job; must not be NULL.
 * @param next Next job or NULL.
 * @return 0 on success; -1 for invalid input.
 */
static inline int http_server_cleanup_job_set_next(
    struct http_server_cleanup_job *this,
    struct http_server_cleanup_job *next) {
    if (this == NULL)
        return -1;
    this->next = next;
    return 0;
}

/**
 * @brief Reads the network connection owned by this cleanup job.
 *
 * @param this Job; must not be NULL.
 * @return Borrowed network connection or NULL.
 */
static inline struct connection_record *
http_server_cleanup_job_get_network_connection(
    const struct http_server_cleanup_job *this) {
    return this == NULL ? NULL : this->network_connection;
}

#endif
