/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http_cors.h
 * @brief Defines one reusable CORS policy provider.
 */
#ifndef HTTP_CORS_H
#define HTTP_CORS_H

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "http_header.h"

/**
 * @brief Caller-owned CORS policy injected into one HTTP server.
 */
struct http_cors {
    char *allow_origin;
    char *allow_methods;
    char *allow_headers;
    char *expose_headers;
    uint32_t max_age_seconds;
    int allow_credentials;
    int enabled;
};

/**
 * @brief Copies one optional policy string.
 *
 * @param this CORS policy.
 * @param target Target string slot.
 * @param value Replacement string; NULL clears.
 * @return 0 on success; -1 on allocation failure.
 */
static inline int http_cors_set_string(
    struct http_cors *this, char **target, const char *value) {
    char *copy = NULL;
    if (this == NULL || target == NULL)
        return -1;
    if (value == NULL) {
        free(*target);
        *target = NULL;
        return 0;
    }
    if (strchr(value, '\r') != NULL || strchr(value, '\n') != NULL)
        return -1;
    copy = (char *)malloc(strlen(value) + 1U);
    if (copy == NULL)
        return -1;
    memcpy(copy, value, strlen(value) + 1U);
    free(*target);
    *target = copy;
    return 0;
}

/**
 * @brief Initializes a disabled CORS policy.
 *
 * @param this Caller-owned policy.
 * @return 0 on success; -1 for NULL input.
 */
static inline int http_cors_init(struct http_cors *this) {
    if (this == NULL)
        return -1;
    memset(this, 0, sizeof(*this));
    return 0;
}

/**
 * @brief Releases all policy strings.
 *
 * @param this CORS policy.
 * @return 0 on success; -1 for NULL input.
 */
static inline int http_cors_release(struct http_cors *this) {
    if (this == NULL)
        return -1;
    free(this->allow_origin);
    free(this->allow_methods);
    free(this->allow_headers);
    free(this->expose_headers);
    memset(this, 0, sizeof(*this));
    return 0;
}

/** @brief Enables or disables the policy. @param this CORS. @param value Flag. @return 0/-1. */
static inline int http_cors_set_enabled(struct http_cors *this, int value) {
    if (this == NULL)
        return -1;
    this->enabled = value != 0;
    return 0;
}

/** @brief Sets allowed origin. @param this CORS. @param value Origin or '*'. @return 0/-1. */
static inline int http_cors_set_allow_origin(
    struct http_cors *this, const char *value) {
    return http_cors_set_string(this, this == NULL ? NULL : &this->allow_origin, value);
}

/** @brief Sets allowed methods. @param this CORS. @param value Method list. @return 0/-1. */
static inline int http_cors_set_allow_methods(
    struct http_cors *this, const char *value) {
    return http_cors_set_string(this, this == NULL ? NULL : &this->allow_methods, value);
}

/** @brief Sets allowed request headers. @param this CORS. @param value Header list. @return 0/-1. */
static inline int http_cors_set_allow_headers(
    struct http_cors *this, const char *value) {
    return http_cors_set_string(this, this == NULL ? NULL : &this->allow_headers, value);
}

/** @brief Sets exposed response headers. @param this CORS. @param value Header list. @return 0/-1. */
static inline int http_cors_set_expose_headers(
    struct http_cors *this, const char *value) {
    return http_cors_set_string(this, this == NULL ? NULL : &this->expose_headers, value);
}

/** @brief Sets preflight cache seconds. @param this CORS. @param value Seconds. @return 0/-1. */
static inline int http_cors_set_max_age(
    struct http_cors *this, uint32_t value) {
    if (this == NULL)
        return -1;
    this->max_age_seconds = value;
    return 0;
}

/** @brief Sets credentials permission. @param this CORS. @param value Flag. @return 0/-1. */
static inline int http_cors_set_allow_credentials(
    struct http_cors *this, int value) {
    if (this == NULL)
        return -1;
    this->allow_credentials = value != 0;
    return 0;
}

/**
 * @brief Applies this policy as an injected CORS callback.
 *
 * @param context `struct http_cors *`.
 * @param origin Request Origin.
 * @param request_method Requested method for preflight.
 * @param preflight Non-zero for OPTIONS preflight.
 * @param headers Output response-header collection.
 * @return 1 when applied, 0 when origin is not allowed, -1 on failure.
 */
static inline int http_cors_callback(
    void *context, const char *origin, const char *request_method,
    int preflight, struct http_header *headers) {
    struct http_cors *this = (struct http_cors *)context;
    const char *allowed_origin;
    char max_age[32];
    (void)request_method;
    if (this == NULL || origin == NULL || headers == NULL)
        return -1;
    if (!this->enabled)
        return 0;
    allowed_origin = this->allow_origin == NULL ? "*" : this->allow_origin;
    if (strcmp(allowed_origin, "*") != 0 &&
        strcmp(allowed_origin, origin) != 0)
        return 0;
    if (this->allow_credentials && strcmp(allowed_origin, "*") == 0)
        allowed_origin = origin;
    if (http_header_set(headers, "Access-Control-Allow-Origin", allowed_origin) != 0)
        return -1;
    if (strcmp(allowed_origin, "*") != 0 &&
        http_header_set(headers, "Vary", "Origin") != 0)
        return -1;
    if (this->allow_credentials &&
        http_header_set(headers, "Access-Control-Allow-Credentials", "true") != 0)
        return -1;
    if (preflight) {
        const char *methods = this->allow_methods == NULL
            ? "GET, POST, PUT, PATCH, DELETE, OPTIONS" :
              this->allow_methods;
        if (http_header_set(headers, "Access-Control-Allow-Methods", methods) != 0)
            return -1;
        if (this->allow_headers != NULL &&
            http_header_set(
                headers, "Access-Control-Allow-Headers",
                this->allow_headers) != 0)
            return -1;
        if (this->max_age_seconds != 0U) {
            (void)snprintf(
                max_age, sizeof(max_age), "%u",
                (unsigned int)this->max_age_seconds);
            if (http_header_set(
                    headers, "Access-Control-Max-Age", max_age) != 0)
                return -1;
        }
    } else if (this->expose_headers != NULL &&
               http_header_set(
                   headers, "Access-Control-Expose-Headers",
                   this->expose_headers) != 0) {
        return -1;
    }
    return 1;
}

#endif
