/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file pkgtool_http_message_route_registry.h
 * @brief Defines the owner of all schema-bearing HTTP routes.
 */
#ifndef PKGTOOL_HTTP_MESSAGE_ROUTE_REGISTRY_H
#define PKGTOOL_HTTP_MESSAGE_ROUTE_REGISTRY_H

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "pkgtool_http_message_request.h"
#include "pkgtool_http_message_route.h"
#include "pkgtool_http_message_response_output.h"
#include "../../server/config/pkgtool_http_server_config.h"

/**
 * @brief Owns the route list and its count.
 */
struct pkgtool_http_message_route_registry {
    struct pkgtool_http_message_route *head;
    size_t count;
    struct pkgtool_http_message_route **exact_slots;
    uint64_t *exact_hashes;
    size_t exact_capacity;
    size_t exact_count;
    uint64_t next_registration_sequence;
};

static inline int pkgtool_http_message_route_registry_register_owned(
    struct pkgtool_http_message_route_registry *this,
    const struct pkgtool_http_registration *registration, const void *owner);
static inline char *pkgtool_http_message_route_registry_copy_text(
    struct pkgtool_http_message_route_registry *this,
    const char *source, size_t length);
static inline void pkgtool_http_message_route_registry_release_fields(
    struct pkgtool_http_message_route_registry *this,
    const struct pkgtool_http_field_rule *fields, size_t count);
static inline int pkgtool_http_message_route_registry_import_fields(
    struct pkgtool_http_message_route_registry *this,
    const struct pkgtool_http_field_rule *source, size_t count,
    struct pkgtool_http_field_rule **output);

/**
 * @brief Reads the first route.
 *
 * @param this Registry; must not be NULL.
 *
 * @return First route or NULL.
 */
static inline struct pkgtool_http_message_route *
pkgtool_http_message_route_registry_get_head(
    struct pkgtool_http_message_route_registry *this) {
    return this->head;
}

/**
 * @brief Sets the first route.
 *
 * @param this Registry; must not be NULL.
 * @param head First route or NULL.
 *
 * @return Always returns 0.
 */
static inline int pkgtool_http_message_route_registry_set_head(
    struct pkgtool_http_message_route_registry *this,
    struct pkgtool_http_message_route *head) {
    this->head = head;
    return 0;
}

/**
 * @brief Reads the route count.
 *
 * @param this Registry; must not be NULL.
 *
 * @return Route count.
 */
static inline size_t pkgtool_http_message_route_registry_get_count(
    struct pkgtool_http_message_route_registry *this) {
    return this->count;
}

/**
 * @brief Sets the route count.
 *
 * @param this Registry; must not be NULL.
 * @param count Route count.
 *
 * @return Always returns 0.
 */
static inline int pkgtool_http_message_route_registry_set_count(
    struct pkgtool_http_message_route_registry *this, size_t count) {
    this->count = count;
    return 0;
}

/**
 * @brief Initializes an empty route registry.
 *
 * @param this Registry; must not be NULL.
 *
 * @return 0 success; -1 invalid input.
 */
static inline int pkgtool_http_message_route_registry_init(
    struct pkgtool_http_message_route_registry *this) {
    if (this == NULL)
        return -1;
    this->head = NULL;
    this->count = 0U;
    this->exact_slots = NULL;
    this->exact_hashes = NULL;
    this->exact_capacity = 0U;
    this->exact_count = 0U;
    this->next_registration_sequence = 1U;
    return 0;
}

/**
 * @brief Resolves AUTO or validates one explicit route path mode.
 *
 * @param this Registry.
 * @param requested Requested path mode.
 * @param path Borrowed path or regex text.
 * @param resolved Output resolved mode.
 * @return 0 on success; -1 for malformed input.
 */
static inline int pkgtool_http_message_route_registry_resolve_path_mode(
    struct pkgtool_http_message_route_registry *this,
    enum pkgtool_http_path_mode requested, const char *path,
    enum pkgtool_http_path_mode *resolved) {
    struct http_path_parameter parameters;
    size_t cursor;
    int wildcard = 0;
    if (this == NULL || path == NULL || path[0] == '\0' ||
        resolved == NULL || requested < PKGTOOL_HTTP_PATH_AUTO ||
        requested > PKGTOOL_HTTP_PATH_REGEX)
        return -1;
    (void)http_path_parameter_init(&parameters);
    if (requested == PKGTOOL_HTTP_PATH_REGEX) {
        regex_t expression;
        int status = regcomp(&expression, path, REG_EXTENDED);
        if (status != 0)
            return -1;
        if (expression.re_nsub > CONFIG_PKGTOOL_HTTP_SERVER_ROUTE_CAPTURE_LIMIT - 1U) {
            regfree(&expression);
            return -1;
        }
        regfree(&expression);
        *resolved = PKGTOOL_HTTP_PATH_REGEX;
        return 0;
    }
    if (path[0] != '/' ||
        http_path_parameter_pattern_validate(
            &parameters, path, NULL) != 0)
        return -1;
    cursor = 0U;
    while (path[cursor] != '\0') {
        size_t start;
        size_t end;
        int shape;
        while (path[cursor] == '/')
            ++cursor;
        start = cursor;
        while (path[cursor] != '\0' && path[cursor] != '/')
            ++cursor;
        end = cursor;
        if (end == start)
            continue;
        shape = http_path_parameter_segment_shape(
            &parameters, path + start, end - start, NULL, NULL);
        if (shape < 0)
            return -1;
        if (shape == HTTP_PATH_SEGMENT_CAPTURE &&
            (end - start == 1U || memchr(path + start, ':', end - start) != NULL))
            wildcard = 1;
        if (shape == HTTP_PATH_SEGMENT_REST)
            wildcard = 1;
    }
    if (requested == PKGTOOL_HTTP_PATH_AUTO)
        requested = wildcard ? PKGTOOL_HTTP_PATH_WILDCARD :
            strchr(path, '{') != NULL
                ? PKGTOOL_HTTP_PATH_TEMPLATE : PKGTOOL_HTTP_PATH_EXACT;
    if (requested == PKGTOOL_HTTP_PATH_EXACT &&
        (wildcard || strchr(path, '{') != NULL ||
         strchr(path, '}') != NULL))
        return -1;
    if (requested == PKGTOOL_HTTP_PATH_TEMPLATE && wildcard)
        return -1;
    *resolved = requested;
    return 0;
}

