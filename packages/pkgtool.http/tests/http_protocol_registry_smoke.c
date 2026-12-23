/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http_protocol_registry_smoke.c
 * @brief Verifies protocol provider registration, lookup and duplicate rejection.
 * @note This test does not advertise h2 from a production server.
 */
#include <stdio.h>

#include "http_protocol_registry.h"

/**
 * @brief Records one provider feed call.
 *
 * @return Fixed protocol marker.
 */
static int test_feed(
    void *context, struct http_server *server,
    struct http_session *session, const void *data, size_t size) {
    int *marker = (int *)context;
    (void)server;
    (void)session;
    (void)data;
    (void)size;
    return marker == NULL ? -1 : *marker;
}

/**
 * @brief Fails one registry assertion.
 *
 * @param message Failure label.
 * @param line Source line.
 * @return Always returns 1.
 */
static int fail(const char *message, int line) {
    fprintf(stderr, "http_protocol_registry_smoke:%d: %s\n", line, message);
    return 1;
}

/**
 * @brief Runs registry positive and negative-path checks.
 *
 * @return 0 on success; 1 on failure.
 */
int main(void) {
    struct http_protocol_provider http1;
    struct http_protocol_provider http2;
    struct http_protocol_registry registry;
    int marker1 = 1;
    int marker2 = 2;
    if (http_protocol_registry_init(&registry) != 0 ||
        http_protocol_provider_init(
            &http1, HTTP_PROTOCOL_HTTP1, "http/1.1", &marker1,
            NULL, test_feed, NULL) != 0 ||
        http_protocol_provider_init(
            &http2, HTTP_PROTOCOL_HTTP2, "h2", &marker2,
            NULL, test_feed, NULL) != 0)
        return fail("initialize", __LINE__);
    if (http_protocol_registry_register(&registry, &http1) != 0 ||
        http_protocol_registry_register(&registry, &http2) != 0 ||
        http_protocol_registry_count(&registry) != 2U ||
        http_protocol_registry_find_family(
            &registry, HTTP_PROTOCOL_HTTP1) != &http1 ||
        http_protocol_registry_find_family(
            &registry, HTTP_PROTOCOL_HTTP2) != &http2 ||
        http_protocol_registry_find_alpn(
            &registry, "http/1.1", 8U) != &http1 ||
        http_protocol_registry_find_alpn(
            &registry, "h2", 2U) != &http2)
        return fail("lookup", __LINE__);
    if (http_protocol_registry_register(&registry, &http1) == 0 ||
        http_protocol_registry_find_alpn(
            &registry, "missing", 7U) != NULL ||
        http_protocol_provider_get_feed(&http1)(
            http_protocol_provider_get_context(&http1),
            NULL, NULL, NULL, 0U) != marker1)
        return fail("duplicate/find/feed", __LINE__);
    if (http_protocol_registry_release(&registry) != 0 ||
        http_protocol_provider_release(&http2) != 0 ||
        http_protocol_provider_release(&http1) != 0)
        return fail("release", __LINE__);
    return 0;
}
