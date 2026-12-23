/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http_server_manager.c
 * @brief Implements the unique named HTTP-server lifecycle manager.
 */
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "http_server_manager.h"
#include "http_server_manager_entry.h"
#include "http_server_manager_instance.h"
#include "../config/http_server_manager_config.h"

static struct http_server_manager_instance pkgtool_http_manager = {
    .mutex = PTHREAD_MUTEX_INITIALIZER
};

/**
 * @brief Finds one manager entry while the mutex is held.
 */
static struct http_server_manager_entry *pkgtool_http_manager_find(
    const char *name) {
    struct http_server_manager_entry *entry;
    if (name == NULL)
        return NULL;
    for (entry = pkgtool_http_manager.head; entry != NULL; entry = entry->next) {
        if (strcmp(entry->name, name) == 0)
            return entry;
    }
    return NULL;
}

/**
 * @brief Validates one stable server name.
 */
static int pkgtool_http_manager_name_valid(const char *name) {
    size_t length;
    if (name == NULL)
        return 0;
    length = strlen(name);
    return length > 0U && length < HTTP_SERVER_MANAGER_NAME_CAPACITY;
}

/**
 * @brief Validates one outbound connection host name.
 */
static int pkgtool_http_manager_host_valid(const char *host) {
    size_t length;
    if (host == NULL)
        return 0;
    length = strlen(host);
    return length > 0U && length < HTTP_SERVER_MANAGER_HOST_CAPACITY;
}

/**
 * @brief Tests whether one slot currently owns live outbound I/O.
 */
static int pkgtool_http_manager_connection_active_locked(
    struct pkgtool_http_connection *connection) {
    return connection->state == PKGTOOL_HTTP_CONNECTION_STARTING ||
        connection->state == PKGTOOL_HTTP_CONNECTION_RUNNING ||
        connection->state == PKGTOOL_HTTP_CONNECTION_CLOSING;
}

/**
 * @brief Maps one network event to the public HTTP connection event.
 */
static int pkgtool_http_manager_connection_event_map(
    int network_event, enum pkgtool_http_connection_event *event) {
    if (event == NULL)
        return -1;
    switch (network_event) {
    case PKGTOOL_NETWORK_CONNECTED:
        *event = PKGTOOL_HTTP_CONNECTION_CONNECTED;
        return 0;
    case PKGTOOL_NETWORK_DATA:
        *event = PKGTOOL_HTTP_CONNECTION_DATA;
        return 0;
    case PKGTOOL_NETWORK_DISCONNECTED:
        *event = PKGTOOL_HTTP_CONNECTION_CLOSED;
        return 0;
    default:
        return -1;
    }
}

/**
 * @brief Delivers one outbound network event without blocking the start caller.
 */
static void pkgtool_http_manager_connection_event(
    void *context, int network_event,
    struct connection_record *network_connection,
    const void *data, size_t data_size, int system_error) {
    struct pkgtool_http_connection *connection = context;
    enum pkgtool_http_connection_event event;
    void (*event_handler)(
        void *, struct pkgtool_http_connection *,
        enum pkgtool_http_connection_event, const void *, size_t, int);
    void *callback_context;
    (void)network_connection;
    if (connection == NULL ||
        pkgtool_http_manager_connection_event_map(network_event, &event) != 0)
        return;
    if (event == PKGTOOL_HTTP_CONNECTION_CONNECTED)
        return;
    pthread_mutex_lock(&connection->mutex);
    while (connection->state == PKGTOOL_HTTP_CONNECTION_STARTING)
        pthread_cond_wait(&connection->changed, &connection->mutex);
    if (connection->state != PKGTOOL_HTTP_CONNECTION_RUNNING) {
        pthread_mutex_unlock(&connection->mutex);
        return;
    }
    if (event == PKGTOOL_HTTP_CONNECTION_DATA) {
        connection->bytes_received += data_size;
    } else if (event == PKGTOOL_HTTP_CONNECTION_CLOSED) {
        if (connection->terminal_event_sent) {
            pthread_mutex_unlock(&connection->mutex);
            return;
        }
        connection->terminal_event_sent = 1;
        if (system_error != 0) {
            event = PKGTOOL_HTTP_CONNECTION_ERROR;
            connection->state = PKGTOOL_HTTP_CONNECTION_FAILED;
        } else {
            connection->state = PKGTOOL_HTTP_CONNECTION_STOPPED;
        }
        pthread_cond_broadcast(&connection->changed);
    }
    event_handler = connection->event_handler;
    callback_context = connection->callback_context;
    pthread_mutex_unlock(&connection->mutex);
    if (event_handler != NULL)
        event_handler(
            callback_context, connection, event, data, data_size,
            system_error);
}

