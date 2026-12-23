/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http_server_manager_entry.h
 * @brief Defines one named-server registry entry.
 */
#ifndef HTTP_SERVER_MANAGER_ENTRY_H
#define HTTP_SERVER_MANAGER_ENTRY_H

#include "http_server.h"
#include "pkgtool_http_connection.h"
#include "http_server_manager.h"
#include "../config/http_server_manager_config.h"

struct http_server_manager_entry {
    char name[HTTP_SERVER_MANAGER_NAME_CAPACITY];
    struct http_server *server;
    struct pkgtool_http_connection *connection_head;
    struct http_server_manager_entry *next;
};

#endif