/**
 * @brief Reports whether one route uses exact matching.
 *
 * @param this Registry; the helper keeps object receiver binding.
 * @param route Route.
 * @return Non-zero for exact mode.
 */
static inline int pkgtool_http_message_route_registry_path_is_exact(
    struct pkgtool_http_message_route_registry *this,
    const struct pkgtool_http_message_route *route) {
    (void)this;
    return route != NULL &&
        pkgtool_http_message_route_get_path_mode(route) ==
            PKGTOOL_HTTP_PATH_EXACT;
}

/**
 * @brief Hashes owner, method and exact path for open-address lookup.
 *
 * @param this Registry; the helper is stateless but keeps object receiver binding.
 * @param owner Route owner pointer.
 * @param method Method text.
 * @param path Exact route path.
 * @return Stable 64-bit hash.
 */
static inline uint64_t pkgtool_http_message_route_registry_exact_hash(
    struct pkgtool_http_message_route_registry *this, const void *owner,
    const char *method, const char *path) {
    const unsigned char *bytes;
    uint64_t hash = UINT64_C(1469598103934665603);
    uintptr_t owner_value = (uintptr_t)owner;
    size_t index;
    (void)this;
    for (index = 0U; index < sizeof(owner_value); ++index) {
        hash ^= (unsigned char)(owner_value >> (index * 8U));
        hash *= UINT64_C(1099511628211);
    }
    for (bytes = (const unsigned char *)method;
         bytes != NULL && *bytes != '\0'; ++bytes) {
        hash ^= *bytes;
        hash *= UINT64_C(1099511628211);
    }
    hash ^= 0xffU;
    hash *= UINT64_C(1099511628211);
    for (bytes = (const unsigned char *)path;
         bytes != NULL && *bytes != '\0'; ++bytes) {
        hash ^= *bytes;
        hash *= UINT64_C(1099511628211);
    }
    return hash;
}

/**
 * @brief Inserts one precomputed exact route into an existing hash table.
 *
 * @param this Registry; the helper is stateless but keeps object receiver binding.
 * @param slots Slot array.
 * @param hashes Parallel hash array.
 * @param capacity Power-of-two capacity.
 * @param hash Precomputed route hash.
 * @param route Exact route.
 */
static inline void pkgtool_http_message_route_registry_exact_insert_raw(
    struct pkgtool_http_message_route_registry *this,
    struct pkgtool_http_message_route **slots, uint64_t *hashes,
    size_t capacity, uint64_t hash,
    struct pkgtool_http_message_route *route) {
    size_t index = (size_t)hash & (capacity - 1U);
    (void)this;
    while (slots[index] != NULL)
        index = (index + 1U) & (capacity - 1U);
    slots[index] = route;
    hashes[index] = hash;
}

/**
 * @brief Grows and rehashes the exact route table when necessary.
 *
 * @param this Registry.
 * @param required Required exact-entry count.
 * @return 0 on success; -1 for overflow/allocation failure.
 */
static inline int pkgtool_http_message_route_registry_exact_reserve(
    struct pkgtool_http_message_route_registry *this, size_t required) {
    struct pkgtool_http_message_route **slots;
    uint64_t *hashes;
    size_t capacity;
    size_t index;
    if (this == NULL)
        return -1;
    if (this->exact_capacity != 0U &&
        required <= this->exact_capacity - this->exact_capacity / 4U)
        return 0;
    capacity = this->exact_capacity == 0U ? 16U : this->exact_capacity;
    while (required > capacity - capacity / 4U) {
        if (capacity > SIZE_MAX / 2U)
            return -1;
        capacity *= 2U;
    }
    slots = (struct pkgtool_http_message_route **)calloc(
        capacity, sizeof(*slots));
    hashes = (uint64_t *)calloc(capacity, sizeof(*hashes));
    if (slots == NULL || hashes == NULL) {
        free(hashes);
        free(slots);
        return -1;
    }
    for (index = 0U; index < this->exact_capacity; ++index) {
        struct pkgtool_http_message_route *route = this->exact_slots[index];
        if (route != NULL)
            pkgtool_http_message_route_registry_exact_insert_raw(
                this, slots, hashes, capacity, this->exact_hashes[index],
                route);
    }
    free(this->exact_hashes);
    free(this->exact_slots);
    this->exact_slots = slots;
    this->exact_hashes = hashes;
    this->exact_capacity = capacity;
    return 0;
}

/**
 * @brief Finds one exact route by owner, method and path.
 *
 * @param this Registry.
 * @param owner Route owner.
 * @param method Method text.
 * @param path Request path.
 * @return Matching exact route or NULL.
 */
static inline struct pkgtool_http_message_route *
pkgtool_http_message_route_registry_find_exact(
    struct pkgtool_http_message_route_registry *this, const void *owner,
    const char *method, const char *path) {
    uint64_t hash;
    size_t index;
    if (this == NULL || this->exact_capacity == 0U ||
        method == NULL || path == NULL)
        return NULL;
    hash = pkgtool_http_message_route_registry_exact_hash(
        this, owner, method, path);
    index = (size_t)hash & (this->exact_capacity - 1U);
    while (this->exact_slots[index] != NULL) {
        struct pkgtool_http_message_route *route =
            this->exact_slots[index];
        if (this->exact_hashes[index] == hash &&
            pkgtool_http_message_route_get_owner(route) == owner &&
            strcmp(pkgtool_http_message_route_get_method(route), method) == 0 &&
            strcmp(pkgtool_http_message_route_get_path(route), path) == 0)
            return route;
        index = (index + 1U) & (this->exact_capacity - 1U);
    }
    return NULL;
}

/**
 * @brief Removes one exact route and repairs its collision cluster.
 *
 * @param this Registry.
 * @param route Route being removed.
 * @return 0 when removed; -1 when invalid or absent.
 */