/**
 * @brief Initializes one pointer-stable connection slot.
 */
static int pkgtool_http_manager_connection_init(
    struct pkgtool_http_connection *connection) {
    if (connection == NULL) {
        errno = EINVAL;
        return -1;
    }
    memset(connection, 0, sizeof(*connection));
    if (pthread_mutex_init(&connection->mutex, NULL) != 0)
        return -1;
    if (pthread_cond_init(&connection->changed, NULL) != 0) {
        pthread_mutex_destroy(&connection->mutex);
        return -1;
    }
    connection->state = PKGTOOL_HTTP_CONNECTION_RECYCLED;
    connection->initialized = 1;
    return 0;
}

/**
 * @brief Resets one recycled slot into a configured state.
 */
static void pkgtool_http_manager_connection_configure_locked(
    struct pkgtool_http_connection *connection,
    const struct pkgtool_http_connection_config *config) {
    (void)snprintf(
        connection->name, sizeof(connection->name), "%s", config->name);
    (void)snprintf(
        connection->host, sizeof(connection->host), "%s", config->host);
    connection->port = config->port;
    connection->read_timeout_ms = config->read_timeout_ms;
    connection->network_connection = NULL;
    connection->event_handler = NULL;
    connection->callback_context = NULL;
    connection->bytes_received = 0U;
    connection->bytes_sent = 0U;
    connection->terminal_event_sent = 0;
    connection->state = PKGTOOL_HTTP_CONNECTION_CONFIGURED;
}

/**
 * @brief Counts total and live slots for one named server.
 */
static void pkgtool_http_manager_connection_counts_locked(
    const struct http_server_manager_entry *entry,
    size_t *slot_count, size_t *active_count) {
    struct pkgtool_http_connection *connection;
    size_t slots = 0U;
    size_t active = 0U;
    for (connection = entry->connection_head; connection != NULL;
         connection = connection->next) {
        slots += 1U;
        pthread_mutex_lock(&connection->mutex);
        if (pkgtool_http_manager_connection_active_locked(connection))
            active += 1U;
        pthread_mutex_unlock(&connection->mutex);
    }
    if (slot_count != NULL)
        *slot_count = slots;
    if (active_count != NULL)
        *active_count = active;
}

/**
 * @brief Releases and frees every pointer-stable slot of one server.
 */
static void pkgtool_http_manager_release_connections(
    struct http_server_manager_entry *entry) {
    struct pkgtool_http_connection *connection;
    if (entry == NULL)
        return;
    connection = entry->connection_head;
    entry->connection_head = NULL;
    while (connection != NULL) {
        struct pkgtool_http_connection *next = connection->next;
        (void)pkgtool_http_connection_release(connection);
        (void)pthread_cond_destroy(&connection->changed);
        (void)pthread_mutex_destroy(&connection->mutex);
        free(connection);
        connection = next;
    }
}

/**
 * @brief Applies one public request to a private server instance.
 */
