/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http_advanced_routing_smoke.c
 * @brief Verifies wildcard, regex, multipart and route-policy behavior.
 */
#define _POSIX_C_SOURCE 200809L

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "http_server.h"

struct advanced_response {
    int64_t code;
};

static const struct pkgtool_http_field_rule advanced_response_fields[] = {
    {"code", "long long", NULL,
     offsetof(struct advanced_response, code), 0U, 0U},
    {0}
};

/** @brief Allocates one response with the supplied code. */
static void *advanced_response_make(
    int64_t code, int *response_count) {
    struct advanced_response *response;
    if (response_count == NULL)
        return NULL;
    response = (struct advanced_response *)calloc(1U, sizeof(*response));
    if (response == NULL)
        return NULL;
    response->code = code;
    *response_count = 1;
    return response;
}

static void *exact_handler(
    int argc, struct pkgtool_http_argument argv[], int *response_count,
    struct pkgtool_http_status *status) {
    (void)argc;
    (void)argv;
    (void)status;
    return advanced_response_make(101, response_count);
}

static void *template_handler(
    int argc, struct pkgtool_http_argument argv[], int *response_count,
    struct pkgtool_http_status *status) {
    (void)argc;
    (void)argv;
    (void)status;
    return advanced_response_make(102, response_count);
}

static void *double_wildcard_handler(
    int argc, struct pkgtool_http_argument argv[], int *response_count,
    struct pkgtool_http_status *status) {
    (void)argc;
    (void)argv;
    (void)status;
    return advanced_response_make(103, response_count);
}

static void *wildcard_handler(
    int argc, struct pkgtool_http_argument argv[], int *response_count,
    struct pkgtool_http_status *status) {
    (void)argc;
    (void)argv;
    (void)status;
    return advanced_response_make(104, response_count);
}

static void *regex_handler(
    int argc, struct pkgtool_http_argument argv[], int *response_count,
    struct pkgtool_http_status *status) {
    (void)argc;
    (void)argv;
    (void)status;
    return advanced_response_make(105, response_count);
}

/**
 * @brief Verifies wildcard PATH capture reaches the handler.
 */
static void *capture_wildcard_handler(
    int argc, struct pkgtool_http_argument argv[], int *response_count,
    struct pkgtool_http_status *status) {
    const char *value;
    (void)status;
    if (argc != 1)
        return NULL;
    value = (const char *)(uintptr_t)argv[0].data;
    return value != NULL && strcmp(value, "logo.png") == 0
        ? advanced_response_make(106, response_count) : NULL;
}

/**
 * @brief Verifies numbered regex PATH capture reaches the handler.
 */
static void *capture_regex_handler(
    int argc, struct pkgtool_http_argument argv[], int *response_count,
    struct pkgtool_http_status *status) {
    const char *value;
    (void)status;
    if (argc != 1)
        return NULL;
    value = (const char *)(uintptr_t)argv[0].data;
    return value != NULL && strcmp(value, "789") == 0
        ? advanced_response_make(107, response_count) : NULL;
}

/** @brief Releases one advanced response. */
static int advanced_response_end(void *response) {
    free(response);
    return 0;
}

/**
 * @brief Parses one GET request for direct route-registry dispatch.
 */
static struct pkgtool_http_message_request *make_get_request(
    const char *path) {
    char wire[512];
    int length;
    struct pkgtool_http_message_request *request;
    length = snprintf(
        wire, sizeof(wire), "GET %s HTTP/1.1\r\nHost: localhost\r\n\r\n",
        path);
    if (length <= 0 || (size_t)length >= sizeof(wire))
        return NULL;
    request = (struct pkgtool_http_message_request *)calloc(
        1U, sizeof(*request));
    if (request == NULL ||
        pkgtool_http_message_request_init(
            request, wire, (size_t)length) != 0) {
        free(request);
        return NULL;
    }
    return request;
}