static inline int pkgtool_http_message_route_registry_exact_remove(
    struct pkgtool_http_message_route_registry *this,
    struct pkgtool_http_message_route *route) {
    uint64_t hash;
    size_t index;
    if (this == NULL || route == NULL || this->exact_capacity == 0U ||
        !pkgtool_http_message_route_registry_path_is_exact(
            this, route))
        return -1;
    hash = pkgtool_http_message_route_registry_exact_hash(
        this, pkgtool_http_message_route_get_owner(route),
        pkgtool_http_message_route_get_method(route),
        pkgtool_http_message_route_get_path(route));
    index = (size_t)hash & (this->exact_capacity - 1U);
    while (this->exact_slots[index] != NULL &&
           this->exact_slots[index] != route)
        index = (index + 1U) & (this->exact_capacity - 1U);
    if (this->exact_slots[index] == NULL)
        return -1;
    this->exact_slots[index] = NULL;
    this->exact_hashes[index] = 0U;
    if (this->exact_count > 0U)
        this->exact_count -= 1U;
    index = (index + 1U) & (this->exact_capacity - 1U);
    while (this->exact_slots[index] != NULL) {
        struct pkgtool_http_message_route *moved = this->exact_slots[index];
        uint64_t moved_hash = this->exact_hashes[index];
        this->exact_slots[index] = NULL;
        this->exact_hashes[index] = 0U;
        pkgtool_http_message_route_registry_exact_insert_raw(
            this, this->exact_slots, this->exact_hashes,
            this->exact_capacity, moved_hash, moved);
        index = (index + 1U) & (this->exact_capacity - 1U);
    }
    return 0;
}

/**
 * @brief Releases all routes owned by the registry.
 *
 * @param this Registry; NULL is accepted.
 *
 * @return 0 success; -1 if a route cannot be released.
 */
static inline int pkgtool_http_message_route_registry_release(
    struct pkgtool_http_message_route_registry *this);

/**
 * @brief Matches the most specific route for one method/path.
 *
 * @param this Registry.
 * @param owner Route owner.
 * @param method Request method.
 * @param path Request path.
 * @param parameters Output captured parameters; caller releases.
 * @return Matched route, or NULL.
 */
static inline struct pkgtool_http_message_route *
pkgtool_http_message_route_registry_match(
    struct pkgtool_http_message_route_registry *this, const void *owner,
    const char *method, const char *path,
    struct http_path_parameter *parameters) {
    struct pkgtool_http_message_route *route;
    struct pkgtool_http_message_route *best = NULL;
    struct http_path_parameter best_parameters;
    size_t best_literals = 0U;
    size_t best_specificity = 0U;
    int best_rank = 0;
    uint64_t best_sequence = UINT64_MAX;
    if (this == NULL || method == NULL || path == NULL ||
        parameters == NULL)
        return NULL;
    (void)http_path_parameter_init(parameters);
    {
        struct pkgtool_http_message_route *exact =
            pkgtool_http_message_route_registry_find_exact(
                this, owner, method, path);
        if (exact != NULL)
            return exact;
    }
    (void)http_path_parameter_init(&best_parameters);
    for (route = this->head; route != NULL;
         route = pkgtool_http_message_route_get_next(route)) {
        struct http_path_parameter candidate;
        size_t literals = 0U;
        size_t specificity = 0U;
        int rank;
        uint64_t sequence;
        int matched;
        if (pkgtool_http_message_route_get_owner(route) != owner ||
            strcmp(pkgtool_http_message_route_get_method(route), method) != 0 ||
            pkgtool_http_message_route_registry_path_is_exact(
                this, route))
            continue;
        (void)http_path_parameter_init(&candidate);
        matched = pkgtool_http_message_route_match(
            route, path, &candidate, &literals, &specificity);
        if (matched < 0) {
            (void)http_path_parameter_release(&best_parameters);
            (void)http_path_parameter_release(&candidate);
            return NULL;
        }
        rank = pkgtool_http_message_route_get_path_mode(route) ==
                PKGTOOL_HTTP_PATH_TEMPLATE ? 3 :
            pkgtool_http_message_route_get_path_mode(route) ==
                PKGTOOL_HTTP_PATH_WILDCARD ? 2 : 1;
        if (rank == 2 &&
            strstr(
                pkgtool_http_message_route_get_path(route), "**") == NULL)
            specificity = 1U;
        sequence = pkgtool_http_message_route_get_registration_sequence(
            route);
        if (matched == 1 &&
            (best == NULL || rank > best_rank ||
             (rank == best_rank &&
              (specificity > best_specificity ||
               (specificity == best_specificity &&
                (literals > best_literals ||
                 (literals == best_literals &&
                  sequence < best_sequence))))))) {
            (void)http_path_parameter_release(&best_parameters);
            best_parameters = candidate;
            best = route;
            best_literals = literals;
            best_specificity = specificity;
            best_rank = rank;
            best_sequence = sequence;
        } else {
            (void)http_path_parameter_release(&candidate);
        }
    }
    if (best != NULL) {
        *parameters = best_parameters;
    } else {
        (void)http_path_parameter_release(&best_parameters);
    }
    return best;
}

/**
 * @brief Tests whether an exact method/path route accepts a file body.
 *
 * @param this Registry.
 * @param owner Route owner.
 * @param method Request method.
 * @param path Request path.
 * @return 1 when the matched route has one http_file request field.
 */
static inline int pkgtool_http_message_route_registry_uses_request_file(
    struct pkgtool_http_message_route_registry *this, const void *owner,
    const char *method, const char *path) {
    struct pkgtool_http_message_route *route;
    struct http_path_parameter parameters;
    if (this == NULL || method == NULL || path == NULL)
        return 0;
    route = pkgtool_http_message_route_registry_match(
        this, owner, method, path, &parameters);
    if (route == NULL)
        return 0;
    (void)http_path_parameter_release(&parameters);
    return pkgtool_http_message_route_has_request_file(route);
}


/* METHODS:registry */

/**
 * @brief Validates one rule array and checks duplicate names.
 *
 * @param rules Rules.
 * @param count Rule count.
 * @param response Non-zero for response rules.
 * @param struct_size Response structure size.
 *
 * @return Returns 0 on success; -1 when invalid.
 */