static int pkgtool_http_manager_configure_server(
    struct http_server *server,
    const struct pkgtool_http_server_config *config) {
    int has_certificate =
        config->certificate_path != NULL &&
        config->certificate_path[0] != '\0';
    int has_private_key =
        config->private_key_path != NULL &&
        config->private_key_path[0] != '\0';
    if (has_certificate != has_private_key ||
        (config->enable_http2 != 0 && !has_certificate) ||
        (config->keep_alive_enabled != 0 &&
         config->keep_alive_enabled != 1)) {
        errno = EINVAL;
        return -1;
    }
    if (http_server_set_bind_address(
            server,
            config->bind_address == NULL || config->bind_address[0] == '\0'
                ? "0.0.0.0" : config->bind_address) != 0 ||
        http_server_set_port(server, config->port) != 0 ||
        (config->backlog > 0 &&
         http_server_set_backlog(server, config->backlog) != 0) ||
        http_server_set_connection_timeout_ms(
            server, config->connection_timeout_ms) != 0 ||
        http_server_set_request_timeout_ms(
            server, config->request_timeout_ms) != 0 ||
        http_server_set_keep_alive_enabled(
            server, config->keep_alive_enabled) != 0 ||
        http_server_set_keep_alive_timeout_ms(
            server, config->keep_alive_timeout_ms) != 0 ||
        (config->max_requests_per_connection > 0U &&
         http_server_set_max_requests_per_connection(
             server, config->max_requests_per_connection) != 0)) {
        errno = EINVAL;
        return -1;
    }
    if (config->file_memory_cache_size > 0U &&
        http_server_set_file_memory_cache_size(
            server, config->file_memory_cache_size) != 0) {
        errno = EINVAL;
        return -1;
    }
    if (config->file_cache_size > 0U &&
        http_server_set_file_cache_size(
            server, config->file_cache_size) != 0) {
        errno = EINVAL;
        return -1;
    }
    if (config->file_block_size > 0U &&
        http_server_set_file_block_size(
            server, config->file_block_size) != 0) {
        errno = EINVAL;
        return -1;
    }
    if (config->file_table_levels > 0U &&
        http_server_set_file_table_levels(
            server, config->file_table_levels) != 0) {
        errno = EINVAL;
        return -1;
    }
    if (config->file_upload_limit > 0U &&
        http_server_set_file_upload_limit(
            server, config->file_upload_limit) != 0) {
        errno = EINVAL;
        return -1;
    }
    if (has_certificate &&
        http_server_enable_tls(
            server, config->certificate_path,
            config->private_key_path) != 0) {
        errno = EINVAL;
        return -1;
    }
    if (config->enable_http2 != 0 &&
        http_server_enable_http2(server) != 0) {
        errno = EINVAL;
        return -1;
    }
    return 0;
}

/**
 * @brief Initializes one public server configuration with manager defaults.
 */
int pkgtool_http_server_config_init(
    struct pkgtool_http_server_config *config) {
    if (config == NULL) {
        errno = EINVAL;
        return -1;
    }
    memset(config, 0, sizeof(*config));
    config->abi_version = PKGTOOL_HTTP_SERVER_CONFIG_ABI_VERSION;
    config->bind_address = "0.0.0.0";
    config->port = CONFIG_PKGTOOL_HTTP_SERVER_DEFAULT_PORT;
    config->backlog = CONFIG_PKGTOOL_HTTP_SERVER_DEFAULT_ACCEPT_COUNT;
    config->connection_timeout_ms =
        CONFIG_PKGTOOL_HTTP_SERVER_DEFAULT_TIMEOUT_MS;
    config->request_timeout_ms =
        CONFIG_PKGTOOL_HTTP_SERVER_DEFAULT_REQUEST_TIMEOUT_MS;
    config->keep_alive_enabled =
        CONFIG_PKGTOOL_HTTP_SERVER_DEFAULT_KEEP_ALIVE_ENABLED;
    config->keep_alive_timeout_ms =
        CONFIG_PKGTOOL_HTTP_SERVER_DEFAULT_KEEP_ALIVE_TIMEOUT_MS;
    config->max_requests_per_connection =
        CONFIG_PKGTOOL_HTTP_SERVER_DEFAULT_MAX_REQUESTS_PER_CONNECTION;
    config->file_upload_limit =
        CONFIG_PKGTOOL_HTTP_SERVER_FILE_UPLOAD_CAPACITY;
    return 0;
}

/**
 * @brief Initializes one outbound connection configuration.
 */
