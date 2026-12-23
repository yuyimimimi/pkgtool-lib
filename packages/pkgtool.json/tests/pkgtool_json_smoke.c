/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file pkgtool_json_smoke.c
 * @brief Verifies bounded JSON parsing and server IP/port configuration extraction.
 * @note The test executes without allocation or external libraries.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "pkgtool_json.h"

/**
 * @brief Reads one nested object member.
 *
 * @param json Parsed JSON object.
 * @param object Parent object token.
 * @param key Child key.
 * @param output Child value token.
 *
 * @return Returns 0 when found; -1 otherwise.
 */
static int child(struct pkgtool_json *json, size_t object, const char *key, size_t *output) {
    return pkgtool_json_object_get(json, object, key, output);
}

/**
 * @brief Runs the JSON interpreter smoke test.
 *
 * @return Returns 0 on success; 1 on failure.
 */
int main(void) {
    static const char text[] =
        "{\n"
        "  \"server\": {\n"
        "    \"ip\": \"127.0.0.1\",\n"
        "    \"port\": 8780,\n"
        "    \"tls\": false,\n"
        "    \"aliases\": [\"localhost\", \"sandbox\"]\n"
        "  }\n"
        "}\n";
    struct pkgtool_json json;
    struct pkgtool_json escaped;
    struct pkgtool_json controls;
    struct pkgtool_json invalid;
    char ip[64];
    char escaped_value[64];
    int64_t port;
    int tls;
    size_t root;
    size_t server;
    size_t address;
    size_t port_token;
    size_t tls_token;
    size_t aliases;
    size_t first_alias;
    if (pkgtool_json_init(&json, text, sizeof(text) - 1U) != 0 ||
        pkgtool_json_parse(&json) != 0 || pkgtool_json_token_count(&json) == 0U ||
        json.token_type[0] != PKGTOOL_JSON_TYPE_OBJECT) {
        fprintf(stderr, "parse failed: %s at %zu\n", pkgtool_json_error_message(&json),
                pkgtool_json_error_offset(&json));
        return 1;
    }
    root = 0U;
    if (child(&json, root, "server", &server) != 0 ||
        child(&json, server, "ip", &address) != 0 ||
        pkgtool_json_string_copy(&json, address, ip, sizeof(ip)) != 0 ||
        child(&json, server, "port", &port_token) != 0 ||
        pkgtool_json_integer(&json, port_token, &port) != 0 ||
        child(&json, server, "tls", &tls_token) != 0 ||
        pkgtool_json_boolean(&json, tls_token, &tls) != 0 ||
        child(&json, server, "aliases", &aliases) != 0 ||
        pkgtool_json_token_type(&json, aliases) != PKGTOOL_JSON_TYPE_ARRAY ||
        pkgtool_json_token_size(&json, aliases) != 2U ||
        pkgtool_json_token_parent(&json, aliases + 1U) != aliases ||
        child(&json, aliases + 1U, "missing", &first_alias) == 0) {
        fprintf(stderr, "config extraction failed\n");
        return 1;
    }
    first_alias = aliases + 1U;
    if (strcmp(ip, "127.0.0.1") != 0 || port != 8780 || tls != 0 ||
        pkgtool_json_string_equals(&json, first_alias, "localhost") != 1) {
        fprintf(stderr, "config values mismatch\n");
        return 1;
    }
    if (pkgtool_json_init(&escaped,
                          "{\"serve\\u0072\":{\"host\":\"sandbox\\u002eexample\"}}",
                          strlen("{\"serve\\u0072\":{\"host\":\"sandbox\\u002eexample\"}}")) != 0 ||
        pkgtool_json_parse(&escaped) != 0 ||
        child(&escaped, 0U, "server", &server) != 0 ||
        child(&escaped, server, "host", &address) != 0 ||
        pkgtool_json_string_copy(&escaped, address, escaped_value,
                                 sizeof(escaped_value)) != 0 ||
        strcmp(escaped_value, "sandbox.example") != 0) {
        fprintf(stderr, "escaped JSON failed\n");
        return 1;
    }
    if (pkgtool_json_init(
            &controls, "{\"value\":\"a\\nb\\r\\t\\b\\f\"}",
            strlen("{\"value\":\"a\\nb\\r\\t\\b\\f\"}")) != 0 ||
        pkgtool_json_parse(&controls) != 0 ||
        child(&controls, 0U, "value", &address) != 0 ||
        pkgtool_json_string_copy(
            &controls, address, escaped_value,
            sizeof(escaped_value)) != 0 ||
        strcmp(escaped_value, "a\nb\r\t\b\f") != 0) {
        fprintf(stderr, "simple JSON escape decoding failed\n");
        return 1;
    }
    {
        int parse_result;
        if (pkgtool_json_init(&invalid, "{\"ip\":\"bad\\qvalue\"}",
                              strlen("{\"ip\":\"bad\\qvalue\"}")) != 0) {
            fprintf(stderr, "invalid JSON initialization failed\n");
            return 1;
        }
        parse_result = pkgtool_json_parse(&invalid);
        if (parse_result == 0 || pkgtool_json_error(&invalid) != PKGTOOL_JSON_ERROR_SYNTAX) {
            fprintf(stderr, "invalid JSON was accepted: result=%d error=%d offset=%zu message=%s\n",
                    parse_result, pkgtool_json_error(&invalid),
                    pkgtool_json_error_offset(&invalid),
                    pkgtool_json_error_message(&invalid));
            return 1;
        }
    }
    return 0;
}
