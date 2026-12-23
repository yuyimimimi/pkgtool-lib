/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file pkgtool_http_message_route.h
 * @brief Defines and implements one registry-owned HTTP route.
 */
#ifndef PKGTOOL_HTTP_MESSAGE_ROUTE_H
#define PKGTOOL_HTTP_MESSAGE_ROUTE_H

#include <regex.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pkgtool_http_field_rule.h"
#include "pkgtool_http_message_request.h"
#include "pkgtool_http_message_response_output.h"
#include "pkgtool_http_registration.h"
#include "../../server/config/pkgtool_http_server_config.h"

/**
 * @brief One deep-copied route registration.
 */
struct pkgtool_http_message_route {
    const void *owner;
    char *method;
    char *path;
    struct pkgtool_http_field_rule *request_fields;
    size_t request_field_count;
    struct pkgtool_http_field_rule *response_fields;
    size_t response_field_count;
    size_t response_struct_size;
    enum pkgtool_http_path_mode path_mode;
    regex_t path_regex;
    uint32_t request_timeout_ms;
    size_t request_body_limit;
    uint64_t registration_sequence;
    pkgtool_http_handler handler;
    pkgtool_http_end_handler end_handler;
    bool regex_initialized;
    struct pkgtool_http_message_route *next;
};

/**
 * @brief Reads the route owner.
 *
 * @param this Route; must not be NULL.
 *
 * @return Opaque owner.
 */
static inline const void *pkgtool_http_message_route_get_owner(
    const struct pkgtool_http_message_route *this) {
    return this->owner;
}

/**
 * @brief Sets the route owner.
 *
 * @param this Route; must not be NULL.
 * @param owner Opaque owner.
 *
 * @return Always returns 0.
 */
static inline int pkgtool_http_message_route_set_owner(
    struct pkgtool_http_message_route *this, const void *owner) {
    this->owner = owner;
    return 0;
}

/**
 * @brief Reads the route method.
 *
 * @param this Route; must not be NULL.
 *
 * @return Borrowed method text.
 */
static inline const char *pkgtool_http_message_route_get_method(
    const struct pkgtool_http_message_route *this) {
    return this->method;
}

/**
 * @brief Sets the route method.
 *
 * @param this Route; must not be NULL.
 * @param method Owned method text.
 *
 * @return Always returns 0.
 */
static inline int pkgtool_http_message_route_set_method(
    struct pkgtool_http_message_route *this, char *method) {
    this->method = method;
    return 0;
}

/**
 * @brief Reads the route path.
 *
 * @param this Route; must not be NULL.
 *
 * @return Borrowed path text.
 */
static inline const char *pkgtool_http_message_route_get_path(
    const struct pkgtool_http_message_route *this) {
    return this->path;
}

/**
 * @brief Sets the route path.
 *
 * @param this Route; must not be NULL.
 * @param path Owned path text.
 *
 * @return Always returns 0.
 */
static inline int pkgtool_http_message_route_set_path(
    struct pkgtool_http_message_route *this, char *path) {
    this->path = path;
    return 0;
}

/**
 * @brief Reads request fields.
 *
 * @param this Route; must not be NULL.
 *
 * @return Owned request-field array.
 */
static inline const struct pkgtool_http_field_rule *
pkgtool_http_message_route_get_request_fields(
    const struct pkgtool_http_message_route *this) {
    return this->request_fields;
}

/**
 * @brief Sets request fields.
 *
 * @param this Route; must not be NULL.
 * @param fields Owned field array.
 *
 * @return Always returns 0.
 */
static inline int pkgtool_http_message_route_set_request_fields(
    struct pkgtool_http_message_route *this,
    struct pkgtool_http_field_rule *fields) {
    this->request_fields = fields;
    return 0;
}

/**
 * @brief Reads request field count.
 *
 * @param this Route; must not be NULL.
 *
 * @return Field count.
 */
static inline size_t pkgtool_http_message_route_get_request_field_count(
    const struct pkgtool_http_message_route *this) {
    return this->request_field_count;
}

/**
 * @brief Sets request field count.
 *
 * @param this Route; must not be NULL.
 * @param count Field count.
 *
 * @return Always returns 0.
 */