int pkgtool_http_connection_config_init(
    struct pkgtool_http_connection_config *config) {
    if (config == NULL) {
        errno = EINVAL;
        return -1;
    }
    memset(config, 0, sizeof(*config));
    config->abi_version = PKGTOOL_HTTP_CONNECTION_CONFIG_ABI_VERSION;
    config->port = 80U;
    return 0;
}

/**
 * @brief Requests one manager-owned outbound connection slot.
 */
struct pkgtool_http_connection *pkgtool_http_connection_request(
    const char *server_name,
    const struct pkgtool_http_connection_config *config) {
    struct http_server_manager_entry *entry;
    struct pkgtool_http_connection *connection = NULL;
    struct pkgtool_http_connection *reusable = NULL;
    size_t slot_count = 0U;
    int duplicate = 0;
    if (!pkgtool_http_manager_name_valid(server_name) ||
        config == NULL ||
        config->abi_version != PKGTOOL_HTTP_CONNECTION_CONFIG_ABI_VERSION ||
        config->reserved != 0U || config->reserved2 != 0U ||
        config->reserved3 != 0U ||
        !pkgtool_http_manager_name_valid(config->name) ||
        !pkgtool_http_manager_host_valid(config->host) ||
        config->port == 0U) {
        errno = EINVAL;
        return NULL;
    }
    pthread_mutex_lock(&pkgtool_http_manager.mutex);
    if (!pkgtool_http_manager.initialized) {
        errno = EINVAL;
        goto cleanup;
    }
    entry = pkgtool_http_manager_find(server_name);
    if (entry == NULL) {
        errno = ESRCH;
        goto cleanup;
    }
    for (connection = entry->connection_head; connection != NULL;
         connection = connection->next) {
        slot_count += 1U;
        pthread_mutex_lock(&connection->mutex);
        if (connection->state == PKGTOOL_HTTP_CONNECTION_RECYCLED &&
            reusable == NULL)
            reusable = connection;
        else if (connection->state != PKGTOOL_HTTP_CONNECTION_RECYCLED &&
                 strcmp(connection->name, config->name) == 0)
            duplicate = 1;
        pthread_mutex_unlock(&connection->mutex);
    }
    connection = NULL;
    if (duplicate) {
        errno = EEXIST;
        goto cleanup;
    }
    connection = reusable;
    if (connection == NULL) {
        if (slot_count >= HTTP_SERVER_MANAGER_MAX_CONNECTIONS) {
            errno = ENOSPC;
            goto cleanup;
        }
        connection = calloc(1U, sizeof(*connection));
        if (connection == NULL ||
            pkgtool_http_manager_connection_init(connection) != 0) {
            free(connection);
            connection = NULL;
            if (errno == 0)
                errno = ENOMEM;
            goto cleanup;
        }
        connection->next = entry->connection_head;
        entry->connection_head = connection;
    }
    pthread_mutex_lock(&connection->mutex);
    pkgtool_http_manager_connection_configure_locked(connection, config);
    pthread_mutex_unlock(&connection->mutex);

cleanup:
    pthread_mutex_unlock(&pkgtool_http_manager.mutex);
    return connection;
}

/**
 * @brief Copies callbacks into one configured outbound slot.
 */
int pkgtool_http_connection_set_callbacks(
    struct pkgtool_http_connection *connection,
    const struct pkgtool_http_connection_callbacks *callbacks) {
    int result = -1;
    if (connection == NULL || !connection->initialized) {
        errno = EINVAL;
        return -1;
    }
    pthread_mutex_lock(&connection->mutex);
    if (connection->state == PKGTOOL_HTTP_CONNECTION_CONFIGURED) {
        connection->event_handler =
            callbacks == NULL ? NULL : callbacks->event_handler;
        connection->callback_context =
            callbacks == NULL ? NULL : callbacks->context;
        result = 0;
    } else {
        errno = EBUSY;
    }
    pthread_mutex_unlock(&connection->mutex);
    return result;
}

/**
 * @brief Starts one outbound slot and publishes its network handle.
 */
