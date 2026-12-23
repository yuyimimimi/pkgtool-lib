/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file pkgtool_http_connection.h
 * @brief Defines one manager-owned outbound HTTP transport connection slot.
 */
#ifndef PKGTOOL_HTTP_CONNECTION_H
#define PKGTOOL_HTTP_CONNECTION_H

#include <pthread.h>
#include <stddef.h>
#include <stdint.h>

#include "pkgtool_network_port_0.1.0.h"
#include "http_server_manager.h"
#include "../config/http_server_manager_config.h"

struct pkgtool_http_connection {
    struct pkgtool_http_connection *next;
    pthread_mutex_t mutex;
    pthread_cond_t changed;
    char name[HTTP_SERVER_MANAGER_NAME_CAPACITY];
    char host[HTTP_SERVER_MANAGER_HOST_CAPACITY];
    struct connection_record *network_connection;
    void (*event_handler)(
        void *context, struct pkgtool_http_connection *connection,
        enum pkgtool_http_connection_event event,
        const void *data, size_t size, int system_error);
    void *callback_context;
    enum pkgtool_http_connection_state state;
    uint16_t port;
    uint32_t read_timeout_ms;
    size_t bytes_received;
    size_t bytes_sent;
    int terminal_event_sent;
    int initialized;
};

#endif