static inline int pkgtool_http_message_route_registry_rules_validate(
    struct pkgtool_http_message_route_registry *this,
    const struct pkgtool_http_field_rule *rules, size_t count, int response,
    size_t struct_size) {
    size_t index;
    size_t previous;
    size_t file_count = 0U;
    size_t file_index = 0U;
    size_t cookie_count = 0U;
    size_t header_count = 0U;
    size_t trailer_count = 0U;
    size_t file_conflict_count = 0U;
    (void)this;
    for (index = 0U; index < count; ++index) {
        struct pkgtool_http_message_type_info type;
        if ((response
                 ? pkgtool_http_field_rule_validate_response(
                       &rules[index], struct_size)
                 : pkgtool_http_field_rule_validate_request(&rules[index]))
            != 0)
            return -1;
        if (pkgtool_http_message_type_info_parse(
                &type, pkgtool_http_field_rule_get_data_type(
                           &rules[index])) != 0)
            return -1;
        if (!response &&
            type.kind == PKGTOOL_HTTP_MESSAGE_TYPE_TRAILER)
            return -1;
        if (type.kind == PKGTOOL_HTTP_MESSAGE_TYPE_FILE) {
            ++file_count;
            file_index = index;
        } else if (type.kind == PKGTOOL_HTTP_MESSAGE_TYPE_COOKIE) {
            ++cookie_count;
        } else if (type.kind == PKGTOOL_HTTP_MESSAGE_TYPE_HEADER) {
            ++header_count;
        } else if (type.kind == PKGTOOL_HTTP_MESSAGE_TYPE_TRAILER) {
            ++trailer_count;
        }
        if (response && type.kind != PKGTOOL_HTTP_MESSAGE_TYPE_FILE &&
            type.kind != PKGTOOL_HTTP_MESSAGE_TYPE_COOKIE &&
            type.kind != PKGTOOL_HTTP_MESSAGE_TYPE_HEADER &&
            type.kind != PKGTOOL_HTTP_MESSAGE_TYPE_TRAILER)
            ++file_conflict_count;
        for (previous = 0U; previous < index; ++previous) {
            if (strcmp(pkgtool_http_field_rule_get_name(&rules[index]),
                       pkgtool_http_field_rule_get_name(&rules[previous])) == 0)
                return -1;
        }
    }
    if (response && file_count > 1U)
        return -1;
    if (response && file_count != 0U && file_conflict_count != 0U)
        return -1;
    if (cookie_count > 1U)
        return -1;
    if (header_count > 1U)
        return -1;
    if (trailer_count > 1U)
        return -1;
    if (!response && file_count != 0U) {
        if (file_count != 1U)
            return -1;
        for (index = 0U; index < count; ++index) {
            const char *source;
            if (index == file_index)
                continue;
            source = pkgtool_http_field_rule_get_request_source(
                &rules[index]);
            if (!pkgtool_http_field_rule_token_equal(
                    &rules[index], source, strlen(source), "GET", 3U) &&
                !pkgtool_http_field_rule_token_equal(
                    &rules[index], source, strlen(source), "QUERY", 5U) &&
                !pkgtool_http_field_rule_token_equal(
                    &rules[index], source, strlen(source), "HEADER", 6U))
                if (!pkgtool_http_field_rule_token_equal(
                        &rules[index], source, strlen(source),
                        "COOKIE", 6U))
                    return -1;
        }
    }
    return 0;
}

/**
 * @brief Tests whether one method is accepted for route registration.
 *
 * @param method Method text.
 *
 * @return Returns 1 when accepted; otherwise 0.
 */
static inline int pkgtool_http_message_route_registry_method_valid(
    struct pkgtool_http_message_route_registry *this, const char *method) {
    (void)this;
    return method != NULL &&
        (strcmp(method, "GET") == 0 || strcmp(method, "HEAD") == 0 ||
         strcmp(method, "POST") == 0 || strcmp(method, "PUT") == 0 ||
         strcmp(method, "PATCH") == 0 || strcmp(method, "DELETE") == 0 ||
         strcmp(method, "OPTIONS") == 0);
}

/**
 * @brief Registers one schema-bearing HTTP route.
 *
 * @param registration Route description.
 *
 * @return Returns 0 on success; -1 for invalid or duplicate registration.
 */
static inline int pkgtool_http_message_route_registry_register(
    struct pkgtool_http_message_route_registry *this,
    const struct pkgtool_http_registration *registration) {
    return pkgtool_http_message_route_registry_register_owned(
        this, registration, NULL);
}

/**
 * @brief Registers one route under an owner namespace.
 *
 * @param registration Route description.
 * @param owner Opaque owner.
 *
 * @return Returns 0 on success; -1 on failure.
 */