int pkgtool_http_connection_start(
    struct pkgtool_http_connection *connection) {
    struct connection_record *network_connection;
    void (*connected_handler)(
        void *, struct pkgtool_http_connection *,
        enum pkgtool_http_connection_event, const void *, size_t, int);
    void *connected_context;
    int saved_errno;
    if (connection == NULL || !connection->initialized) {
        errno = EINVAL;
        return -1;
    }
    pthread_mutex_lock(&connection->mutex);
    if (connection->state != PKGTOOL_HTTP_CONNECTION_CONFIGURED) {
        pthread_mutex_unlock(&connection->mutex);
        errno = EBUSY;
        return -1;
    }
    connection->state = PKGTOOL_HTTP_CONNECTION_STARTING;
    connection->terminal_event_sent = 0;
    pthread_mutex_unlock(&connection->mutex);

    network_connection = pkgtool_network_TCP_request_connect(
        connection->host, connection->port, connection->name,
        pkgtool_http_manager_connection_event, connection);
    if (network_connection == NULL) {
        saved_errno = errno == 0 ? EIO : errno;
        pthread_mutex_lock(&connection->mutex);
        connection->state = PKGTOOL_HTTP_CONNECTION_FAILED;
        pthread_cond_broadcast(&connection->changed);
        pthread_mutex_unlock(&connection->mutex);
        errno = saved_errno;
        return -1;
    }
    if (connection->read_timeout_ms > 0U &&
        pkgtool_network_TCP_connection_set_timeout(
            network_connection, connection->read_timeout_ms) != 0) {
        saved_errno = errno == 0 ? EIO : errno;
        pthread_mutex_lock(&connection->mutex);
        connection->network_connection = network_connection;
        connection->state = PKGTOOL_HTTP_CONNECTION_FAILED;
        pthread_cond_broadcast(&connection->changed);
        pthread_mutex_unlock(&connection->mutex);
        (void)pkgtool_network_TCP_release_connection(network_connection);
        errno = saved_errno;
        return -1;
    }
    pthread_mutex_lock(&connection->mutex);
    if (connection->state != PKGTOOL_HTTP_CONNECTION_STARTING) {
        pthread_mutex_unlock(&connection->mutex);
        (void)pkgtool_network_TCP_release_connection(network_connection);
        errno = ECONNRESET;
        return -1;
    }
    connection->network_connection = network_connection;
    connection->state = PKGTOOL_HTTP_CONNECTION_RUNNING;
    connected_handler = connection->event_handler;
    connected_context = connection->callback_context;
    pthread_cond_broadcast(&connection->changed);
    pthread_mutex_unlock(&connection->mutex);
    if (connected_handler != NULL)
        connected_handler(
            connected_context, connection,
            PKGTOOL_HTTP_CONNECTION_CONNECTED, NULL, 0U, 0);
    return 0;
}

/**
 * @brief Sends raw HTTP bytes through one running slot.
 */
int pkgtool_http_connection_send(
    struct pkgtool_http_connection *connection,
    const void *data, size_t size) {
    size_t sent = 0U;
    int result = -1;
    if (connection == NULL || !connection->initialized ||
        (data == NULL && size > 0U)) {
        errno = EINVAL;
        return -1;
    }
    pthread_mutex_lock(&connection->mutex);
    if (connection->state == PKGTOOL_HTTP_CONNECTION_RUNNING &&
        connection->network_connection != NULL) {
        result = pkgtool_network_TCP_send(
            connection->network_connection, data, size, &sent);
        if (sent > 0U)
            connection->bytes_sent += sent;
    } else {
        errno = ENOTCONN;
    }
    pthread_mutex_unlock(&connection->mutex);
    return result;
}

/**
 * @brief Reads one outbound connection slot status snapshot.
 */
