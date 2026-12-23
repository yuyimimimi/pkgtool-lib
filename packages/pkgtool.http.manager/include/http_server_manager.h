/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http_server_manager.h
 * @brief Defines the lightweight named HTTP server manager.
 * @note This header intentionally does not expose struct http_server.
 */
#ifndef HTTP_SERVER_MANAGER_H
#define HTTP_SERVER_MANAGER_H

#include <stddef.h>
#include <stdint.h>

#include "pkgtool_http_registration.h"

/**
 * @brief ABI version accepted by pkgtool_http_server_create.
 */
#define PKGTOOL_HTTP_SERVER_CONFIG_ABI_VERSION 1U

/**
 * @brief ABI version accepted by pkgtool_http_connection_request.
 */
#define PKGTOOL_HTTP_CONNECTION_CONFIG_ABI_VERSION 1U

/**
 * @brief Public lifecycle state for an event-loop HTTP server.
 */
enum pkgtool_http_server_state {
    PKGTOOL_HTTP_SERVER_STOPPED = 0,
    PKGTOOL_HTTP_SERVER_STARTING,
    PKGTOOL_HTTP_SERVER_RUNNING,
    PKGTOOL_HTTP_SERVER_STOPPING
};

/**
 * @brief Complete caller request for one manager-owned server.
 *
 * The manager copies all strings during create. Optional TLS is enabled
 * only when both PEM paths are present. HTTP/2 requires TLS.
 */
struct pkgtool_http_server_config {
    uint32_t abi_version;
    uint32_t reserved;
    const char *name;
    const char *bind_address;
    uint16_t port;
    uint16_t reserved2;
    int backlog;
    const char *certificate_path;
    const char *private_key_path;
    int enable_http2;
    uint32_t connection_timeout_ms;
    uint32_t request_timeout_ms;
    int keep_alive_enabled;
    uint32_t reserved3;
    uint32_t keep_alive_timeout_ms;
    uint32_t max_requests_per_connection;
    size_t file_memory_cache_size;
    size_t file_cache_size;
    size_t file_block_size;
    uint32_t file_table_levels;
    size_t file_upload_limit;
};

/**
 * @brief Read-only status snapshot of one named server.
 */
struct pkgtool_http_server_status {
    enum pkgtool_http_server_state state;
    uint16_t port;
    uint16_t reserved;
    int backlog;
    int http2_enabled;
    uint32_t connection_timeout_ms;
    uint32_t request_timeout_ms;
    int keep_alive_enabled;
    uint32_t keep_alive_timeout_ms;
    uint32_t max_requests_per_connection;
    size_t route_count;
    size_t session_count;
    size_t exchange_count;
    size_t file_count;
    size_t connection_slot_count;
    size_t active_connection_count;
};

/**
 * @brief One opaque outbound HTTP/1.1 transport connection slot.
 *
 * The manager owns allocation, recycling, callbacks and the underlying network
 * connection. Callers never receive a network or server implementation pointer.
 */
struct pkgtool_http_connection;

/**
 * @brief Public lifecycle state of one outbound connection slot.
 */
enum pkgtool_http_connection_state {
    PKGTOOL_HTTP_CONNECTION_RECYCLED = 0,
    PKGTOOL_HTTP_CONNECTION_CONFIGURED,
    PKGTOOL_HTTP_CONNECTION_STARTING,
    PKGTOOL_HTTP_CONNECTION_RUNNING,
    PKGTOOL_HTTP_CONNECTION_CLOSING,
    PKGTOOL_HTTP_CONNECTION_STOPPED,
    PKGTOOL_HTTP_CONNECTION_FAILED
};

/**
 * @brief Events delivered by one outbound connection slot.
 */
enum pkgtool_http_connection_event {
    PKGTOOL_HTTP_CONNECTION_CONNECTED = 0,
    PKGTOOL_HTTP_CONNECTION_DATA,
    PKGTOOL_HTTP_CONNECTION_CLOSED,
    PKGTOOL_HTTP_CONNECTION_ERROR
};

/**
 * @brief Complete caller request for one outbound cleartext HTTP/1.1 slot.
 *
 * ABI version 1 is a raw byte transport. It does not serialize requests or
 * terminate TLS. Those are protocol-layer responsibilities above this slot.
 * The manager copies name and host during request.
 */
struct pkgtool_http_connection_config {
    uint32_t abi_version;
    uint32_t reserved;
    const char *name;
    const char *host;
    uint16_t port;
    uint16_t reserved2;
    uint32_t read_timeout_ms;
    uint32_t reserved3;
};

/**
 * @brief Callback description copied into one connection slot.
 */
struct pkgtool_http_connection_callbacks {
    void (*event_handler)(
        void *context, struct pkgtool_http_connection *connection,
        enum pkgtool_http_connection_event event,
        const void *data, size_t size, int system_error);
    void *context;
};

/**
 * @brief Read-only status snapshot of one connection slot.
 */
struct pkgtool_http_connection_status {
    enum pkgtool_http_connection_state state;
    uint16_t port;
    uint16_t reserved;
    uint32_t read_timeout_ms;
    size_t bytes_received;
    size_t bytes_sent;
    int callback_set;
};