static inline int pkgtool_http_message_route_registry_register_owned(
    struct pkgtool_http_message_route_registry *this,
    const struct pkgtool_http_registration *registration, const void *owner) {
    struct pkgtool_http_message_route *route;
    struct pkgtool_http_message_route *cursor;
    struct pkgtool_http_field_rule *request_fields = NULL;
    struct pkgtool_http_field_rule *response_fields = NULL;
    struct http_path_parameter path_shape;
    enum pkgtool_http_path_mode path_mode;
    size_t request_count;
    size_t response_count;
    if (this == NULL || registration == NULL ||
        pkgtool_http_registration_get_abi_version(registration) !=
            PKGTOOL_HTTP_REGISTRATION_ABI_VERSION ||
        pkgtool_http_registration_get_reserved(registration) != 0U ||
        pkgtool_http_registration_get_flags(registration) != 0U ||
        pkgtool_http_registration_get_reserved2(registration) != 0U ||
        !pkgtool_http_message_route_registry_method_valid(
            this, pkgtool_http_registration_get_method(registration)) ||
        pkgtool_http_registration_get_path(registration) == NULL ||
        pkgtool_http_registration_get_handler(registration) == NULL || pkgtool_http_registration_get_end_handler(registration) == NULL ||
        pkgtool_http_field_rule_count(
            pkgtool_http_registration_get_request_fields(registration), &request_count) != 0 ||
        pkgtool_http_field_rule_count(
            pkgtool_http_registration_get_response_fields(registration), &response_count) != 0 ||
        pkgtool_http_message_route_registry_rules_validate(
            this, pkgtool_http_registration_get_request_fields(registration), request_count, 0U,
            pkgtool_http_registration_get_response_struct_size(registration)) != 0 ||
        pkgtool_http_message_route_registry_rules_validate(
            this, pkgtool_http_registration_get_response_fields(registration), response_count, 1,
            pkgtool_http_registration_get_response_struct_size(registration)) != 0)
        return -1;
    (void)http_path_parameter_init(&path_shape);
    if (pkgtool_http_message_route_registry_resolve_path_mode(
            this, pkgtool_http_registration_get_path_mode(registration),
            pkgtool_http_registration_get_path(registration),
            &path_mode) != 0)
        return -1;
    if (path_mode != PKGTOOL_HTTP_PATH_REGEX &&
        http_path_parameter_pattern_validate(
            &path_shape, pkgtool_http_registration_get_path(registration),
            NULL) != 0)
        return -1;
    if (path_mode == PKGTOOL_HTTP_PATH_EXACT) {
        if (pkgtool_http_message_route_registry_find_exact(
                this, owner, pkgtool_http_registration_get_method(registration),
                pkgtool_http_registration_get_path(registration)) != NULL ||
            pkgtool_http_message_route_registry_exact_reserve(
                this, this->exact_count + 1U) != 0)
            return -1;
    } else {
        for (cursor = this->head; cursor != NULL;
             cursor = pkgtool_http_message_route_get_next(cursor)) {
            if (pkgtool_http_message_route_get_owner(cursor) == owner &&
                pkgtool_http_message_route_get_path_mode(cursor) == path_mode &&
                strcmp(pkgtool_http_message_route_get_method(cursor), pkgtool_http_registration_get_method(registration)) == 0 &&
                ((path_mode == PKGTOOL_HTTP_PATH_REGEX &&
                  strcmp(
                      pkgtool_http_message_route_get_path(cursor),
                      pkgtool_http_registration_get_path(registration)) == 0) ||
                 (path_mode != PKGTOOL_HTTP_PATH_REGEX &&
                  http_path_parameter_pattern_equal(
                      &path_shape,
                      pkgtool_http_message_route_get_path(cursor),
                      pkgtool_http_registration_get_path(registration)) == 1)))
                return -1;
        }
    }
    route = (struct pkgtool_http_message_route *)calloc(1U, sizeof(*route));
    if (route == NULL || pkgtool_http_message_route_init(route) != 0) {
        free(route);
        return -1;
    }
    (void)pkgtool_http_message_route_set_method(
        route, pkgtool_http_message_route_registry_copy_text(
            this, pkgtool_http_registration_get_method(registration),
            strlen(pkgtool_http_registration_get_method(registration))));
    (void)pkgtool_http_message_route_set_path(
        route, pkgtool_http_message_route_registry_copy_text(
            this, pkgtool_http_registration_get_path(registration),
            strlen(pkgtool_http_registration_get_path(registration))));
    if (pkgtool_http_message_route_get_method(route) == NULL ||
        pkgtool_http_message_route_get_path(route) == NULL ||
        pkgtool_http_message_route_registry_import_fields(
            this, pkgtool_http_registration_get_request_fields(registration),
            request_count, &request_fields) != 0 ||
        pkgtool_http_message_route_registry_import_fields(
            this, pkgtool_http_registration_get_response_fields(registration),
            response_count, &response_fields) != 0) {
        pkgtool_http_message_route_registry_release_fields(
            this, request_fields, request_count);
        pkgtool_http_message_route_registry_release_fields(
            this, response_fields, response_count);
        (void)pkgtool_http_message_route_release(route);
        free(route);
        return -1;
    }
    (void)pkgtool_http_message_route_set_request_fields(
        route, request_fields);
    (void)pkgtool_http_message_route_set_response_fields(
        route, response_fields);
    (void)pkgtool_http_message_route_set_request_field_count(
        route, request_count);
    (void)pkgtool_http_message_route_set_response_field_count(
        route, response_count);
    (void)pkgtool_http_message_route_set_response_struct_size(
        route, pkgtool_http_registration_get_response_struct_size(
            registration));
    (void)pkgtool_http_message_route_set_path_mode(route, path_mode);
    (void)pkgtool_http_message_route_set_request_timeout_ms(
        route, pkgtool_http_registration_get_request_timeout_ms(
            registration));
    (void)pkgtool_http_message_route_set_request_body_limit(
        route, pkgtool_http_registration_get_request_body_limit(
            registration));
    (void)pkgtool_http_message_route_set_registration_sequence(
        route, this->next_registration_sequence);
    (void)pkgtool_http_message_route_set_owner(route, owner);
    (void)pkgtool_http_message_route_set_handler(
        route, pkgtool_http_registration_get_handler(registration));
    (void)pkgtool_http_message_route_set_end_handler(
        route, pkgtool_http_registration_get_end_handler(registration));
    if (path_mode == PKGTOOL_HTTP_PATH_REGEX &&
        pkgtool_http_message_route_compile_regex(
            route, pkgtool_http_message_route_get_path(route)) != 0) {
        pkgtool_http_message_route_registry_release_fields(
            this, request_fields, request_count);
        pkgtool_http_message_route_registry_release_fields(
            this, response_fields, response_count);
        (void)pkgtool_http_message_route_release(route);
        free(route);
        return -1;
    }
    if (this->next_registration_sequence != UINT64_MAX)
        ++this->next_registration_sequence;
    if (path_mode == PKGTOOL_HTTP_PATH_EXACT) {
        uint64_t hash = pkgtool_http_message_route_registry_exact_hash(
            this, owner, pkgtool_http_message_route_get_method(route),
            pkgtool_http_message_route_get_path(route));
        pkgtool_http_message_route_registry_exact_insert_raw(
            this, this->exact_slots, this->exact_hashes,
            this->exact_capacity, hash, route);
        this->exact_count += 1U;
    }
    (void)pkgtool_http_message_route_set_next(route, this->head);
    this->head = route;
    ++this->count;
    return 0;
}

/**
 * @brief Removes one exact method/path route.
 *
 * @param method HTTP method.
 * @param path Exact request path.
 *
 * @return Returns 1 when removed; 0 when absent; -1 on invalid input.
 */
static inline int pkgtool_http_message_route_registry_unregister_scoped(
    struct pkgtool_http_message_route_registry *this,
    const char *method, const char *path, const void *owner) {
    struct pkgtool_http_message_route *route;
    struct pkgtool_http_message_route *previous = NULL;
    if (this == NULL || method == NULL || path == NULL)
        return -1;
    for (route = this->head; route != NULL;
         route = pkgtool_http_message_route_get_next(route)) {
        if (pkgtool_http_message_route_get_owner(route) == owner &&
            strcmp(pkgtool_http_message_route_get_method(route), method) == 0 &&
            strcmp(pkgtool_http_message_route_get_path(route), path) == 0)
            break;
        previous = route;
    }
    if (route == NULL)
        return 0;
    if (pkgtool_http_message_route_registry_path_is_exact(
            this, route) &&
        pkgtool_http_message_route_registry_exact_remove(
            this, route) != 0)
        return -1;
    if (previous == NULL)
        this->head = pkgtool_http_message_route_get_next(route);
    else
        (void)pkgtool_http_message_route_set_next(
            previous, pkgtool_http_message_route_get_next(route));
    (void)pkgtool_http_message_route_release(route);
    free(route);
    if (this->count > 0U)
        --this->count;
    return 1;
}