static inline int pkgtool_http_message_route_set_request_field_count(
    struct pkgtool_http_message_route *this, size_t count) {
    this->request_field_count = count;
    return 0;
}

/**
 * @brief Reads response fields.
 *
 * @param this Route; must not be NULL.
 *
 * @return Owned response-field array.
 */
static inline const struct pkgtool_http_field_rule *
pkgtool_http_message_route_get_response_fields(
    const struct pkgtool_http_message_route *this) {
    return this->response_fields;
}

/**
 * @brief Sets response fields.
 *
 * @param this Route; must not be NULL.
 * @param fields Owned field array.
 *
 * @return Always returns 0.
 */
static inline int pkgtool_http_message_route_set_response_fields(
    struct pkgtool_http_message_route *this,
    struct pkgtool_http_field_rule *fields) {
    this->response_fields = fields;
    return 0;
}

/**
 * @brief Reads response field count.
 *
 * @param this Route; must not be NULL.
 *
 * @return Field count.
 */
static inline size_t pkgtool_http_message_route_get_response_field_count(
    const struct pkgtool_http_message_route *this) {
    return this->response_field_count;
}

/**
 * @brief Sets response field count.
 *
 * @param this Route; must not be NULL.
 * @param count Field count.
 *
 * @return Always returns 0.
 */
static inline int pkgtool_http_message_route_set_response_field_count(
    struct pkgtool_http_message_route *this, size_t count) {
    this->response_field_count = count;
    return 0;
}

/**
 * @brief Reads response structure size.
 *
 * @param this Route; must not be NULL.
 *
 * @return Structure byte size.
 */
static inline size_t pkgtool_http_message_route_get_response_struct_size(
    const struct pkgtool_http_message_route *this) {
    return this->response_struct_size;
}

/**
 * @brief Sets response structure size.
 *
 * @param this Route; must not be NULL.
 * @param size Structure byte size.
 *
 * @return Always returns 0.
 */
static inline int pkgtool_http_message_route_set_response_struct_size(
    struct pkgtool_http_message_route *this, size_t size) {
    this->response_struct_size = size;
    return 0;
}

/**
 * @brief Reads the resolved path mode.
 *
 * @param this Route.
 * @return Exact, template, wildcard or regex mode.
 */
static inline enum pkgtool_http_path_mode
pkgtool_http_message_route_get_path_mode(
    const struct pkgtool_http_message_route *this) {
    return this->path_mode;
}

/**
 * @brief Sets the resolved path mode.
 *
 * @param this Route.
 * @param value Resolved mode.
 * @return 0 on success; -1 for invalid mode.
 */
static inline int pkgtool_http_message_route_set_path_mode(
    struct pkgtool_http_message_route *this,
    enum pkgtool_http_path_mode value) {
    if (this == NULL || value < PKGTOOL_HTTP_PATH_AUTO ||
        value > PKGTOOL_HTTP_PATH_REGEX)
        return -1;
    this->path_mode = value;
    return 0;
}

/**
 * @brief Compiles one POSIX extended regular expression for this route.
 *
 * @param this Route in regex mode.
 * @param pattern Expression text.
 * @return 0 on success; -1 for malformed/oversized expression.
 */
static inline int pkgtool_http_message_route_compile_regex(
    struct pkgtool_http_message_route *this, const char *pattern) {
    int status;
    if (this == NULL || pattern == NULL || pattern[0] == '\0')
        return -1;
    if (this->regex_initialized) {
        regfree(&this->path_regex);
        this->regex_initialized = false;
    }
    status = regcomp(&this->path_regex, pattern, REG_EXTENDED);
    if (status != 0)
        return -1;
    if (this->path_regex.re_nsub + 1U >
        CONFIG_PKGTOOL_HTTP_SERVER_ROUTE_CAPTURE_LIMIT) {
        regfree(&this->path_regex);
        return -1;
    }
    this->regex_initialized = true;
    return 0;
}

/**
 * @brief Matches this route against one complete request path.
 *
 * @param this Route.
 * @param path Request path without query.
 * @param parameters Output captures; caller releases.
 * @param literal_count Output literal-segment count.
 * @param specificity Output within-mode specificity; larger is better.
 * @return 1 match, 0 no match, -1 malformed pattern/allocation failure.
 */