int pkgtool_http_connection_status(
    struct pkgtool_http_connection *connection,
    struct pkgtool_http_connection_status *status) {
    if (connection == NULL || status == NULL ||
        !connection->initialized) {
        errno = EINVAL;
        return -1;
    }
    pthread_mutex_lock(&connection->mutex);
    status->state = connection->state;
    status->port = connection->port;
    status->reserved = 0U;
    status->read_timeout_ms = connection->read_timeout_ms;
    status->bytes_received = connection->bytes_received;
    status->bytes_sent = connection->bytes_sent;
    status->callback_set = connection->event_handler != NULL ? 1 : 0;
    pthread_mutex_unlock(&connection->mutex);
    return 0;
}

/**
 * @brief Stops and recycles one outbound connection slot.
 */
int pkgtool_http_connection_release(
    struct pkgtool_http_connection *connection) {
    struct connection_record *network_connection;
    int close_result = 0;
    int saved_errno = 0;
    if (connection == NULL || !connection->initialized) {
        errno = EINVAL;
        return -1;
    }
    pthread_mutex_lock(&connection->mutex);
    while (connection->state == PKGTOOL_HTTP_CONNECTION_STARTING ||
           connection->state == PKGTOOL_HTTP_CONNECTION_CLOSING)
        pthread_cond_wait(&connection->changed, &connection->mutex);
    if (connection->state == PKGTOOL_HTTP_CONNECTION_RECYCLED) {
        pthread_mutex_unlock(&connection->mutex);
        return 0;
    }
    connection->state = PKGTOOL_HTTP_CONNECTION_CLOSING;
    network_connection = connection->network_connection;
    pthread_mutex_unlock(&connection->mutex);

    if (network_connection != NULL &&
        pkgtool_network_TCP_release_connection(network_connection) != 0) {
        close_result = -1;
        saved_errno = errno == 0 ? EIO : errno;
    }
    pthread_mutex_lock(&connection->mutex);
    if (close_result == 0) {
        connection->network_connection = NULL;
        connection->event_handler = NULL;
        connection->callback_context = NULL;
        connection->terminal_event_sent = 0;
        connection->state = PKGTOOL_HTTP_CONNECTION_RECYCLED;
    } else {
        connection->state = PKGTOOL_HTTP_CONNECTION_FAILED;
    }
    pthread_cond_broadcast(&connection->changed);
    pthread_mutex_unlock(&connection->mutex);
    if (close_result != 0)
        errno = saved_errno;
    return close_result;
}

/**
 * @brief Initializes the process-wide named server manager.
 */
int pkgtool_http_manager_init(void) {
    int result = 0;
    pthread_mutex_lock(&pkgtool_http_manager.mutex);
    if (pkgtool_http_manager.initialized)
        result = -1;
    else
        pkgtool_http_manager.initialized = 1;
    pthread_mutex_unlock(&pkgtool_http_manager.mutex);
    if (result != 0)
        errno = EALREADY;
    return result;
}

/**
 * @brief Stops and removes one entry while the mutex is held.
 */
static void pkgtool_http_manager_release_entry(
    struct http_server_manager_entry *entry) {
    if (entry == NULL)
        return;
    pkgtool_http_manager_release_connections(entry);
    if (entry->server != NULL) {
        if (http_server_get_lifecycle_state(entry->server) !=
            HTTP_SERVER_STATE_STOPPED)
            (void)http_server_stop_force(entry->server);
        (void)http_server_release(entry->server);
        free(entry->server);
    }
    free(entry);
}

/**
 * @brief Stops, releases and removes every named server.
 */
void pkgtool_http_manager_release(void) {
    struct http_server_manager_entry *entry;
    struct http_server_manager_entry *next;
    pthread_mutex_lock(&pkgtool_http_manager.mutex);
    entry = pkgtool_http_manager.head;
    pkgtool_http_manager.head = NULL;
    pkgtool_http_manager.count = 0U;
    pkgtool_http_manager.initialized = 0;
    pthread_mutex_unlock(&pkgtool_http_manager.mutex);
    while (entry != NULL) {
        next = entry->next;
        pkgtool_http_manager_release_entry(entry);
        entry = next;
    }
}

/**
 * @brief Creates one named server.
 */