/**
 * @brief Removes one route from the global namespace.
 *
 * @param method HTTP method.
 * @param path Exact path.
 *
 * @return Returns 1 when removed; 0 when absent; -1 on invalid input.
 */
static inline int pkgtool_http_message_route_registry_unregister(
    struct pkgtool_http_message_route_registry *this,
    const char *method, const char *path) {
    return pkgtool_http_message_route_registry_unregister_scoped(
        this, method, path, NULL);
}

/**
 * @brief Removes every route registered under one owner.
 *
 * @param owner Owner pointer.
 *
 * @return Removed route count.
 */
static inline int pkgtool_http_message_route_registry_unregister_owner(
    struct pkgtool_http_message_route_registry *this, const void *owner) {
    struct pkgtool_http_message_route *route;
    struct pkgtool_http_message_route *previous = NULL;
    int removed = 0;
    route = this->head;
    while (route != NULL) {
        struct pkgtool_http_message_route *next = pkgtool_http_message_route_get_next(route);
        if (pkgtool_http_message_route_get_owner(route) == owner) {
            if (pkgtool_http_message_route_registry_path_is_exact(
                    this, route) &&
                pkgtool_http_message_route_registry_exact_remove(
                    this, route) != 0)
                return -1;
            if (previous == NULL)
                this->head = next;
            else
                (void)pkgtool_http_message_route_set_next(previous, next);
            (void)pkgtool_http_message_route_release(route);
            free(route);
            if (this->count > 0U)
                --this->count;
            ++removed;
        } else {
            previous = route;
        }
        route = next;
    }
    return removed;
}

/**
 * @brief Returns the registered route count.
 *
 * @return Registered route count.
 */
static inline size_t pkgtool_http_message_route_registry_count(
    struct pkgtool_http_message_route_registry *this) {
    return this == NULL ? 0U : this->count;
}

/**
 * @brief Counts routes registered under one owner.
 *
 * @param this Registry.
 * @param owner Route owner.
 * @return Matching route count.
 */
static inline size_t pkgtool_http_message_route_registry_count_owned(
    struct pkgtool_http_message_route_registry *this,
    const void *owner) {
    struct pkgtool_http_message_route *route;
    size_t count = 0U;
    if (this == NULL)
        return 0U;
    for (route = this->head; route != NULL;
         route = pkgtool_http_message_route_get_next(route)) {
        if (pkgtool_http_message_route_get_owner(route) == owner)
            ++count;
    }
    return count;
}

/**
 * @brief Releases every route owned by the registry.
 *
 * @param this Registry; NULL is accepted.
 *
 * @return 0 success; -1 invalid input.
 */
static inline int pkgtool_http_message_route_registry_release(
    struct pkgtool_http_message_route_registry *this) {
    struct pkgtool_http_message_route *route;
    if (this == NULL)
        return -1;
    route = this->head;
    while (route != NULL) {
        struct pkgtool_http_message_route *next =
            pkgtool_http_message_route_get_next(route);
        (void)pkgtool_http_message_route_release(route);
        free(route);
        route = next;
    }
    this->head = NULL;
    this->count = 0U;
    free(this->exact_hashes);
    free(this->exact_slots);
    this->exact_hashes = NULL;
    this->exact_slots = NULL;
    this->exact_capacity = 0U;
    this->exact_count = 0U;
    this->next_registration_sequence = 1U;
    return 0;
}

/**
 * @brief Dispatches one parsed request through a registered handler.
 *
 * @param request Parsed request.
 * @param output Response body buffer.
 * @param capacity Buffer capacity including NUL.
 * @param output_length Serialized byte count.
 * @param content_type Optional Content-Type.
 * @param response_status Optional handler-selected HTTP status.
 * @param response_file Optional transferred file response.
 * @param deferred_response Optional handler response deferred until send end.
 * @param deferred_end_handler Optional deferred response destructor.
 * @param response_headers Optional transferred HTTP header text.
 * @param response_headers_length Optional header byte count.
 * @param response_trailers Optional transferred trailer text.
 * @param response_trailers_length Optional trailer byte count.
 * @param owned_body Optional transferred serialized body buffer.
 * @param owned_body_length Optional transferred body byte count.
 * @param owner Route owner namespace.
 *
 * @return Returns 0 on success or a documented negative route error.
 */