static inline int pkgtool_http_message_route_match(
    struct pkgtool_http_message_route *this, const char *path,
    struct http_path_parameter *parameters, size_t *literal_count,
    size_t *specificity) {
    enum pkgtool_http_path_mode mode;
    if (literal_count != NULL)
        *literal_count = 0U;
    if (specificity != NULL)
        *specificity = 0U;
    if (this == NULL || path == NULL || parameters == NULL)
        return -1;
    mode = this->path_mode;
    if (mode != PKGTOOL_HTTP_PATH_REGEX)
        return http_path_parameter_match(
            parameters, this->path, path, literal_count);
    {
        regmatch_t matches[CONFIG_PKGTOOL_HTTP_SERVER_ROUTE_CAPTURE_LIMIT];
        size_t index;
        size_t path_length = strlen(path);
        int status;
        if (!this->regex_initialized)
            return -1;
        status = regexec(
            &this->path_regex, path,
            CONFIG_PKGTOOL_HTTP_SERVER_ROUTE_CAPTURE_LIMIT,
            matches, 0);
        if (status == REG_NOMATCH)
            return 0;
        if (status != 0)
            return -1;
        if (matches[0].rm_so != 0 ||
            (size_t)matches[0].rm_eo != path_length)
            return 0;
        if (http_path_parameter_init(parameters) != 0)
            return -1;
        for (index = 0U;
             index <= this->path_regex.re_nsub &&
             index < CONFIG_PKGTOOL_HTTP_SERVER_ROUTE_CAPTURE_LIMIT;
             ++index) {
            char name[24];
            int name_length;
            if (matches[index].rm_so < 0)
                continue;
            name_length = snprintf(
                name, sizeof(name), "%zu", index);
            if (name_length <= 0 ||
                (size_t)name_length >= sizeof(name) ||
                http_path_parameter_set(
                    parameters, name, (size_t)name_length,
                    path + matches[index].rm_so,
                    (size_t)(matches[index].rm_eo -
                             matches[index].rm_so)) != 0) {
                (void)http_path_parameter_release(parameters);
                return -1;
            }
        }
        return 1;
    }
}

/**
 * @brief Reads the route request deadline.
 *
 * @param this Route.
 * @return Millisecond override; zero inherits server configuration.
 */
static inline uint32_t pkgtool_http_message_route_get_request_timeout_ms(
    const struct pkgtool_http_message_route *this) {
    return this->request_timeout_ms;
}

/**
 * @brief Sets the route request deadline.
 *
 * @param this Route.
 * @param value Millisecond override.
 * @return 0 on success; -1 for NULL input.
 */
static inline int pkgtool_http_message_route_set_request_timeout_ms(
    struct pkgtool_http_message_route *this, uint32_t value) {
    if (this == NULL)
        return -1;
    this->request_timeout_ms = value;
    return 0;
}

/**
 * @brief Reads the route request-body limit.
 *
 * @param this Route.
 * @return Byte override; zero inherits server configuration.
 */
static inline size_t pkgtool_http_message_route_get_request_body_limit(
    const struct pkgtool_http_message_route *this) {
    return this->request_body_limit;
}

/**
 * @brief Sets the route request-body limit.
 *
 * @param this Route.
 * @param value Byte override.
 * @return 0 on success; -1 for NULL input.
 */
static inline int pkgtool_http_message_route_set_request_body_limit(
    struct pkgtool_http_message_route *this, size_t value) {
    if (this == NULL)
        return -1;
    this->request_body_limit = value;
    return 0;
}

/**
 * @brief Reads the monotonically assigned route priority sequence.
 *
 * @param this Route.
 * @return Registration sequence.
 */
static inline uint64_t pkgtool_http_message_route_get_registration_sequence(
    const struct pkgtool_http_message_route *this) {
    return this->registration_sequence;
}

/**
 * @brief Sets the monotonically assigned route priority sequence.
 *
 * @param this Route.
 * @param value Registration sequence.
 * @return 0 on success; -1 for NULL input.
 */
static inline int pkgtool_http_message_route_set_registration_sequence(
    struct pkgtool_http_message_route *this, uint64_t value) {
    if (this == NULL)
        return -1;
    this->registration_sequence = value;
    return 0;
}

/**
 * @brief Reads the request handler.
 *
 * @param this Route; must not be NULL.
 *
 * @return Handler callback.
 */
