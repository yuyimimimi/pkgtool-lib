/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http_benchmark.c
 * @brief Measures HTTP/1 keep-alive request throughput on a real loopback server.
 * @note This is an opt-in benchmark executable and is not part of ctest.
 */
#define _POSIX_C_SOURCE 200809L

#include <arpa/inet.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#include "http_server.h"

struct bench_client {
    uint16_t port;
    int request_count;
    int failed;
};

/**
 * @brief Handles one benchmark request without allocating a response.
 */
static void *benchmark_handler(
    int argc, struct pkgtool_http_argument argv[], int *response_count,
    struct pkgtool_http_status *status) {
    (void)argc;
    (void)argv;
    (void)status;
    if (response_count != NULL)
        *response_count = 0;
    return NULL;
}

/**
 * @brief Releases one benchmark response.
 */
static int benchmark_end(void *response) {
    free(response);
    return 0;
}

/**
 * @brief Connects one loopback TCP client.
 */
static int benchmark_connect(uint16_t port) {
    struct sockaddr_in address;
    struct timeval timeout = {10, 0};
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0)
        return -1;
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(0x7f000001U);
    if (connect(
            fd, (const struct sockaddr *)&address,
            sizeof(address)) != 0) {
        (void)close(fd);
        return -1;
    }
    (void)setsockopt(
        fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
    (void)setsockopt(
        fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
    return fd;
}

/**
 * @brief Sends every byte or fails.
 */
static int benchmark_send(int fd, const void *data, size_t size) {
    const unsigned char *bytes = data;
    size_t offset = 0U;
    while (offset < size) {
        ssize_t sent = send(
            fd, bytes + offset, size - offset, MSG_NOSIGNAL);
        if (sent <= 0)
            return -1;
        offset += (size_t)sent;
    }
    return 0;
}

/**
 * @brief Reads and validates one tiny benchmark response.
 */
static int benchmark_read_response(int fd) {
    char response[2048];
    size_t received = 0U;
    char *header_end;
    char *length_text;
    size_t content_length;
    size_t body_received;
    char body[2];
    for (;;) {
        ssize_t size = recv(
            fd, response + received, sizeof(response) - 1U - received, 0);
        if (size <= 0)
            return -1;
        received += (size_t)size;
        response[received] = '\0';
        header_end = strstr(response, "\r\n\r\n");
        if (header_end != NULL)
            break;
        if (received + 1U >= sizeof(response))
            return -1;
    }
    if (strncmp(response, "HTTP/1.1 200", sizeof("HTTP/1.1 200") - 1U) != 0) {
        fprintf(stderr, "unexpected benchmark response:\n%s\n", response);
        return -1;
    }
    length_text = strstr(response, "\r\nContent-Length:");
    if (length_text == NULL || strstr(response, "\r\nConnection:") == NULL) {
        fprintf(stderr, "benchmark response metadata missing:\n%s\n", response);
        return -1;
    }
    length_text += sizeof("\r\nContent-Length:") - 1U;
    content_length = (size_t)strtoul(length_text, NULL, 10);
    if (content_length != 2U) {
        fprintf(stderr, "benchmark response length=%zu\n", content_length);
        return -1;
    }
    {
        size_t available =
            received - (size_t)(header_end + 4U - response);
        body_received = available < sizeof(body) ? available : sizeof(body);
        if (body_received != 0U)
            memcpy(body, header_end + 4U, body_received);
    }
    while (body_received < content_length) {
        ssize_t size = recv(
            fd, body + body_received, content_length - body_received, 0);
        if (size <= 0)
            return -1;
        body_received += (size_t)size;
    }
    if (memcmp(body, "[]", 2U) != 0) {
        fprintf(
            stderr, "benchmark body mismatch: %.2s\n", body);
        return -1;
    }
    return 0;
}

/**
 * @brief Runs one persistent-connection client.
 */
static void *benchmark_client_main(void *argument) {
    static const char keep_alive_request[] =
        "GET /bench HTTP/1.1\r\n"
        "Host: localhost\r\n"
        "Connection: keep-alive\r\n\r\n";
    static const char close_request[] =
        "GET /bench HTTP/1.1\r\n"
        "Host: localhost\r\n"
        "Connection: close\r\n\r\n";
    struct bench_client *client = argument;
    int fd = benchmark_connect(client->port);
    int index;
    if (fd < 0) {
        client->failed = 1;
        return NULL;
    }
    for (index = 0; index < client->request_count; ++index) {
        const char *request = index + 1 == client->request_count
            ? close_request : keep_alive_request;
        size_t request_size = index + 1 == client->request_count
            ? sizeof(close_request) - 1U : sizeof(keep_alive_request) - 1U;
        if (benchmark_send(fd, request, request_size) != 0 ||
            benchmark_read_response(fd) != 0) {
            client->failed = 1;
            break;
        }
    }
    (void)close(fd);
    return NULL;
}

/**
 * @brief Registers one benchmark route.
 */
static int benchmark_register(
    struct http_server *server, const char *path) {
    struct pkgtool_http_registration registration;
    if (pkgtool_http_registration_init(
            &registration, "GET", path, NULL, NULL, 0U,
            benchmark_handler, benchmark_end) != 0)
        return -1;
    return http_server_register(server, &registration);
}

/**
 * @brief Runs one configurable loopback throughput measurement.
 */
int main(int argc, char **argv) {
    struct http_server server;
    struct bench_client *clients = NULL;
    pthread_t *threads = NULL;
    struct timespec start;
    struct timespec end;
    uint16_t port = 0U;
    int client_count = argc > 1 ? atoi(argv[1]) : 8;
    int requests_per_client = argc > 2 ? atoi(argv[2]) : 500;
    int route_count = argc > 3 ? atoi(argv[3]) : 17;
    int result = 1;
    int index;
    int started_clients = 0;
    int joined_clients = 0;
    const char *stage = "initialize";
    size_t total_requests;
    double elapsed_ms;
    if (client_count <= 0 || requests_per_client <= 0 ||
        route_count < 1 || route_count > 64)
        return 2;
    if (http_server_init(&server, "http-benchmark") != 0)
        return 2;
    clients = calloc((size_t)client_count, sizeof(*clients));
    threads = calloc((size_t)client_count, sizeof(*threads));
    stage = "configure";
    if (clients == NULL || threads == NULL ||
        http_server_set_bind_address(&server, "127.0.0.1") != 0 ||
        http_server_set_port(&server, 0U) != 0 ||
        http_server_set_max_requests_per_connection(
            &server, (size_t)requests_per_client + 1U) != 0 ||
        benchmark_register(&server, "/bench") != 0)
        goto cleanup;
    for (index = 1; index < route_count; ++index) {
        char filler_path[64];
        (void)snprintf(
            filler_path, sizeof(filler_path), "/filler/%d", index);
        if (benchmark_register(&server, filler_path) != 0)
            goto cleanup;
    }
    stage = "start";
    if (http_server_start(&server, &port) != 0)
        goto cleanup;
    stage = "create clients";
    (void)clock_gettime(CLOCK_MONOTONIC, &start);
    for (index = 0; index < client_count; ++index) {
        clients[index].port = port;
        clients[index].request_count = requests_per_client;
        if (pthread_create(
                &threads[index], NULL,
                benchmark_client_main, &clients[index]) != 0)
            goto cleanup;
        started_clients += 1;
    }
    for (index = 0; index < started_clients; ++index) {
        stage = "join clients";
        (void)pthread_join(threads[index], NULL);
        joined_clients += 1;
        if (clients[index].failed) {
            fprintf(stderr, "benchmark client %d failed\n", index);
            goto cleanup;
        }
    }
    (void)clock_gettime(CLOCK_MONOTONIC, &end);
    total_requests = (size_t)client_count * (size_t)requests_per_client;
    elapsed_ms =
        (double)(end.tv_sec - start.tv_sec) * 1000.0 +
        (double)(end.tv_nsec - start.tv_nsec) / 1000000.0;
    printf(
        "requests=%zu clients=%d routes=%d elapsed_ms=%.3f "
        "requests_per_second=%.2f\n",
        total_requests, client_count, route_count, elapsed_ms,
        elapsed_ms == 0.0 ? 0.0 :
            (double)total_requests * 1000.0 / elapsed_ms);
    result = 0;

cleanup:
    if (result != 0)
        fprintf(stderr, "benchmark failed at %s\n", stage);
    for (index = joined_clients; index < started_clients; ++index)
        (void)pthread_join(threads[index], NULL);
    if (http_server_get_started(&server) &&
        http_server_stop_force(&server) != 0)
        result = 1;
    if (http_server_release(&server) != 0)
        result = 1;
    free(threads);
    free(clients);
    return result;
}
