/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http_server_manager_smoke.c
 * @brief Verifies manager-owned HTTP server lifecycle and status snapshots.
 */
#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "http_server_manager.h"
#include "pkgtool_http_registration.h"

#ifdef _HTTP_SERVER_H_
#error "manager public surface must not include the provider server graph"
#endif

struct smoke_response {
    int64_t ok;
};

struct smoke_client {
    pthread_mutex_t mutex;
    pthread_cond_t changed;
    char data[4096];
    size_t size;
    int disconnected;
};

/**
 * @brief Handles GET /manager/ping.
 */
static void *smoke_handler(
    int argc, struct pkgtool_http_argument argv[], int *response_count,
    struct pkgtool_http_status *status) {
    struct smoke_response *response;
    (void)argc;
    (void)argv;
    (void)status;
    response = calloc(1U, sizeof(*response));
    if (response == NULL)
        return NULL;
    response->ok = 1;
    if (response_count != NULL)
        *response_count = 1;
    return response;
}

/**
 * @brief Releases one ping response.
 */
static int smoke_end(void *response) {
    free(response);
    return 0;
}

/**
 * @brief Collects one HTTP client response.
 */
static void smoke_event(
    void *context, struct pkgtool_http_connection *connection,
    enum pkgtool_http_connection_event event,
    const void *data, size_t data_size, int system_error) {
    struct smoke_client *client = context;
    size_t available;
    (void)connection;
    (void)system_error;
    pthread_mutex_lock(&client->mutex);
    if (event == PKGTOOL_HTTP_CONNECTION_DATA &&
        data != NULL && data_size > 0U) {
        available = sizeof(client->data) - client->size - 1U;
        if (data_size > available)
            data_size = available;
        memcpy(client->data + client->size, data, data_size);
        client->size += data_size;
        client->data[client->size] = '\0';
    }
    if (event == PKGTOOL_HTTP_CONNECTION_CLOSED ||
        event == PKGTOOL_HTTP_CONNECTION_ERROR)
        client->disconnected = 1;
    pthread_cond_broadcast(&client->changed);
    pthread_mutex_unlock(&client->mutex);
}

/**
 * @brief Waits until the response contains one marker.
 */
static int smoke_wait(struct smoke_client *client, const char *marker) {
    struct timespec deadline;
    clock_gettime(CLOCK_REALTIME, &deadline);
    deadline.tv_sec += 5;
    pthread_mutex_lock(&client->mutex);
    while (strstr(client->data, marker) == NULL &&
           !client->disconnected) {
        if (pthread_cond_timedwait(
                &client->changed, &client->mutex, &deadline) == ETIMEDOUT)
            break;
    }
    pthread_mutex_unlock(&client->mutex);
    return strstr(client->data, marker) != NULL ? 0 : -1;
}

/**
 * @brief Waits until the outbound slot reports a terminal event.
 */
static int smoke_wait_closed(struct smoke_client *client) {
    struct timespec deadline;
    clock_gettime(CLOCK_REALTIME, &deadline);
    deadline.tv_sec += 5;
    pthread_mutex_lock(&client->mutex);
    while (!client->disconnected) {
        if (pthread_cond_timedwait(
                &client->changed, &client->mutex, &deadline) == ETIMEDOUT)
            break;
    }
    pthread_mutex_unlock(&client->mutex);
    return client->disconnected ? 0 : -1;
}

/**
 * @brief Waits until one outbound slot reaches the expected state.
 */
