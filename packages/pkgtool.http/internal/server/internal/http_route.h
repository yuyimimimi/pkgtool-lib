/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http_route.h
 * @brief Defines one request route registered directly under a server.
 * @note The required mapping fields are hook, relative path and HTTP method.
 */
#ifndef _HTTP_ROUTE_H_
#define _HTTP_ROUTE_H_

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "../config/pkgtool_http_server_config.h"

struct http_exchange;
enum http_route_method {
    HTTP_ROUTE_METHOD_GET = 0,
    HTTP_ROUTE_METHOD_HEAD,
    HTTP_ROUTE_METHOD_POST,
    HTTP_ROUTE_METHOD_PUT,
    HTTP_ROUTE_METHOD_PATCH,
    HTTP_ROUTE_METHOD_DELETE,
    HTTP_ROUTE_METHOD_OPTIONS
};

struct http_route {
    struct http_route *next;
    enum http_route_method method;
    char name[CONFIG_PKGTOOL_HTTP_SERVER_NAME_CAPACITY];
    char base_path[CONFIG_PKGTOOL_HTTP_SERVER_PATH_CAPACITY];
    char path[CONFIG_PKGTOOL_HTTP_SERVER_PATH_CAPACITY];
    char full_path[CONFIG_PKGTOOL_HTTP_SERVER_PATH_CAPACITY * 2U];
    char content_type[CONFIG_PKGTOOL_HTTP_SERVER_CONTENT_TYPE_CAPACITY];
    size_t base_path_length;
    size_t full_path_length;
    uint32_t timeout_ms;
    int priority;
    void (*hook)(void *context, struct http_exchange *exchange);
    void *hook_context;
};

static inline int http_route_refresh_full_path(
    struct http_route *this);

/**
 * @brief Stores one supported HTTP method name in a route.
 *
 * @param this Target route; must not be NULL.
 * @param text Null-terminated method name.
 *
 * @return Returns 0 on success; -1 for unsupported or invalid input.
 *
 * @note TRACE and CONNECT are intentionally excluded.
 */
static inline int http_route_set_method_name(struct http_route *this,
                                                  const char *text) {
    enum http_route_method method;
    if (this == NULL || text == NULL)
        return -1;
    if (strcmp(text, "GET") == 0) {
        method = HTTP_ROUTE_METHOD_GET;
    } else if (strcmp(text, "HEAD") == 0) {
        method = HTTP_ROUTE_METHOD_HEAD;
    } else if (strcmp(text, "POST") == 0) {
        method = HTTP_ROUTE_METHOD_POST;
    } else if (strcmp(text, "PUT") == 0) {
        method = HTTP_ROUTE_METHOD_PUT;
    } else if (strcmp(text, "PATCH") == 0) {
        method = HTTP_ROUTE_METHOD_PATCH;
    } else if (strcmp(text, "DELETE") == 0) {
        method = HTTP_ROUTE_METHOD_DELETE;
    } else if (strcmp(text, "OPTIONS") == 0) {
        method = HTTP_ROUTE_METHOD_OPTIONS;
    } else {
        return -1;
    }
    this->method = method;
    return 0;
}

/**
 * @brief Reads the next route.
 *
 * @param this Target route; must not be NULL.
 *
 * @return Returns the next mapping or NULL.
 *
 * @note Read-only accessor.
 */
static inline struct http_route *http_route_get_next(struct http_route *this) {
    return this->next;
}

/**
 * @brief Sets the next route.
 *
 * @param this Target route; must not be NULL.
 * @param next Next mapping or NULL.
 *
 * @return Always returns 0.
 *
 * @note Write-only field accessor.
 */
static inline int http_route_set_next(struct http_route *this,
                                           struct http_route *next) {
    this->next = next;
    return 0;
}

/**
 * @brief Reads the mapped HTTP method.
 *
 * @param this Target route; must not be NULL.
 *
 * @return Returns a supported method enum value.
 *
 * @note Read-only accessor.
 */
static inline enum http_route_method http_route_get_method(struct http_route *this) {
    return this->method;
}

/**
 * @brief Sets the mapped HTTP method.
 *
 * @param this Target route; must not be NULL.
 * @param method A supported method name.
 *
 * @return Always returns 0.
 *
 * @note Write-only field accessor.
 */
static inline int http_route_set_method(struct http_route *this,
                                             enum http_route_method method) {
    this->method = method;
    return 0;
}

/**
 * @brief Reads the optional route name.
 *
 * @param this Connection mapping; may be NULL.
 *
 * @return Returns a NUL-terminated name or an empty string.
 *
 * @note Read-only accessor.
 */
static inline const char *http_route_get_name(struct http_route *this) {
    return this == NULL ? "" : this->name;
}

/**
 * @brief Sets the optional route name.
 *
 * @param this Target route; must not be NULL.
 * @param name Name; NULL clears it.
 *
 * @return Returns 0 on success; -1 for oversized input.
 *
 * @note Names are rejected rather than truncated.
 */