/**
 * @brief Dispatches one direct GET and checks its response code.
 */
static int dispatch_code(
    struct pkgtool_http_message_route_registry *registry,
    const char *path, int64_t expected_code) {
    struct pkgtool_http_message_request *request =
        make_get_request(path);
    char output[128];
    char expected[64];
    size_t output_length = 0U;
    const char *content_type = NULL;
    int http_status = 0;
    int result;
    if (request == NULL)
        return 1;
    result = pkgtool_http_message_route_registry_dispatch(
        registry, request, output, sizeof(output), &output_length,
        &content_type, &http_status);
    pkgtool_http_message_request_release(request);
    free(request);
    (void)snprintf(
        expected, sizeof(expected), "{\"code\":%lld}",
        (long long)expected_code);
    return result == 0 && http_status == 200 &&
        strcmp(output, expected) == 0 ? 0 : 1;
}

/**
 * @brief Registers one response-code route.
 */
static int register_code_route(
    struct pkgtool_http_message_route_registry *registry,
    struct pkgtool_http_registration *registration,
    const char *path, enum pkgtool_http_path_mode mode,
    pkgtool_http_handler handler) {
    if (pkgtool_http_registration_init(
            registration, "GET", path, NULL,
            advanced_response_fields, sizeof(struct advanced_response),
            handler, advanced_response_end) != 0 ||
        pkgtool_http_registration_set_path_mode(registration, mode) != 0)
        return 1;
    return pkgtool_http_message_route_registry_register(
        registry, registration) == 0 ? 0 : 1;
}

/**
 * @brief Verifies wildcard, regex, priority and route-policy metadata.
 */