static inline pkgtool_http_handler pkgtool_http_message_route_get_handler(
    const struct pkgtool_http_message_route *this) {
    return this->handler;
}

/**
 * @brief Sets the request handler.
 *
 * @param this Route; must not be NULL.
 * @param handler Handler callback.
 *
 * @return Always returns 0.
 */
static inline int pkgtool_http_message_route_set_handler(
    struct pkgtool_http_message_route *this, pkgtool_http_handler handler) {
    this->handler = handler;
    return 0;
}

/**
 * @brief Reads the response cleanup handler.
 *
 * @param this Route; must not be NULL.
 *
 * @return Cleanup callback.
 */
static inline pkgtool_http_end_handler
pkgtool_http_message_route_get_end_handler(
    const struct pkgtool_http_message_route *this) {
    return this->end_handler;
}

/**
 * @brief Sets the response cleanup handler.
 *
 * @param this Route; must not be NULL.
 * @param end_handler Cleanup callback.
 *
 * @return Always returns 0.
 */
static inline int pkgtool_http_message_route_set_end_handler(
    struct pkgtool_http_message_route *this,
    pkgtool_http_end_handler end_handler) {
    this->end_handler = end_handler;
    return 0;
}

/**
 * @brief Reads the next route.
 *
 * @param this Route; must not be NULL.
 *
 * @return Next route or NULL.
 */
static inline struct pkgtool_http_message_route *
pkgtool_http_message_route_get_next(
    const struct pkgtool_http_message_route *this) {
    return this->next;
}

/**
 * @brief Sets the next route.
 *
 * @param this Route; must not be NULL.
 * @param next Next route or NULL.
 *
 * @return Always returns 0.
 */
static inline int pkgtool_http_message_route_set_next(
    struct pkgtool_http_message_route *this,
    struct pkgtool_http_message_route *next) {
    this->next = next;
    return 0;
}

/**
 * @brief Initializes an empty route.
 *
 * @param this Route; must not be NULL.
 *
 * @return 0 success; -1 invalid input.
 */
static inline int pkgtool_http_message_route_init(
    struct pkgtool_http_message_route *this) {
    if (this == NULL)
        return -1;
    memset(this, 0, sizeof(*this));
    return 0;
}

/**
 * @brief Releases one copied field-rule array.
 *
 * @param this Route context.
 * @param fields Rules.
 * @param count Rule count.
 *
 * @return No return value.
 *
 * @note Releases values referenced by the argument array. The descriptor array
 *       itself may be stack-owned and is released by the dispatcher.
 */
static inline void pkgtool_http_message_route_release_fields(
    const struct pkgtool_http_message_route *this,
    const struct pkgtool_http_field_rule *fields, size_t count) {
    size_t index;
    (void)this;
    if (fields == NULL)
        return;
    for (index = 0U; index < count; ++index) {
        free((void *)fields[index].name);
        free((void *)fields[index].data_type);
        free((void *)fields[index].request_source);
    }
    free((void *)fields);
}

/**
 * @brief Releases all route-owned memory.
 *
 * @param this Route; NULL is accepted.
 *
 * @return 0 success; -1 invalid input.
 */
static inline int pkgtool_http_message_route_release(
    struct pkgtool_http_message_route *this) {
    if (this == NULL)
        return -1;
    if (this->regex_initialized) {
        regfree(&this->path_regex);
        this->regex_initialized = false;
    }
    free(this->method);
    free(this->path);
    pkgtool_http_message_route_release_fields(
        this, this->request_fields, this->request_field_count);
    pkgtool_http_message_route_release_fields(
        this, this->response_fields, this->response_field_count);
    memset(this, 0, sizeof(*this));
    return 0;
}

/**
 * @brief Releases all framework-owned input argument storage.
 *
 * @param this Registered route.
 * @param arguments Arguments.
 * @param argument_count Total flattened argument count.
 * @param file_pool Owning server pool for framework-created file arguments.
 *
 * @return No return value.
 */