static int smoke_wait_connection_state(
    struct pkgtool_http_connection *connection,
    enum pkgtool_http_connection_state expected) {
    struct pkgtool_http_connection_status status;
    struct timespec deadline;
    struct timespec now;
    struct timespec delay = {0, 1000000L};
    clock_gettime(CLOCK_REALTIME, &deadline);
    deadline.tv_sec += 5;
    for (;;) {
        if (pkgtool_http_connection_status(connection, &status) != 0)
            return -1;
        if (status.state == expected)
            return 0;
        clock_gettime(CLOCK_REALTIME, &now);
        if (now.tv_sec > deadline.tv_sec ||
            (now.tv_sec == deadline.tv_sec &&
             now.tv_nsec >= deadline.tv_nsec)) {
            errno = ETIMEDOUT;
            return -1;
        }
        (void)nanosleep(&delay, NULL);
    }
}

/**
 * @brief Runs the manager smoke.
 */
int main(void) {
    static const struct pkgtool_http_field_rule response_fields[] = {
        {"ok", "long long", NULL, offsetof(struct smoke_response, ok), 0U, 0U},
        {0}
    };
    static const char request[] =
        "GET /manager/ping HTTP/1.1\r\n"
        "Host: 127.0.0.1\r\n"
        "Connection: close\r\n\r\n";
    struct pkgtool_http_server_config config;
    struct pkgtool_http_server_status status;
    struct pkgtool_http_connection_config connection_config;
    struct pkgtool_http_connection_callbacks callbacks;
    struct pkgtool_http_connection_status connection_status;
    struct pkgtool_http_registration registration;
    struct pkgtool_http_connection *connection = NULL;
    struct pkgtool_http_connection *revealed = NULL;
    struct smoke_client client;
    uint16_t port = 0U;
    int result = 1;
    int stage = 0;
    memset(&client, 0, sizeof(client));
    if (pthread_mutex_init(&client.mutex, NULL) != 0)
        return 2;
    if (pthread_cond_init(&client.changed, NULL) != 0) {
        (void)pthread_mutex_destroy(&client.mutex);
        return 2;
    }
    if (pkgtool_http_manager_init() != 0 ||
        pkgtool_http_server_config_init(&config) != 0)
        goto cleanup;
    stage = 1;
    config.name = "manager-smoke";
    config.bind_address = "127.0.0.1";
    config.port = 0U;
    config.backlog = 8;
    config.connection_timeout_ms = 3000U;
    config.request_timeout_ms = 3000U;
    if (pkgtool_http_server_create(&config) != 0)
        goto cleanup;
    stage = 11;
    if (pkgtool_http_server_create(&config) == 0 || errno != EEXIST)
        goto cleanup;
    stage = 12;
    if (pkgtool_http_server_status("manager-smoke", &status) != 0)
        goto cleanup;
    stage = 13;
    if (status.state != PKGTOOL_HTTP_SERVER_STOPPED)
        goto cleanup;
    stage = 2;
    if (pkgtool_http_registration_init(
            &registration, "GET", "/manager/ping", NULL,
            response_fields, sizeof(struct smoke_response),
            smoke_handler, smoke_end) != 0 ||
        pkgtool_http_server_register("manager-smoke", &registration) != 0 ||
        pkgtool_http_server_start("manager-smoke") != 0 ||
        pkgtool_http_server_status("manager-smoke", &status) != 0 ||
        status.state != PKGTOOL_HTTP_SERVER_RUNNING ||
        status.port == 0U ||
        status.route_count != 1U)
        goto cleanup;
    port = status.port;
    stage = 3;
    if (pkgtool_http_connection_config_init(&connection_config) != 0)
        goto cleanup;
    connection_config.name = "manager-smoke-outbound";
    connection_config.host = "127.0.0.1";
    connection_config.port = port;
    connection_config.read_timeout_ms = 3000U;
    callbacks.event_handler = smoke_event;
    callbacks.context = &client;
    connection = pkgtool_http_connection_request(
        "manager-smoke", &connection_config);
    if (connection == NULL ||
        pkgtool_http_connection_status(connection, &connection_status) != 0 ||
        connection_status.state != PKGTOOL_HTTP_CONNECTION_CONFIGURED ||
        pkgtool_http_connection_set_callbacks(connection, &callbacks) != 0)
        goto cleanup;
    errno = 0;
    if (pkgtool_http_connection_request(
            "manager-smoke", &connection_config) != NULL ||
        errno != EEXIST)
        goto cleanup;
    stage = 31;
    if (pkgtool_http_connection_start(connection) != 0 ||
        pkgtool_http_connection_status(connection, &connection_status) != 0 ||
        connection_status.state != PKGTOOL_HTTP_CONNECTION_RUNNING ||
        pkgtool_http_server_status("manager-smoke", &status) != 0 ||
        status.connection_slot_count != 1U ||
        status.active_connection_count != 1U)
        goto cleanup;
    errno = 0;
    if (pkgtool_http_connection_start(connection) == 0 || errno != EBUSY)
        goto cleanup;
    errno = 0;
    if (pkgtool_http_connection_set_callbacks(connection, &callbacks) == 0 ||
        errno != EBUSY)
        goto cleanup;
    stage = 32;
    if (pkgtool_http_connection_send(
            connection, request, sizeof(request) - 1U) != 0)
        goto cleanup;
    stage = 321;
    if (smoke_wait(&client, "HTTP/1.1 200") != 0)
        goto cleanup;
    stage = 322;
    if (smoke_wait_closed(&client) != 0)
        goto cleanup;
    stage = 323;
    if (smoke_wait_connection_state(
            connection, PKGTOOL_HTTP_CONNECTION_STOPPED) != 0)
        goto cleanup;
    if (pkgtool_http_connection_status(connection, &connection_status) != 0)
        goto cleanup;
    stage = 325;
    if (connection_status.bytes_sent != sizeof(request) - 1U)
        goto cleanup;
    stage = 326;
    if (connection_status.bytes_received == 0U ||
        strstr(client.data, "{\"ok\":1}") == NULL)
        goto cleanup;
    stage = 33;
    if (pkgtool_http_connection_release(connection) != 0 ||
        pkgtool_http_connection_release(connection) != 0 ||
        pkgtool_http_connection_status(connection, &connection_status) != 0 ||
        connection_status.state != PKGTOOL_HTTP_CONNECTION_RECYCLED ||
        pkgtool_http_server_status("manager-smoke", &status) != 0 ||
        status.connection_slot_count != 1U ||
        status.active_connection_count != 0U)
        goto cleanup;
    errno = 0;
    if (pkgtool_http_connection_send(
            connection, request, sizeof(request) - 1U) == 0 ||
        errno != ENOTCONN)
        goto cleanup;
    errno = 0;
    if (pkgtool_http_connection_request(
            "missing-manager-server", &connection_config) != NULL ||
        errno != ESRCH)
        goto cleanup;
    revealed = pkgtool_http_connection_request(
        "manager-smoke", &connection_config);
    if (revealed != connection)
        goto cleanup;
    if (pkgtool_http_server_stop("manager-smoke") != 0 ||
        pkgtool_http_connection_status(
            revealed, &connection_status) != 0 ||
        connection_status.state != PKGTOOL_HTTP_CONNECTION_CONFIGURED)
        goto cleanup;
    connection = NULL;
    revealed = NULL;
    if (pkgtool_http_server_remove("manager-smoke") != 0 ||
        pkgtool_http_server_exists("manager-smoke") != 0)
        goto cleanup;
    stage = 4;
    result = 0;

cleanup:
    if (result != 0) {
        (void)fprintf(
            stderr,
            "http_manager_smoke failed stage=%d errno=%d response=%s\n",
            stage, errno, client.data);
    }
    if (connection != NULL)
        (void)pkgtool_http_connection_release(connection);
    if (pkgtool_http_server_exists("manager-smoke"))
        (void)pkgtool_http_server_remove("manager-smoke");
    pkgtool_http_manager_release();
    (void)pthread_cond_destroy(&client.changed);
    (void)pthread_mutex_destroy(&client.mutex);
    return result;
}