static int test_pattern_routes(void) {
    struct pkgtool_http_message_route_registry registry;
    struct pkgtool_http_registration exact_registration;
    struct pkgtool_http_registration template_registration;
    struct pkgtool_http_registration double_registration;
    struct pkgtool_http_registration wildcard_registration;
    struct pkgtool_http_registration regex_registration;
    struct pkgtool_http_registration invalid_registration;
    struct pkgtool_http_registration capture_registration;
    static const struct pkgtool_http_field_rule wildcard_capture_fields[] = {
        {"*", "char*", "PATH", 0U, 0U, PKGTOOL_HTTP_FIELD_REQUIRED},
        {0}
    };
    static const struct pkgtool_http_field_rule regex_capture_fields[] = {
        {"1", "char*", "PATH", 0U, 0U, PKGTOOL_HTTP_FIELD_REQUIRED},
        {0}
    };
    struct pkgtool_http_message_route *route = NULL;
    struct http_path_parameter parameters;
    const char *value;
    size_t value_length;
    int result = 1;
    int stage = 0;
    stage = 1;
    if (pkgtool_http_message_route_registry_init(&registry) != 0 ||
        register_code_route(
            &registry, &exact_registration, "/assets/app.js",
            PKGTOOL_HTTP_PATH_AUTO, exact_handler) != 0 ||
        register_code_route(
            &registry, &template_registration, "/api/users/{id}",
            PKGTOOL_HTTP_PATH_AUTO, template_handler) != 0 ||
        register_code_route(
            &registry, &double_registration, "/api/**",
            PKGTOOL_HTTP_PATH_AUTO, double_wildcard_handler) != 0 ||
        register_code_route(
            &registry, &wildcard_registration, "/static/*",
            PKGTOOL_HTTP_PATH_AUTO, wildcard_handler) != 0 ||
        register_code_route(
            &registry, &regex_registration,
            "^/assets/([0-9]+)\\.js$", PKGTOOL_HTTP_PATH_REGEX,
            regex_handler) != 0)
        goto cleanup;
    stage = 3;
    if (dispatch_code(&registry, "/assets/app.js", 101) != 0)
        goto cleanup;
    stage = 4;
    if (dispatch_code(&registry, "/assets/123.js", 105) != 0)
        goto cleanup;
    stage = 5;
    if (dispatch_code(&registry, "/static/logo.png", 104) != 0)
        goto cleanup;
    stage = 6;
    if (dispatch_code(&registry, "/api/users/42", 102) != 0)
        goto cleanup;
    stage = 7;
    if (dispatch_code(&registry, "/api/health", 103) != 0)
        goto cleanup;

    stage = 8;
    route = pkgtool_http_message_route_registry_match(
        &registry, NULL, "GET", "/static/logo.png", &parameters);
    if (route == NULL ||
        http_path_parameter_get(
            &parameters, "*", &value, &value_length) != 1 ||
        value_length != 8U || memcmp(value, "logo.png", 8U) != 0) {
        (void)http_path_parameter_release(&parameters);
        goto cleanup;
    }
    (void)http_path_parameter_release(&parameters);

    stage = 9;
    route = pkgtool_http_message_route_registry_match(
        &registry, NULL, "GET", "/api/a/b", &parameters);
    if (route == NULL ||
        http_path_parameter_get(
            &parameters, "**", &value, &value_length) != 1 ||
        value_length != 3U || memcmp(value, "a/b", 3U) != 0) {
        (void)http_path_parameter_release(&parameters);
        goto cleanup;
    }
    (void)http_path_parameter_release(&parameters);

    stage = 10;
    route = pkgtool_http_message_route_registry_match(
        &registry, NULL, "GET", "/assets/456.js", &parameters);
    if (route == NULL ||
        http_path_parameter_get(
            &parameters, "1", &value, &value_length) != 1 ||
        value_length != 3U || memcmp(value, "456", 3U) != 0) {
        (void)http_path_parameter_release(&parameters);
        goto cleanup;
    }
    (void)http_path_parameter_release(&parameters);

    stage = 11;
    if (pkgtool_http_registration_init(
            &capture_registration, "GET", "/capture/*",
            wildcard_capture_fields, advanced_response_fields,
            sizeof(struct advanced_response), capture_wildcard_handler,
            advanced_response_end) != 0 ||
        pkgtool_http_message_route_registry_register(
            &registry, &capture_registration) != 0 ||
        pkgtool_http_registration_init(
            &capture_registration, "GET", "^/regex-capture/([0-9]+)$",
            regex_capture_fields, advanced_response_fields,
            sizeof(struct advanced_response), capture_regex_handler,
            advanced_response_end) != 0 ||
        pkgtool_http_registration_set_path_mode(
            &capture_registration, PKGTOOL_HTTP_PATH_REGEX) != 0 ||
        pkgtool_http_message_route_registry_register(
            &registry, &capture_registration) != 0 ||
        dispatch_code(&registry, "/capture/logo.png", 106) != 0 ||
        dispatch_code(&registry, "/regex-capture/789", 107) != 0)
        goto cleanup;

    stage = 12;
    if (pkgtool_http_registration_init(
            &invalid_registration, "GET", "(", NULL,
            advanced_response_fields, sizeof(struct advanced_response),
            regex_handler, advanced_response_end) != 0 ||
        pkgtool_http_registration_set_path_mode(
            &invalid_registration, PKGTOOL_HTTP_PATH_REGEX) != 0 ||
        pkgtool_http_message_route_registry_register(
            &registry, &invalid_registration) == 0 ||
        pkgtool_http_registration_init(
            &invalid_registration, "GET", "/bad/**/tail", NULL,
            advanced_response_fields, sizeof(struct advanced_response),
            wildcard_handler, advanced_response_end) != 0 ||
        pkgtool_http_message_route_registry_register(
            &registry, &invalid_registration) == 0)
        goto cleanup;

    stage = 13;
    if (pkgtool_http_registration_init(
            &exact_registration, "GET", "/limits", NULL,
            advanced_response_fields, sizeof(struct advanced_response),
            exact_handler, advanced_response_end) != 0 ||
        pkgtool_http_registration_set_request_timeout_ms(
            &exact_registration, 75U) != 0 ||
        pkgtool_http_registration_set_request_body_limit(
            &exact_registration, 4096U) != 0 ||
        pkgtool_http_message_route_registry_register(
            &registry, &exact_registration) != 0)
        goto cleanup;
    route = pkgtool_http_message_route_registry_match(
        &registry, NULL, "GET", "/limits", &parameters);
    (void)http_path_parameter_release(&parameters);
    if (route == NULL ||
        pkgtool_http_message_route_get_request_timeout_ms(route) != 75U ||
        pkgtool_http_message_route_get_request_body_limit(route) != 4096U)
        goto cleanup;
    result = 0;

cleanup:
    if (result != 0)
        fprintf(stderr, "pattern stage %d\n", stage);
    (void)pkgtool_http_message_route_registry_release(&registry);
    return result;
}