int pkgtool_http_server_create(
    const struct pkgtool_http_server_config *config) {
    struct http_server_manager_entry *entry;
    struct http_server *server;
    int result = -1;
    if (config == NULL ||
        config->abi_version != PKGTOOL_HTTP_SERVER_CONFIG_ABI_VERSION ||
        config->reserved != 0U || config->reserved2 != 0U ||
        config->reserved3 != 0U ||
        !pkgtool_http_manager_name_valid(config->name)) {
        errno = EINVAL;
        return -1;
    }
    pthread_mutex_lock(&pkgtool_http_manager.mutex);
    if (!pkgtool_http_manager.initialized) {
        errno = EINVAL;
        goto cleanup;
    }
    if (pkgtool_http_manager_find(config->name) != NULL) {
        errno = EEXIST;
        goto cleanup;
    }
    if (pkgtool_http_manager.count >= HTTP_SERVER_MANAGER_MAX_SERVERS) {
        errno = ENOSPC;
        goto cleanup;
    }
    entry = calloc(1U, sizeof(*entry));
    server = calloc(1U, sizeof(*server));
    if (entry == NULL || server == NULL) {
        free(entry);
        free(server);
        goto cleanup;
    }
    if (http_server_init(server, config->name) != 0) {
        int saved_errno = errno;
        (void)http_server_release(server);
        free(entry);
        free(server);
        errno = saved_errno == 0 ? EIO : saved_errno;
        goto cleanup;
    }
    if (pkgtool_http_manager_configure_server(server, config) != 0) {
        int saved_errno = errno;
        (void)http_server_release(server);
        free(entry);
        free(server);
        errno = saved_errno;
        goto cleanup;
    }
    memcpy(entry->name, config->name, strlen(config->name) + 1U);
    entry->server = server;
    entry->next = pkgtool_http_manager.head;
    pkgtool_http_manager.head = entry;
    pkgtool_http_manager.count += 1U;
    result = 0;

cleanup:
    pthread_mutex_unlock(&pkgtool_http_manager.mutex);
    return result;
}

/**
 * @brief Registers one route on a named server.
 */
int pkgtool_http_server_register(
    const char *name,
    const struct pkgtool_http_registration *registration) {
    struct http_server_manager_entry *entry;
    int result = -1;
    if (!pkgtool_http_manager_name_valid(name) || registration == NULL) {
        errno = EINVAL;
        return -1;
    }
    pthread_mutex_lock(&pkgtool_http_manager.mutex);
    entry = pkgtool_http_manager_find(name);
    if (entry == NULL)
        errno = ESRCH;
    else
        result = http_server_register(entry->server, registration);
    pthread_mutex_unlock(&pkgtool_http_manager.mutex);
    return result;
}

/**
 * @brief Starts one named server.
 */
int pkgtool_http_server_start(const char *name) {
    struct http_server_manager_entry *entry;
    uint16_t ignored_port = 0U;
    int result = -1;
    pthread_mutex_lock(&pkgtool_http_manager.mutex);
    entry = pkgtool_http_manager_find(name);
    if (entry == NULL)
        errno = ESRCH;
    else
        result = http_server_start(entry->server, &ignored_port);
    pthread_mutex_unlock(&pkgtool_http_manager.mutex);
    return result;
}

/**
 * @brief Stops one named server gracefully.
 */
int pkgtool_http_server_stop(const char *name) {
    struct http_server_manager_entry *entry;
    int result = -1;
    pthread_mutex_lock(&pkgtool_http_manager.mutex);
    entry = pkgtool_http_manager_find(name);
    if (entry == NULL)
        errno = ESRCH;
    else
        result = http_server_stop(entry->server);
    pthread_mutex_unlock(&pkgtool_http_manager.mutex);
    return result;
}

/**
 * @brief Force-stops one named server.
 */
int pkgtool_http_server_stop_force(const char *name) {
    struct http_server_manager_entry *entry;
    int result = -1;
    pthread_mutex_lock(&pkgtool_http_manager.mutex);
    entry = pkgtool_http_manager_find(name);
    if (entry == NULL)
        errno = ESRCH;
    else
        result = http_server_stop_force(entry->server);
    pthread_mutex_unlock(&pkgtool_http_manager.mutex);
    return result;
}