static inline void pkgtool_http_message_route_arguments_free(
    const struct pkgtool_http_message_route *this,
    struct pkgtool_http_argument *arguments, size_t argument_count,
    struct http_file_pool *file_pool) {
    size_t index;
    if (this == NULL || arguments == NULL)
        return;
    for (index = 0U; index < argument_count; ++index) {
        const struct pkgtool_http_field_rule *rule =
            &this->request_fields[index % this->request_field_count];
        struct pkgtool_http_message_type_info type;
        if (pkgtool_http_message_type_info_parse(
                &type, pkgtool_http_field_rule_get_data_type(rule)) != 0)
            continue;
        if (type.kind == PKGTOOL_HTTP_MESSAGE_TYPE_FILE) {
            if (file_pool != NULL &&
                pkgtool_http_argument_get_data(&arguments[index]) != 0U)
                (void)http_file_pool_release_file(
                    file_pool,
                    (struct http_file *)(uintptr_t)
                        pkgtool_http_argument_get_data(&arguments[index]));
        } else if (type.kind == PKGTOOL_HTTP_MESSAGE_TYPE_COOKIE) {
            if (pkgtool_http_argument_get_data(&arguments[index]) != 0U) {
                struct http_cookie *cookie =
                    (struct http_cookie *)(uintptr_t)
                        pkgtool_http_argument_get_data(&arguments[index]);
                (void)http_cookie_release(cookie);
                free(cookie);
            }
        } else if ((type.is_array ||
                    type.kind == PKGTOOL_HTTP_MESSAGE_TYPE_STRING) &&
                   pkgtool_http_argument_get_data(&arguments[index]) != 0U) {
            free((void *)(uintptr_t)
                     pkgtool_http_argument_get_data(&arguments[index]));
        }
    }
}

/**
 * @brief Extracts one response-file pointer from a returned structure.
 *
 * @param this Registered route.
 * @param structure Returned response structure.
 * @param response_count Handler response count.
 * @param file Output borrowed file pointer; NULL when no file field exists.
 * @return 0 on success; -1 for an invalid file response shape.
 */
static inline int pkgtool_http_message_route_get_response_file(
    const struct pkgtool_http_message_route *this, const void *structure,
    int response_count, struct http_file **file) {
    size_t index;
    if (this == NULL || structure == NULL || file == NULL)
        return -1;
    *file = NULL;
    for (index = 0U; index < this->response_field_count; ++index) {
        const struct pkgtool_http_field_rule *rule =
            &this->response_fields[index];
        struct pkgtool_http_message_type_info type;
        if (pkgtool_http_message_type_info_parse(
                &type, pkgtool_http_field_rule_get_data_type(rule)) != 0)
            return -1;
        if (type.kind != PKGTOOL_HTTP_MESSAGE_TYPE_FILE)
            continue;
        if (response_count != 1)
            return -1;
        memcpy(
            file, (const char *)structure +
                      pkgtool_http_field_rule_get_offset(rule),
            sizeof(*file));
        return *file == NULL ? -1 : 0;
    }
    return 0;
}

/**
 * @brief Tests whether a response file aliases one request file argument.
 *
 * @param this Registered route.
 * @param arguments Flattened request arguments.
 * @param argument_count Argument count.
 * @param file Response file candidate.
 * @return Non-zero when the pointer aliases a request-owned file.
 */
static inline int pkgtool_http_message_route_arguments_contain_file(
    const struct pkgtool_http_message_route *this,
    const struct pkgtool_http_argument *arguments, size_t argument_count,
    const struct http_file *file) {
    size_t index;
    if (this == NULL || arguments == NULL || file == NULL ||
        this->request_field_count == 0U)
        return 0;
    for (index = 0U; index < argument_count; ++index) {
        const struct pkgtool_http_field_rule *rule =
            &this->request_fields[index % this->request_field_count];
        struct pkgtool_http_message_type_info type;
        if (pkgtool_http_message_type_info_parse(
                &type, pkgtool_http_field_rule_get_data_type(rule)) == 0 &&
            ((type.kind == PKGTOOL_HTTP_MESSAGE_TYPE_FILE &&
              (const struct http_file *)(uintptr_t)
                  pkgtool_http_argument_get_data(&arguments[index]) == file) ||
             (type.kind == PKGTOOL_HTTP_MESSAGE_TYPE_PART &&
              ((struct http_part *)(uintptr_t)
                   pkgtool_http_argument_get_data(&arguments[index])) !=
                  NULL &&
              http_part_get_content(
                  (struct http_part *)(uintptr_t)
                      pkgtool_http_argument_get_data(&arguments[index])) ==
                  file)))
            return 1;
    }
    return 0;
}