static inline int http_route_set_name(struct http_route *this, const char *name) {
    size_t length;

    if (this == NULL)
        return -1;
    if (name == NULL) {
        this->name[0] = '\0';
        return 0;
    }
    length = strlen(name);
    if (length >= sizeof(this->name))
        return -1;
    memcpy(this->name, name, length + 1U);
    return 0;
}

/**
 * @brief Reads the logical service base path.
 *
 * @param this Target route; must not be NULL.
 *
 * @return Returns a path beginning with '/'.
 *
 * @note The base path is a routing attribute, not a separate object.
 */
static inline const char *http_route_get_base_path(struct http_route *this) {
    return this->base_path;
}

/**
 * @brief Sets the logical service base path.
 *
 * @param this Target route; must not be NULL.
 * @param base_path Absolute base path; NULL or empty selects "/".
 *
 * @return Returns 0 on success; -1 for invalid or oversized input.
 *
 * @note Trailing slashes except root are removed.
 */
static inline int http_route_set_base_path(struct http_route *this,
                                                const char *base_path) {
    const char *value = base_path == NULL || base_path[0] == '\0' ? "/" : base_path;
    size_t length;
    if (this == NULL || value[0] != '/' || strchr(value, '?') != NULL)
        return -1;
    length = strlen(value);
    if (length >= sizeof(this->base_path))
        return -1;
    while (length > 1U && value[length - 1U] == '/')
        --length;
    memcpy(this->base_path, value, length);
    this->base_path[length] = '\0';
    return http_route_refresh_full_path(this);
}

/**
 * @brief Reads the service-relative request path.
 *
 * @param this Target route; must not be NULL.
 *
 * @return Returns an absolute path within the service.
 *
 * @note Read-only accessor.
 */
static inline const char *http_route_get_path(struct http_route *this) {
    return this->path;
}

/**
 * @brief Sets the service-relative request path.
 *
 * @param this Target route; must not be NULL.
 * @param path Absolute path within the service.
 *
 * @return Returns 0 on success; -1 for invalid or oversized input.
 *
 * @note Query strings are not accepted in mapping paths.
 */
static inline int http_route_set_path(struct http_route *this, const char *path) {
    size_t length;

    if (this == NULL || path == NULL || path[0] != '/' || strchr(path, '?') != NULL) {
        return -1;
    }
    length = strlen(path);
    if (length >= sizeof(this->path))
        return -1;
    memcpy(this->path, path, length + 1U);
    return http_route_refresh_full_path(this);
}

/**
 * @brief Reads the optional default response content type.
 *
 * @param this Target route; must not be NULL.
 *
 * @return Returns a NUL-terminated content type.
 *
 * @note Read-only accessor.
 */
static inline const char *http_route_get_content_type(struct http_route *this) {
    return this->content_type;
}

/**
 * @brief Sets the optional default response content type.
 *
 * @param this Target route; must not be NULL.
 * @param content_type Content type; NULL selects text/plain.
 *
 * @return Returns 0 on success; -1 for oversized input.
 *
 * @note The response setter may override this value.
 */
static inline int http_route_set_content_type(struct http_route *this,
                                                   const char *content_type) {
    const char *value = content_type == NULL ? "text/plain; charset=utf-8" : content_type;
    size_t length = strlen(value);

    if (this == NULL || length >= sizeof(this->content_type))
        return -1;
    memcpy(this->content_type, value, length + 1U);
    return 0;
}

/**
 * @brief Reads the optional route-specific timeout.
 *
 * @param this Target route; must not be NULL.
 *
 * @return Returns milliseconds; 0 inherits from service/server.
 *
 * @note Read-only accessor.
 */
static inline uint32_t http_route_get_timeout_ms(struct http_route *this) {
    return this->timeout_ms;
}

/**
 * @brief Sets the optional route-specific timeout.
 *
 * @param this Target route; must not be NULL.
 * @param timeout_ms Timeout in milliseconds; 0 inherits.
 *
 * @return Always returns 0.
 *
 * @note The timeout is retained as mapping metadata.
 */
static inline int http_route_set_timeout_ms(struct http_route *this,
                                                 uint32_t timeout_ms) {
    this->timeout_ms = timeout_ms;
    return 0;
}

/**
 * @brief Reads the optional route priority.
 *
 * @param this Target route; must not be NULL.
 *
 * @return Returns the priority; larger values win equal-path conflicts.
 *
 * @note Read-only accessor.
 */
static inline int http_route_get_priority(struct http_route *this) {
    return this->priority;
}

/**
 * @brief Sets the optional route priority.
 *
 * @param this Target route; must not be NULL.
 * @param priority Route priority.
 *
 * @return Always returns 0.
 *
 * @note Write-only field accessor.
 */
static inline int http_route_set_priority(struct http_route *this, int priority) {
    this->priority = priority;
    return 0;
}