/**
 * @brief Destroys one named server.
 */
int pkgtool_http_server_remove(const char *name) {
    struct http_server_manager_entry **cursor;
    struct http_server_manager_entry *entry;
    pthread_mutex_lock(&pkgtool_http_manager.mutex);
    cursor = &pkgtool_http_manager.head;
    while (*cursor != NULL && strcmp((*cursor)->name, name) != 0)
        cursor = &(*cursor)->next;
    entry = *cursor;
    if (entry == NULL) {
        pthread_mutex_unlock(&pkgtool_http_manager.mutex);
        errno = ESRCH;
        return -1;
    }
    *cursor = entry->next;
    pkgtool_http_manager.count -= 1U;
    pthread_mutex_unlock(&pkgtool_http_manager.mutex);
    pkgtool_http_manager_release_entry(entry);
    return 0;
}

/**
 * @brief Reports whether one name exists.
 */
int pkgtool_http_server_exists(const char *name) {
    int result;
    pthread_mutex_lock(&pkgtool_http_manager.mutex);
    result = pkgtool_http_manager_find(name) != NULL;
    pthread_mutex_unlock(&pkgtool_http_manager.mutex);
    return result;
}

/**
 * @brief Reads one named server status snapshot.
 */
int pkgtool_http_server_status(
    const char *name, struct pkgtool_http_server_status *status) {
    struct http_server_manager_entry *entry;
    enum http_server_lifecycle_state state;
    if (status == NULL) {
        errno = EINVAL;
        return -1;
    }
    memset(status, 0, sizeof(*status));
    pthread_mutex_lock(&pkgtool_http_manager.mutex);
    entry = pkgtool_http_manager_find(name);
    if (entry == NULL) {
        pthread_mutex_unlock(&pkgtool_http_manager.mutex);
        errno = ESRCH;
        return -1;
    }
    state = http_server_get_lifecycle_state(entry->server);
    status->state =
        state == HTTP_SERVER_STATE_STARTING
            ? PKGTOOL_HTTP_SERVER_STARTING
            : state == HTTP_SERVER_STATE_RUNNING
                ? PKGTOOL_HTTP_SERVER_RUNNING
                : state == HTTP_SERVER_STATE_STOPPING
                    ? PKGTOOL_HTTP_SERVER_STOPPING
                    : PKGTOOL_HTTP_SERVER_STOPPED;
    status->port = http_server_get_port(entry->server);
    status->backlog = http_server_get_backlog(entry->server);
    status->http2_enabled = http_server_http2_enabled(entry->server) ? 1 : 0;
    status->connection_timeout_ms =
        http_server_get_connection_timeout_ms(entry->server);
    status->request_timeout_ms =
        http_server_get_request_timeout_ms(entry->server);
    status->keep_alive_enabled =
        http_server_get_keep_alive_enabled(entry->server);
    status->keep_alive_timeout_ms =
        http_server_get_keep_alive_timeout_ms(entry->server);
    status->max_requests_per_connection = (uint32_t)(
        http_server_get_max_requests_per_connection(entry->server));
    status->route_count = pkgtool_http_message_route_registry_count_owned(
        http_server_get_route_registry(entry->server), entry->server);
    status->session_count = http_server_get_session_count(entry->server);
    status->exchange_count = http_server_get_exchange_count(entry->server);
    status->file_count = http_server_get_file_count(entry->server);
    pkgtool_http_manager_connection_counts_locked(
        entry, &status->connection_slot_count,
        &status->active_connection_count);
    pthread_mutex_unlock(&pkgtool_http_manager.mutex);
    return 0;
}

/**
 * @brief Returns the named server count.
 */
size_t pkgtool_http_server_count(void) {
    size_t result;
    pthread_mutex_lock(&pkgtool_http_manager.mutex);
    result = pkgtool_http_manager.count;
    pthread_mutex_unlock(&pkgtool_http_manager.mutex);
    return result;
}

