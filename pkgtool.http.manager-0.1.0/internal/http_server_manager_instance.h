/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http_server_manager_instance.h
 * @brief Defines the unique named-server manager instance.
 */
#ifndef HTTP_SERVER_MANAGER_INSTANCE_H
#define HTTP_SERVER_MANAGER_INSTANCE_H

#include <pthread.h>
#include <stddef.h>

#include "http_server_manager_entry.h"

struct http_server_manager_instance {
    pthread_mutex_t mutex;
    struct http_server_manager_entry *head;
    size_t count;
    int initialized;
};

#endif