/**
 * @brief Reads the route hook.
 *
 * @param this Target route; must not be NULL.
 *
 * @return Returns the request hook.
 *
 * @note Read-only accessor.
 */
static inline void (*http_route_get_hook(struct http_route *this))(
    void *, struct http_exchange *) {
    return this->hook;
}

/**
 * @brief Sets the route hook.
 *
 * @param this Target route; must not be NULL.
 * @param hook Request hook; must not be NULL.
 *
 * @return Always returns 0.
 *
 * @note Write-only field accessor.
 */
static inline int http_route_set_hook(struct http_route *this,
                                           void (*hook)(void *, struct http_exchange *)) {
    this->hook = hook;
    return 0;
}

/**
 * @brief Reads the hook context.
 *
 * @param this Target route; must not be NULL.
 *
 * @return Returns the context pointer.
 *
 * @note Read-only accessor.
 */
static inline void *http_route_get_hook_context(struct http_route *this) {
    return this->hook_context;
}

/**
 * @brief Sets the hook context.
 *
 * @param this Target route; must not be NULL.
 * @param context Hook context or NULL.
 *
 * @return Always returns 0.
 *
 * @note Write-only field accessor.
 */
static inline int http_route_set_hook_context(struct http_route *this, void *context) {
    this->hook_context = context;
    return 0;
}

/**
 * @brief Rebuilds the cached full request path after a route field changes.
 *
 * @param this Mapping.
 * @return 0 on success; -1 for invalid or oversized input.
 */
static inline int http_route_refresh_full_path(
    struct http_route *this) {
    size_t base_length;
    size_t path_length;
    if (this == NULL)
        return -1;
    base_length = strlen(this->base_path);
    path_length = strlen(this->path);
    if (base_length == 1U && this->base_path[0] == '/') {
        if (path_length >= sizeof(this->full_path))
            return -1;
        memcpy(this->full_path, this->path, path_length + 1U);
        this->full_path_length = path_length;
    } else {
        if (base_length > sizeof(this->full_path) - 1U ||
            path_length > sizeof(this->full_path) - base_length - 1U)
            return -1;
        memcpy(this->full_path, this->base_path, base_length);
        memcpy(
            this->full_path + base_length,
            this->path, path_length + 1U);
        this->full_path_length = base_length + path_length;
    }
    this->base_path_length = base_length;
    return 0;
}

/**
 * @brief Reads the cached service base-path length.
 *
 * @param this Mapping.
 * @return Byte count, or zero for NULL input.
 */
static inline size_t http_route_get_base_path_length(
    const struct http_route *this) {
    return this == NULL ? 0U : this->base_path_length;
}

/**
 * @brief Reads the cached full route path.
 *
 * @param this Mapping.
 * @return Mapping-owned NUL-terminated path or an empty string.
 */
static inline const char *http_route_get_full_path(
    const struct http_route *this) {
    return this == NULL ? "" : this->full_path;
}

/**
 * @brief Builds the full request path for one mapping.
 *
 * @param this Mapping.
 * @param output Output buffer.
 * @param capacity Buffer capacity.
 *
 * @return 0 success; -1 for invalid or oversized input.
 *
 * @note The root base path leaves the route path unchanged.
 */
static inline int http_route_full_path(
    struct http_route *this, char *output, size_t capacity) {
    if (this == NULL || output == NULL || capacity == 0U)
        return -1;
    if (this->full_path_length >= capacity)
        return -1;
    memcpy(output, this->full_path, this->full_path_length + 1U);
    return 0;
}

/**
 * @brief Initializes one required request mapping.
 *
 * @param this Target route; must not be NULL.
 * @param method A supported method name.
 * @param path Service-relative path.
 * @param hook Required request hook.
 * @param context Optional hook context.
 *
 * @return Returns 0 on success; -1 for invalid input.
 *
 * @note Optional fields keep their zero/default values.
 */
static inline int http_route_init(struct http_route *this,
                                       const char *method, const char *path,
                                       void (*hook)(void *, struct http_exchange *),
                                       void *context) {
    if (this == NULL || hook == NULL)
        return -1;
    memset(this, 0, sizeof(*this));
    if (http_route_set_method_name(this, method) != 0 ||
        http_route_set_base_path(this, "/") != 0 ||
        http_route_set_path(this, path) != 0 ||
        http_route_set_content_type(this, "text/plain; charset=utf-8") != 0) {
        return -1;
    }
    (void)http_route_set_hook(this, hook);
    (void)http_route_set_hook_context(this, context);
    return 0;
}

/**
 * @brief Releases one route.
 *
 * @param this Target route; NULL is accepted.
 *
 * @return 0 success; -1 for invalid input.
 *
 * @note The mapping owns inline buffers only; the next node and hook context
 *       are borrowed and are not released here.
 */
static inline int http_route_release(struct http_route *this) {
    if (this == NULL)
        return -1;
    memset(this, 0, sizeof(*this));
    return 0;
}

#endif