/**
 * @brief Tests whether a route requests one raw file body field.
 *
 * @param this Registered route.
 * @return Non-zero when exactly one request file field exists.
 */
static inline int pkgtool_http_message_route_has_request_file(
    const struct pkgtool_http_message_route *this) {
    size_t index;
    if (this == NULL)
        return 0;
    for (index = 0U; index < this->request_field_count; ++index) {
        struct pkgtool_http_message_type_info type;
        if (pkgtool_http_message_type_info_parse(
                &type, pkgtool_http_field_rule_get_data_type(
                           &this->request_fields[index])) == 0 &&
            (type.kind == PKGTOOL_HTTP_MESSAGE_TYPE_FILE ||
             type.kind == PKGTOOL_HTTP_MESSAGE_TYPE_PART))
            return 1;
    }
    return 0;
}

/**
 * @brief Appends one registered response field as JSON.
 *
 * @param this Route.
 * @param output JSON output.
 * @param rule Response rule.
 * @param structure Returned structure.
 *
 * @return 0 success; -1 invalid type/allocation failure.
 */
static inline int pkgtool_http_message_route_serialize_field(
    const struct pkgtool_http_message_route *this,
    struct pkgtool_http_message_response_output *output,
    const struct pkgtool_http_field_rule *rule, const void *structure) {
    struct pkgtool_http_message_type_info type;
    const char *field = (const char *)structure + pkgtool_http_field_rule_get_offset(rule);
    size_t index;
    (void)this;
    if (pkgtool_http_message_type_info_parse(&type, pkgtool_http_field_rule_get_data_type(rule)) != 0)
        return -1;
    if (type.kind == PKGTOOL_HTTP_MESSAGE_TYPE_STRING) {
        char *pointer;
        memcpy(&pointer, field, sizeof(pointer));
        return pkgtool_http_message_response_output_serialize_string(
            output, pointer, pkgtool_http_field_rule_get_length(rule));
    }
    if (type.kind == PKGTOOL_HTTP_MESSAGE_TYPE_CHAR && type.is_array)
        return pkgtool_http_message_response_output_serialize_string(
            output, field, pkgtool_http_field_rule_get_length(rule));
    if (!type.is_array)
        return pkgtool_http_message_response_output_serialize_scalar(
            output, &type, field);
    if (pkgtool_http_message_response_output_char(output, '[') != 0)
        return -1;
    for (index = 0U; index < pkgtool_http_field_rule_get_length(rule); ++index) {
        if ((index != 0U &&
             pkgtool_http_message_response_output_char(output, ',') != 0) ||
            pkgtool_http_message_response_output_serialize_scalar(
                output, &type, field + index * type.size) != 0)
            return -1;
    }
    return pkgtool_http_message_response_output_char(output, ']');
}

/**
 * @brief Serializes one returned structure as a JSON object.
 *
 * @param this Route.
 * @param output JSON output.
 * @param structure Returned structure.
 *
 * @return 0 success; -1 invalid field/allocation failure.
 */
static inline int pkgtool_http_message_route_serialize_structure(
    const struct pkgtool_http_message_route *this,
    struct pkgtool_http_message_response_output *output,
    const void *structure) {
    size_t index;
    size_t serialized_count = 0U;
    if (pkgtool_http_message_response_output_char(output, '{') != 0)
        return -1;
    for (index = 0U; index < this->response_field_count; ++index) {
        const struct pkgtool_http_field_rule *rule =
            &this->response_fields[index];
        struct pkgtool_http_message_type_info type;
        if (pkgtool_http_message_type_info_parse(
                &type, pkgtool_http_field_rule_get_data_type(rule)) != 0)
            return -1;
        if (type.kind == PKGTOOL_HTTP_MESSAGE_TYPE_COOKIE ||
            type.kind == PKGTOOL_HTTP_MESSAGE_TYPE_HEADER ||
            type.kind == PKGTOOL_HTTP_MESSAGE_TYPE_TRAILER)
            continue;
        if ((serialized_count != 0U &&
             pkgtool_http_message_response_output_char(output, ',') != 0) ||
            pkgtool_http_message_response_output_char(output, '"') != 0 ||
            pkgtool_http_message_response_output_json_escape(
                output, pkgtool_http_field_rule_get_name(rule)) != 0 ||
            pkgtool_http_message_response_output_append(
                output, "\":", 2U) != 0 ||
            pkgtool_http_message_route_serialize_field(
                this, output, rule, structure) != 0)
            return -1;
        ++serialized_count;
    }
    return pkgtool_http_message_response_output_char(output, '}');
}

