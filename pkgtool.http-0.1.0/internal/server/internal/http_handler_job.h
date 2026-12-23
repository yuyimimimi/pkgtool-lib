/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http_handler_job.h
 * @brief Defines one queued HTTP business-handler job.
 * @note A job retains its exchange and transport session until callback completion.
 */
#ifndef HTTP_HANDLER_JOB_H
#define HTTP_HANDLER_JOB_H

#include "http_exchange.h"
#include "http_session.h"

struct http_server;

/**
 * @brief One FIFO-owned handler job.
 */
struct http_handler_job {
    struct http_handler_job *next;
    struct http_handler_job *active_next;
    struct http_server *server;
    struct http_exchange *exchange;
    struct http_session *session;
};

/**
 * @brief Initializes one handler job and retains its exchange/session.
 *
 * @param this Job.
 * @param server Owning server.
 * @param exchange Complete request exchange.
 * @return 0 on success; -1 for invalid input.
 */
static inline int http_handler_job_init(
    struct http_handler_job *this, struct http_server *server,
    struct http_exchange *exchange) {
    struct http_session *session;
    if (this == NULL || server == NULL || exchange == NULL)
        return -1;
    session = http_exchange_get_session(exchange);
    if (session == NULL)
        return -1;
    memset(this, 0, sizeof(*this));
    this->server = server;
    this->exchange = http_exchange_retain(exchange);
    this->session = http_session_retain(session);
    if (this->exchange == NULL || this->session == NULL) {
        if (this->exchange != NULL)
            (void)http_exchange_unretain(this->exchange);
        if (this->session != NULL)
            (void)http_session_unretain(this->session);
        memset(this, 0, sizeof(*this));
        return -1;
    }
    return 0;
}

/**
 * @brief Releases one handler job and its retained objects.
 *
 * @param this Job.
 * @return 0 on success; -1 for invalid input.
 */
static inline int http_handler_job_release(
    struct http_handler_job *this) {
    if (this == NULL)
        return -1;
    if (this->exchange != NULL)
        (void)http_exchange_unretain(this->exchange);
    if (this->session != NULL)
        (void)http_session_unretain(this->session);
    memset(this, 0, sizeof(*this));
    return 0;
}

#endif