static inline int pkgtool_http_message_route_registry_dispatch_file_owned(
    struct pkgtool_http_message_route_registry *this,
    struct pkgtool_http_message_request *request, char *output,
    size_t capacity, size_t *output_length, const char **content_type,
    int *response_status, struct http_file **response_file,
    void **deferred_response,
    pkgtool_http_end_handler *deferred_end_handler,
    char **response_headers, size_t *response_headers_length,
    char **response_trailers, size_t *response_trailers_length,
    char **owned_body, size_t *owned_body_length,
    const void *owner) {
    struct pkgtool_http_message_route *route;
    struct pkgtool_http_argument *arguments = NULL;
    struct pkgtool_http_argument stack_arguments[32];
    struct pkgtool_http_message_response_output serialized = {NULL, 0U, 0U};
    struct pkgtool_http_message_response_output cookies = {NULL, 0U, 0U};
    struct pkgtool_http_message_response_output trailers = {NULL, 0U, 0U};
    void *response = NULL;
    int response_count = -1;
    int end_status = 0;
    int handler_status;
    size_t field_count;
    size_t record_count;
    int record_array;
    size_t argument_count;
    size_t record_index;
    struct pkgtool_http_status status;
    int status_initialized = 0;
    size_t index;
    size_t response_struct_size;
    size_t response_field_count;
    struct http_file *file_pointer = NULL;
    struct http_file_pool *file_pool = NULL;
    struct http_path_parameter path_parameters;
    int path_parameters_initialized = 0;
    int result = 0;
    int arguments_heap_owned = 0;
    if (content_type != NULL)
        *content_type = "application/json";
    if (response_status != NULL)
        *response_status = 200;
    if (output_length != NULL)
        *output_length = 0U;
    if (response_file != NULL)
        *response_file = NULL;
    if (deferred_response != NULL)
        *deferred_response = NULL;
    if (deferred_end_handler != NULL)
        *deferred_end_handler = NULL;
    if (response_headers != NULL)
        *response_headers = NULL;
    if (response_headers_length != NULL)
        *response_headers_length = 0U;
    if (response_trailers != NULL)
        *response_trailers = NULL;
    if (response_trailers_length != NULL)
        *response_trailers_length = 0U;
    if (owned_body != NULL)
        *owned_body = NULL;
    if (owned_body_length != NULL)
        *owned_body_length = 0U;
    if (request == NULL || (output == NULL && owned_body == NULL) ||
        capacity == 0U ||
        output_length == NULL ||
        (pkgtool_http_message_get_state(
             pkgtool_http_message_request_get_message(request)) !=
             PKGTOOL_HTTP_MESSAGE_COMPLETE &&
         pkgtool_http_message_request_get_prebound_file(request) == NULL))
        return -1;
    file_pool = pkgtool_http_message_request_get_file_pool(request);
    route = pkgtool_http_message_route_registry_match(
        this, owner,
        pkgtool_http_message_get_method(
            pkgtool_http_message_request_get_message(request)),
        pkgtool_http_message_get_path(
            pkgtool_http_message_request_get_message(request)),
        &path_parameters);
    path_parameters_initialized = 1;
    if (route == NULL) {
        (void)http_path_parameter_release(&path_parameters);
        return -2;
    }
    (void)pkgtool_http_message_request_set_path_parameters(
        request, &path_parameters);
    field_count = pkgtool_http_message_route_get_request_field_count(route);
    if (pkgtool_http_message_request_get_record_count(
            request, &record_count, &record_array) != 0 ||
        (field_count != 0U && record_count > SIZE_MAX / field_count) ||
        (record_array &&
         pkgtool_http_message_route_has_request_file(route)))
        return -3;
    argument_count = field_count * record_count;
    if (argument_count > (size_t)INT_MAX)
        return -3;
    if (argument_count != 0U) {
        if (argument_count <=
            sizeof(stack_arguments) / sizeof(stack_arguments[0])) {
            arguments = stack_arguments;
            memset(arguments, 0, sizeof(stack_arguments));
        } else {
            arguments = (struct pkgtool_http_argument *)calloc(
                argument_count, sizeof(*arguments));
            if (arguments == NULL)
                return -3;
            arguments_heap_owned = 1;
        }
    }
    for (record_index = 0U; record_index < record_count; ++record_index) {
        if (field_count != 0U &&
            pkgtool_http_message_request_bind_record(
                request, record_index, record_count,
                record_array,
                pkgtool_http_message_route_get_request_fields(route),
                field_count,
                &arguments[record_index * field_count]) != 0) {
            result = -3;
            goto cleanup;
        }
    }
    if (pkgtool_http_status_init(&status) != 0 ||
        pkgtool_http_status_set_request_control(
            &status,
            pkgtool_http_message_request_get_request_control(request)) != 0 ||
        pkgtool_http_status_set_file_factory(
            &status, file_pool,
            http_file_pool_request_file_auto) != 0) {
        result = -3;
        goto cleanup;
    }
    status_initialized = 1;
    response = pkgtool_http_message_route_get_handler(route)(
        (int)argument_count,
        argument_count == 0U ? NULL : arguments,
        &response_count, &status);
    handler_status = pkgtool_http_status_get_code(&status);
    if (response_status != NULL)
        *response_status = handler_status;
    (void)pkgtool_http_status_release(&status);
    status_initialized = 0;
    if (handler_status < 100 || handler_status > 599) {
        result = -4;
        goto cleanup_response;
    }
    if (response_count < 0) {
        result = -4;
        goto cleanup_response;
    }
    if (response_count == 0) {
        if (response != NULL) {
            result = -4;
            goto cleanup_response;
        }
        if (pkgtool_http_message_response_output_append(
                &serialized, "[]", 2U) != 0) {
            result = -5;
            goto cleanup;
        }
    } else {
        if (response == NULL) {
            result = -4;
            goto cleanup;
        }
        if (pkgtool_http_message_route_serialize_metadata(
                route, response, &cookies, 0) != 0 ||
            pkgtool_http_message_route_serialize_metadata(
                route, response, &trailers, 1) != 0) {
            result = -5;
            goto cleanup_response;
        }
        if (pkgtool_http_message_route_get_response_file(
                route, response, response_count, &file_pointer) != 0) {
            result = -4;
            goto cleanup_response;
        }
        if (file_pointer != NULL) {
            if (pkgtool_http_message_route_arguments_contain_file(
                    route, arguments, argument_count, file_pointer) ||
                response_file == NULL ||
                deferred_response == NULL ||
                deferred_end_handler == NULL) {
                result = -4;
                goto cleanup_response;
            }
            *response_file = file_pointer;
            *deferred_response = response;
            *deferred_end_handler =
                pkgtool_http_message_route_get_end_handler(route);
            response = NULL;
            if (content_type != NULL)
                *content_type = "application/octet-stream";
            if (response_headers != NULL &&
                response_headers_length != NULL &&
                cookies.data != NULL) {
                *response_headers = cookies.data;
                *response_headers_length = cookies.length;
                cookies.data = NULL;
                cookies.length = 0U;
                cookies.capacity = 0U;
            }
            if (response_trailers != NULL &&
                response_trailers_length != NULL &&
                trailers.data != NULL) {
                *response_trailers = trailers.data;
                *response_trailers_length = trailers.length;
                trailers.data = NULL;
                trailers.length = 0U;
                trailers.capacity = 0U;
            }
            goto cleanup;
        }
        response_struct_size =
            pkgtool_http_message_route_get_response_struct_size(route);
        response_field_count =
            pkgtool_http_message_route_get_response_field_count(route);
        if (response_count > 1 && response_field_count != 0U &&
            (response_struct_size == 0U ||
             (size_t)response_count >
                 SIZE_MAX / response_struct_size)) {
            result = -5;
            goto cleanup_response;
        }
        if (response_count > 1 &&
            pkgtool_http_message_response_output_char(&serialized, '[') != 0) {
            result = -5;
            goto cleanup_response;
        }
        for (index = 0U; index < (size_t)response_count; ++index) {
            const void *record = response;
            if (index != 0U && response_field_count != 0U)
                record = (const char *)response +
                    index * response_struct_size;
            if ((response_count > 1 && index != 0U &&
                 pkgtool_http_message_response_output_char(
                     &serialized, ',') != 0) ||
                pkgtool_http_message_route_serialize_structure(
                    route, &serialized, record) != 0) {
                result = -5;
                goto cleanup_response;
            }
        }
        if (response_count > 1 &&
            pkgtool_http_message_response_output_char(&serialized, ']') != 0) {
            result = -5;
            goto cleanup_response;
        }
    }
    if (pkgtool_http_message_response_output_get_length(&serialized) >= capacity) {
        result = -6;
        goto cleanup_response;
    }
    *output_length = pkgtool_http_message_response_output_get_length(&serialized);
    if (owned_body != NULL) {
        *owned_body = pkgtool_http_message_response_output_get_data(&serialized);
        if (owned_body_length != NULL)
            *owned_body_length = *output_length;
        serialized.data = NULL;
        serialized.length = 0U;
        serialized.capacity = 0U;
    } else {
        memcpy(
            output, pkgtool_http_message_response_output_get_data(&serialized),
            pkgtool_http_message_response_output_get_length(&serialized) + 1U);
    }
    if (response_headers != NULL && response_headers_length != NULL &&
        cookies.data != NULL) {
        *response_headers = cookies.data;
        *response_headers_length = cookies.length;
        cookies.data = NULL;
        cookies.length = 0U;
        cookies.capacity = 0U;
    }
    if (response_trailers != NULL && response_trailers_length != NULL &&
        trailers.data != NULL) {
        *response_trailers = trailers.data;
        *response_trailers_length = trailers.length;
        trailers.data = NULL;
        trailers.length = 0U;
        trailers.capacity = 0U;
    }
    goto cleanup_response;
cleanup_response:
    if (response != NULL) {
        end_status = pkgtool_http_message_route_get_end_handler(route)(response);
        response = NULL;
        if (end_status != 0 && result == 0)
            result = -7;
    }
cleanup:
    if (arguments != NULL)
        pkgtool_http_message_route_arguments_free(
            route, arguments, argument_count, file_pool);
    if (arguments_heap_owned)
        free(arguments);
    if (path_parameters_initialized) {
        (void)pkgtool_http_message_request_set_path_parameters(
            request, NULL);
        (void)http_path_parameter_release(&path_parameters);
    }
    if (status_initialized)
        (void)pkgtool_http_status_release(&status);
    free(pkgtool_http_message_response_output_get_data(&serialized));
    free(pkgtool_http_message_response_output_get_data(&cookies));
    free(pkgtool_http_message_response_output_get_data(&trailers));
    return result;
}