/**
 * @brief Initializes the process-wide named server manager.
 *
 * @return Returns 0 on success; -1 when already initialized.
 */
int pkgtool_http_manager_init(void);

/**
 * @brief Stops, releases and removes every named server.
 */
void pkgtool_http_manager_release(void);

/**
 * @brief Fills one server configuration with manager defaults.
 *
 * Callers must set at least config->name, then may override bind address, port,
 * TLS, HTTP/2 and protocol limits before calling create.
 *
 * @return Returns 0 on success; -1 for NULL input.
 */
int pkgtool_http_server_config_init(
    struct pkgtool_http_server_config *config);

/**
 * @brief Creates one manager-owned server from one complete configuration.
 *
 * @return Returns 0 on success; -1 with errno set. The manager never returns a
 *         server pointer or server implementation handle.
 */
int pkgtool_http_server_create(
    const struct pkgtool_http_server_config *config);

/**
 * @brief Registers one route on a named server.
 *
 * @return Returns 0 on success; -1 with errno set.
 */
int pkgtool_http_server_register(
    const char *name,
    const struct pkgtool_http_registration *registration);

/**
 * @brief Starts one named server.
 *
 * @return Returns 0 on success; -1 with errno set.
 */
int pkgtool_http_server_start(const char *name);

/**
 * @brief Gracefully stops one named server.
 *
 * @return Returns 0 on success; -1 with errno set.
 */
int pkgtool_http_server_stop(const char *name);

/**
 * @brief Force-stops one named server.
 *
 * @return Returns 0 on success; -1 with errno set.
 */
int pkgtool_http_server_stop_force(const char *name);

/**
 * @brief Stops, releases and removes one named server.
 *
 * @return Returns 0 on success; -1 with errno set.
 */
int pkgtool_http_server_remove(const char *name);

/**
 * @brief Reports whether one name exists.
 *
 * @return Returns 1 found; otherwise 0.
 */
int pkgtool_http_server_exists(const char *name);

/**
 * @brief Reads one complete named-server status snapshot.
 *
 * @return Returns 0 on success; -1 with errno=ESRCH for an absent server or
 *         EINVAL for invalid arguments.
 */
int pkgtool_http_server_status(
    const char *name, struct pkgtool_http_server_status *status);

/**
 * @brief Fills one outbound connection configuration with defaults.
 *
 * @param config Caller-owned output configuration.
 *
 * @return Returns 0 on success; -1 with errno=EINVAL for NULL input.
 */
int pkgtool_http_connection_config_init(
    struct pkgtool_http_connection_config *config);

/**
 * @brief Requests one recycled or new outbound connection slot.
 *
 * @param server_name Existing manager-owned server name used as capability root.
 * @param config Complete target and ABI configuration.
 *
 * @return Returns a manager-owned opaque slot; NULL with errno set on failure.
 *         The slot remains pointer-stable until its server is removed or the
 *         manager is released.
 */
struct pkgtool_http_connection *pkgtool_http_connection_request(
    const char *server_name,
    const struct pkgtool_http_connection_config *config);

/**
 * @brief Copies callbacks into one configured connection slot.
 *
 * @param connection Requested slot.
 * @param callbacks Callback description; NULL clears callbacks.
 *
 * @return Returns 0 on success; -1 with errno set. Started slots reject changes
 *         with errno=EBUSY.
 */
int pkgtool_http_connection_set_callbacks(
    struct pkgtool_http_connection *connection,
    const struct pkgtool_http_connection_callbacks *callbacks);

/**
 * @brief Opens the outbound TCP connection once.
 *
 * @param connection Configured slot.
 *
 * @return Returns 0 after connect succeeds; -1 with errno set. A failed start
 *         leaves the slot in FAILED state and requires release.
 */
int pkgtool_http_connection_start(
    struct pkgtool_http_connection *connection);

/**
 * @brief Sends raw HTTP bytes through one running slot.
 *
 * @param connection Running slot.
 * @param data Bytes to copy into the network send path; NULL is allowed only
 *        when size is zero.
 * @param size Byte count.
 *
 * @return Returns 0 on success; -1 with errno set.
 */
int pkgtool_http_connection_send(
    struct pkgtool_http_connection *connection,
    const void *data, size_t size);

/**
 * @brief Reads one connection slot status snapshot.
 *
 * @param connection Connection slot.
 * @param status Caller-owned output status.
 *
 * @return Returns 0 on success; -1 with errno=EINVAL for NULL input.
 */
int pkgtool_http_connection_status(
    struct pkgtool_http_connection *connection,
    struct pkgtool_http_connection_status *status);

/**
 * @brief Stops I/O and recycles one connection slot.
 *
 * @param connection Connection slot.
 *
 * @return Returns 0 on success, including repeated release of a recycled slot;
 *         -1 with errno set when the network worker cannot be joined.
 *
 * @note This function must not be called from the slot's event callback.
 */
int pkgtool_http_connection_release(
    struct pkgtool_http_connection *connection);

/**
 * @brief Returns the number of named servers.
 *
 * @return Returns count.
 */
size_t pkgtool_http_server_count(void);

#endif