/**
 * @brief Serializes response header and cookie metadata.
 *
 * @param this Registered route.
 * @param structure Returned response structure.
 * @param output Header output builder.
 * @param trailers Non-zero to serialize trailer fields instead of headers.
 * @return 0 on success; -1 for invalid cookie object/value or allocation error.
 */
static inline int pkgtool_http_message_route_serialize_metadata(
    const struct pkgtool_http_message_route *this, const void *structure,
    struct pkgtool_http_message_response_output *output, int trailers) {
    size_t field_index;
    if (this == NULL || structure == NULL || output == NULL)
        return -1;
    for (field_index = 0U;
         field_index < this->response_field_count; ++field_index) {
        const struct pkgtool_http_field_rule *rule =
            &this->response_fields[field_index];
        struct pkgtool_http_message_type_info type;
        if (pkgtool_http_message_type_info_parse(
                &type, pkgtool_http_field_rule_get_data_type(rule)) != 0)
            return -1;
        if ((!trailers &&
             type.kind == PKGTOOL_HTTP_MESSAGE_TYPE_HEADER) ||
            (trailers &&
             type.kind == PKGTOOL_HTTP_MESSAGE_TYPE_TRAILER)) {
            struct http_header *headers;
            size_t header_count;
            size_t header_index;
            memcpy(
                &headers,
                (const char *)structure +
                    pkgtool_http_field_rule_get_offset(rule),
                sizeof(headers));
            if (headers == NULL)
                continue;
            header_count = http_header_count(headers);
            for (header_index = 0U; header_index < header_count;
                 ++header_index) {
                const char *name;
                const char *value;
                size_t name_length;
                size_t value_length;
                if (http_header_get_at(
                        headers, header_index, &name, &name_length,
                        &value, &value_length) != 0 ||
                    !http_header_name_valid(headers, name, name_length) ||
                    !http_header_value_valid(headers, value, value_length) ||
                    pkgtool_http_message_response_output_append(
                        output, name, name_length) != 0 ||
                    pkgtool_http_message_response_output_append(
                        output, ": ", 2U) != 0 ||
                    pkgtool_http_message_response_output_append(
                        output, value, value_length) != 0 ||
                    pkgtool_http_message_response_output_append(
                        output, "\r\n", 2U) != 0)
                    return -1;
            }
            continue;
        }
        if (!trailers) {
            struct http_cookie *cookie;
        size_t pair_count;
        size_t pair_index;
        if (type.kind != PKGTOOL_HTTP_MESSAGE_TYPE_COOKIE)
            continue;
        memcpy(
            &cookie,
            (const char *)structure +
                pkgtool_http_field_rule_get_offset(rule),
            sizeof(cookie));
        if (cookie == NULL)
            continue;
        pair_count = http_cookie_count(cookie);
        for (pair_index = 0U; pair_index < pair_count; ++pair_index) {
            const char *key;
            const char *value;
            size_t key_length;
            size_t value_length;
            if (http_cookie_get_at(
                    cookie, pair_index, &key, &key_length,
                    &value, &value_length) != 0 ||
                !http_cookie_key_valid(cookie, key, key_length) ||
                !http_cookie_value_valid(cookie, value, value_length) ||
                pkgtool_http_message_response_output_append(
                    output, "Set-Cookie: ", 12U) != 0 ||
                pkgtool_http_message_response_output_append(
                    output, key, key_length) != 0 ||
                pkgtool_http_message_response_output_char(output, '=') != 0 ||
                pkgtool_http_message_response_output_append(
                    output, value, value_length) != 0 ||
                pkgtool_http_message_response_output_append(
                    output, "\r\n", 2U) != 0)
                return -1;
        }
        }
    }
    return 0;
}

#endif