/**
 * @brief Dispatches one request without transferring a response file.
 *
 * @param this Registry.
 * @param request Parsed request.
 * @param output Response body buffer.
 * @param capacity Buffer capacity.
 * @param output_length Serialized byte count.
 * @param content_type Content type.
 * @param response_status Handler status.
 * @param owner Route owner.
 * @return Route status.
 */
static inline int pkgtool_http_message_route_registry_dispatch_owned(
    struct pkgtool_http_message_route_registry *this,
    struct pkgtool_http_message_request *request, char *output,
    size_t capacity, size_t *output_length, const char **content_type,
    int *response_status, const void *owner) {
    return pkgtool_http_message_route_registry_dispatch_file_owned(
        this, request, output, capacity, output_length, content_type,
        response_status, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL,
        NULL, owner);
}

/**
 * @brief Dispatches one request through the global route namespace.
 *
 * @param request Parsed request.
 * @param output Response body buffer.
 * @param capacity Buffer capacity.
 * @param output_length Serialized byte count.
 * @param content_type Optional Content-Type.
 * @param response_status Optional handler-selected HTTP status.
 *
 * @return Route status.
 */
static inline int pkgtool_http_message_route_registry_dispatch(
    struct pkgtool_http_message_route_registry *this,
    struct pkgtool_http_message_request *request, char *output,
    size_t capacity, size_t *output_length, const char **content_type,
    int *response_status) {
    return pkgtool_http_message_route_registry_dispatch_owned(
        this, request, output, capacity, output_length, content_type,
        response_status, NULL);
}

/**
 * @brief Duplicates one bounded text value for registry-owned route state.
 *
 * @param this Registry context.
 * @param source Source text.
 * @param length Byte count.
 *
 * @return Owned NUL-terminated copy or NULL.
 */
static inline char *pkgtool_http_message_route_registry_copy_text(
    struct pkgtool_http_message_route_registry *this,
    const char *source, size_t length) {
    char *copy;
    (void)this;
    if (source == NULL || length == SIZE_MAX)
        return NULL;
    copy = (char *)malloc(length + 1U);
    if (copy == NULL)
        return NULL;
    memcpy(copy, source, length);
    copy[length] = '\0';
    return copy;
}

/**
 * @brief Releases one registry-owned field-rule array.
 *
 * @param this Registry context.
 * @param fields Rules.
 * @param count Rule count.
 *
 * @return No return value.
 */
static inline void pkgtool_http_message_route_registry_release_fields(
    struct pkgtool_http_message_route_registry *this,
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
 * @brief Deep-copies one field-rule array into registry-owned storage.
 *
 * @param this Registry context.
 * @param source Source rules.
 * @param count Rule count excluding the terminator.
 * @param output Copied rules.
 *
 * @return 0 success; -1 allocation or validation failure.
 */
static inline int pkgtool_http_message_route_registry_import_fields(
    struct pkgtool_http_message_route_registry *this,
    const struct pkgtool_http_field_rule *source, size_t count,
    struct pkgtool_http_field_rule **output) {
    struct pkgtool_http_field_rule *copy;
    size_t index;
    if (this == NULL || output == NULL)
        return -1;
    *output = NULL;
    if (count == 0U)
        return 0;
    if (source == NULL)
        return -1;
    copy = (struct pkgtool_http_field_rule *)calloc(
        count, sizeof(*copy));
    if (copy == NULL)
        return -1;
    for (index = 0U; index < count; ++index) {
        copy[index].name = pkgtool_http_message_route_registry_copy_text(
            this, source[index].name, strlen(source[index].name));
        copy[index].data_type =
            pkgtool_http_message_route_registry_copy_text(
                this, source[index].data_type,
                strlen(source[index].data_type));
        if (source[index].request_source != NULL) {
            copy[index].request_source =
                pkgtool_http_message_route_registry_copy_text(
                    this, source[index].request_source,
                    strlen(source[index].request_source));
        }
        copy[index].offset = source[index].offset;
        copy[index].length = source[index].length;
        copy[index].flags = source[index].flags;
        if (copy[index].name == NULL || copy[index].data_type == NULL ||
            (source[index].request_source != NULL &&
             copy[index].request_source == NULL)) {
            pkgtool_http_message_route_registry_release_fields(
                this, copy, count);
            return -1;
        }
    }
    *output = copy;
    return 0;
}

#endif