/**
 * @brief Verifies memory and file-backed multipart parsing plus typed binding.
 */
static int test_multipart(void) {
    static const char multipart_body[] =
        "--BoundaryXYZ\r\n"
        "Content-Disposition: form-data; name=\"title\"\r\n"
        "\r\n"
        "hello world\r\n"
        "--BoundaryXYZ\r\n"
        "Content-Disposition: form-data; name=\"count\"\r\n"
        "\r\n"
        "42\r\n"
        "--BoundaryXYZ\r\n"
        "Content-Disposition: form-data; name=\"upload\"; "
        "filename=\"sample.txt\"\r\n"
        "Content-Type: text/plain\r\n"
        "\r\n"
        "file-content\r\n"
        "--BoundaryXYZ--\r\n";
    static const struct pkgtool_http_field_rule multipart_rules[] = {
        {"title", "char*", "MULTIPART", 0U, 0U,
         PKGTOOL_HTTP_FIELD_REQUIRED},
        {"count", "int", "MULTIPART", 0U, 0U,
         PKGTOOL_HTTP_FIELD_REQUIRED},
        {"upload", "http_part", "MULTIPART", 0U, 0U,
         PKGTOOL_HTTP_FIELD_REQUIRED},
        {0}
    };
    struct http_file_pool pool;
    struct pkgtool_http_message_request request;
    struct pkgtool_http_argument arguments[3];
    struct http_file *body_file = NULL;
    char wire[4096];
    char file_buffer[64];
    size_t read_count = 0U;
    int wire_length;
    int result = 1;
    int bind_result;
    if (http_file_pool_init(&pool, "/tmp") != 0)
        return 1;
    memset(&request, 0, sizeof(request));
    wire_length = snprintf(
        wire, sizeof(wire),
        "POST /upload HTTP/1.1\r\n"
        "Host: localhost\r\n"
        "Content-Type: multipart/form-data; boundary=BoundaryXYZ\r\n"
        "Content-Length: %zu\r\n"
        "\r\n%s",
        sizeof(multipart_body) - 1U, multipart_body);
    if (wire_length <= 0 || (size_t)wire_length >= sizeof(wire) ||
        pkgtool_http_message_request_init(
            &request, wire, (size_t)wire_length) != 0 ||
        pkgtool_http_message_request_set_file_pool(&request, &pool) != 0)
        goto cleanup_request;
    bind_result = pkgtool_http_message_request_prepare_multipart(&request);
    if (bind_result != 0) {
        fprintf(stderr, "multipart prepare=%d\n", bind_result);
        goto cleanup_request;
    }
    bind_result = pkgtool_http_message_request_bind_record(
        &request, 0U, 1U, 0, multipart_rules, 3U, arguments);
    if (bind_result != 0) {
        fprintf(stderr, "slow multipart bind=%d\n", bind_result);
        goto cleanup_request;
    }
    if (arguments[0].length != sizeof("hello world") - 1U ||
        strcmp(
            (const char *)(uintptr_t)arguments[0].data,
            "hello world") != 0) {
        fprintf(
            stderr, "title mismatch length=%llu value=%s\n",
            (unsigned long long)arguments[0].length,
            (const char *)(uintptr_t)arguments[0].data);
        goto cleanup_arguments;
    }
    {
        int count = 0;
        memcpy(&count, &arguments[1].data, sizeof(count));
        if (count != 42) {
            fprintf(stderr, "count mismatch=%d\n", count);
            goto cleanup_arguments;
        }
    }
    {
        struct http_part *part =
            (struct http_part *)(uintptr_t)arguments[2].data;
        struct http_file *content;
        if (part == NULL || !http_part_is_file(part) ||
            strcmp(http_part_get_name(part), "upload") != 0 ||
            strcmp(http_part_get_filename(part), "sample.txt") != 0 ||
            strcmp(
                http_part_get_content_type(part), "text/plain") != 0) {
            fprintf(stderr, "part metadata mismatch\n");
            goto cleanup_arguments;
        }
        content = http_part_get_content(part);
        if (content == NULL ||
            http_file_read(
                content, 0U, file_buffer, sizeof(file_buffer),
                &read_count) != 0 ||
            read_count != sizeof("file-content") - 1U ||
            memcmp(file_buffer, "file-content", read_count) != 0) {
            fprintf(stderr, "part content mismatch=%zu\n", read_count);
            goto cleanup_arguments;
        }
    }
    free((void *)(uintptr_t)arguments[0].data);
    arguments[0].data = 0U;
    (void)pkgtool_http_message_request_release(&request);

    memset(&request, 0, sizeof(request));
    body_file = http_file_pool_request_file_auto(&pool);
    if (body_file == NULL ||
        http_file_write(
            body_file, 0U, multipart_body,
            sizeof(multipart_body) - 1U, NULL) != 0 ||
        pkgtool_http_message_request_init(
            &request, wire, (size_t)wire_length) != 0 ||
        pkgtool_http_message_request_set_file_pool(&request, &pool) != 0 ||
        pkgtool_http_message_request_set_prebound_file(
            &request, body_file) != 0)
        goto cleanup_request;
    body_file = NULL;
    memset(arguments, 0, sizeof(arguments));
    bind_result = pkgtool_http_message_request_bind_record(
        &request, 0U, 1U, 0, multipart_rules, 3U, arguments);
    if (bind_result != 0) {
        fprintf(stderr, "file multipart bind=%d\n", bind_result);
        goto cleanup_request;
    }
    if (http_multipart_form_get_count(
            pkgtool_http_message_request_get_multipart(&request)) != 3U) {
        fprintf(stderr, "file multipart count mismatch\n");
        free((void *)(uintptr_t)arguments[0].data);
        goto cleanup_request;
    }
    free((void *)(uintptr_t)arguments[0].data);
    arguments[0].data = 0U;
    result = http_file_pool_get_file_count(&pool) == 3U ? 0 : 1;
    if (result != 0)
        fprintf(
            stderr, "multipart pool count=%zu\n",
            http_file_pool_get_file_count(&pool));

cleanup_request:
    if (body_file != NULL)
        (void)http_file_pool_release_file(&pool, body_file);
    (void)pkgtool_http_message_request_release(&request);
    (void)http_file_pool_release(&pool);
    return result;

cleanup_arguments:
    free((void *)(uintptr_t)arguments[0].data);
    (void)pkgtool_http_message_request_release(&request);
    (void)http_file_pool_release(&pool);
    return 1;
}

int main(void) {
    if (test_pattern_routes() != 0) {
        fprintf(stderr, "advanced pattern routing failed\n");
        return 1;
    }
    if (test_multipart() != 0) {
        fprintf(stderr, "multipart parsing/binding failed\n");
        return 1;
    }
    return 0;
}
