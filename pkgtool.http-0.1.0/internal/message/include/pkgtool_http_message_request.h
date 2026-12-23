/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file pkgtool_http_message_request.h
 * @brief Defines the caller-owned HTTP request parser and field-binding object.
 * @note The object is header-only; callers use operations rather than fields.
 */
#ifndef PKGTOOL_HTTP_MESSAGE_REQUEST_H
#define PKGTOOL_HTTP_MESSAGE_REQUEST_H

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "pkgtool_http_argument.h"
#include "../../../include/http_request_control.h"
#include "../../../include/http_multipart_form.h"
#include "pkgtool_http_message_field.h"
#include "pkgtool_http_message.h"
#include "pkgtool_http_message_type_info.h"
#include "pkgtool_http_registration.h"
#include "../../../include/http_cookie.h"
#include "../../../include/http_file_pool.h"
#include "../../server/internal/http_path_parameter.h"

#define PKGTOOL_HTTP_MESSAGE_REQUEST_SOURCE_QUERY 1
#define PKGTOOL_HTTP_MESSAGE_REQUEST_SOURCE_FORM 2
#define PKGTOOL_HTTP_MESSAGE_REQUEST_SOURCE_JSON 3
#define PKGTOOL_HTTP_MESSAGE_REQUEST_SOURCE_HEADER 4

/**
 * @brief One parsed HTTP request object.
 *
 * @note The caller owns the object body. The raw request bytes remain borrowed
 *       until the object is released.
 */
struct pkgtool_http_message_request {
    struct pkgtool_http_message message;
    struct http_file_pool *file_pool;
    struct http_file *prebound_file;
    struct http_path_parameter *path_parameters;
    struct http_request_control *request_control;
    struct http_multipart_form multipart;
    int multipart_initialized;
};

/**
 * @brief Reads the embedded parsed message.
 *
 * @param this Request; must not be NULL.
 *
 * @return Embedded message.
 */
static inline struct pkgtool_http_message *
pkgtool_http_message_request_get_message(
    struct pkgtool_http_message_request *this) {
    return &this->message;
}

/**
 * @brief Reads the embedded parsed message through a const request.
 *
 * @param this Request; must not be NULL.
 *
 * @return Const embedded message.
 */
static inline const struct pkgtool_http_message *
pkgtool_http_message_request_get_const_message(
    const struct pkgtool_http_message_request *this) {
    return &this->message;
}

/**
 * @brief Reads the optional server file-cache pool.
 *
 * @param this Request object.
 * @return Borrowed pool, or NULL.
 */
static inline struct http_file_pool *pkgtool_http_message_request_get_file_pool(
    struct pkgtool_http_message_request *this) {
    return this == NULL ? NULL : this->file_pool;
}

/**
 * @brief Sets the server file-cache pool used by http_file request fields.
 *
 * @param this Request object.
 * @param pool Borrowed initialized pool; may be NULL.
 * @return 0 on success; -1 for a NULL request.
 */
static inline int pkgtool_http_message_request_set_file_pool(
    struct pkgtool_http_message_request *this, struct http_file_pool *pool) {
    if (this == NULL)
        return -1;
    this->file_pool = pool;
    return 0;
}

/**
 * @brief Reads the optional fully received streaming upload file.
 *
 * @param this Request object.
 * @return Borrowed file, or NULL.
 */
static inline struct http_file *pkgtool_http_message_request_get_prebound_file(
    struct pkgtool_http_message_request *this) {
    return this == NULL ? NULL : this->prebound_file;
}

/**
 * @brief Attaches one fully received file for the next http_file binding.
 *
 * @param this Request object.
 * @param file Framework-owned file; may be NULL.
 * @return 0 on success; -1 for a NULL request.
 */
static inline int pkgtool_http_message_request_set_prebound_file(
    struct pkgtool_http_message_request *this, struct http_file *file) {
    if (this == NULL)
        return -1;
    this->prebound_file = file;
    return 0;
}

/**
 * @brief Transfers the prebound file out of the request.
 *
 * @param this Request object.
 * @return File, or NULL.
 */
static inline struct http_file *pkgtool_http_message_request_take_prebound_file(
    struct pkgtool_http_message_request *this) {
    struct http_file *file;
    if (this == NULL)
        return NULL;
    file = this->prebound_file;
    this->prebound_file = NULL;
    return file;
}

/**
 * @brief Reads the borrowed framework request control.
 *
 * @param this Request object.
 * @return Request control or NULL.
 */
static inline struct http_request_control *
pkgtool_http_message_request_get_request_control(
    struct pkgtool_http_message_request *this) {
    return this == NULL ? NULL : this->request_control;
}

/**
 * @brief Attaches the borrowed framework request control.
 *
 * @param this Request object.
 * @param control Request control or NULL.
 * @return 0 on success; -1 for NULL request.
 */
static inline int pkgtool_http_message_request_set_request_control(
    struct pkgtool_http_message_request *this,
    struct http_request_control *control) {
    if (this == NULL)
        return -1;
    this->request_control = control;
    return 0;
}

/**
 * @brief Reads the parsed multipart form.
 *
 * @param this Request object.
 * @return Form or NULL when not parsed.
 */
static inline struct http_multipart_form *
pkgtool_http_message_request_get_multipart(
    struct pkgtool_http_message_request *this) {
    return this == NULL || !this->multipart_initialized
        ? NULL : &this->multipart;
}

/** @brief Attaches borrowed captured path parameters. @param this Request. @param value Parameters. @return 0/-1. */
static inline int pkgtool_http_message_request_set_path_parameters(
    struct pkgtool_http_message_request *this,
    struct http_path_parameter *value) {
    if (this == NULL)
        return -1;
    this->path_parameters = value;
    return 0;
}

/** @brief Reads borrowed captured path parameters. @param this Request. @return Parameters. */
static inline struct http_path_parameter *
pkgtool_http_message_request_get_path_parameters(
    struct pkgtool_http_message_request *this) {
    return this == NULL ? NULL : this->path_parameters;
}

static inline int pkgtool_http_message_request_store_argument(
    struct pkgtool_http_message_request *this,
    const struct pkgtool_http_message_type_info *type, const void *value,
    struct pkgtool_http_argument *argument);

/**
 * @brief Initializes one caller-owned request object from bounded HTTP bytes.
 *
 * @param this Caller-owned request object.
 * @param source Request bytes; they must outlive the initialized object.
 * @param length Byte count.
 *
 * @return 0 when parsing ran; -1 for invalid arguments.
 *
 * @note HTTP syntax errors are reported by request_state.
 */
static inline int pkgtool_http_message_request_init(
    struct pkgtool_http_message_request *this, const char *source,
    size_t length);

/**
 * @brief Initializes one request from decoded HTTP/2 fields.
 *
 * @param this Request object.
 * @param method Request method from the :method pseudo-header.
 * @param target Path and query from the :path pseudo-header.
 * @param body Body bytes; borrowed until release.
 * @param body_length Body byte count.
 * @return 0 on success; -1 for invalid input.
 *
 * @note Headers are appended with pkgtool_http_message_request_append_header.
 *       Pseudo-header ordering and authority rules remain HTTP/2 adapter work.
 */
static inline int pkgtool_http_message_request_init_structured(
    struct pkgtool_http_message_request *this, const char *method,
    const char *target, const char *body, size_t body_length) {
    if (this == NULL ||
        pkgtool_http_message_init_structured(
            &this->message, method, target, "HTTP/2.0") != 0 ||
        pkgtool_http_message_set_body_view(
            &this->message, body, body_length) != 0) {
        if (this != NULL)
            memset(this, 0, sizeof(*this));
        return -1;
    }
    this->file_pool = NULL;
    this->prebound_file = NULL;
    this->path_parameters = NULL;
    this->request_control = NULL;
    this->multipart_initialized = 0;
    return 0;
}

/**
 * @brief Appends one decoded HTTP/2 request header.
 *
 * @param this Request object.
 * @param name Header name.
 * @param name_length Name length.
 * @param value Header value.
 * @param value_length Value length.
 * @return 0 on success; -1 for invalid/oversized input.
 */
static inline int pkgtool_http_message_request_append_header(
    struct pkgtool_http_message_request *this, const char *name,
    size_t name_length, const char *value, size_t value_length) {
    return this == NULL ? -1 :
        pkgtool_http_message_append_header(
            &this->message, name, name_length, value, value_length);
}

/**
 * @brief Replaces the borrowed body view of one structured request.
 *
 * @param this Request object.
 * @param body Body bytes; borrowed until release.
 * @param body_length Body byte count.
 * @return 0 on success; -1 for invalid input.
 *
 * @note Used by HTTP/2 after DATA bytes are copied into exchange-owned storage.
 */
static inline int pkgtool_http_message_request_set_body(
    struct pkgtool_http_message_request *this, const char *body,
    size_t body_length) {
    return this == NULL ? -1 :
        pkgtool_http_message_set_body_view(
            &this->message, body, body_length);
}

/**
 * @brief Releases one caller-owned request object.
 *
 * @param this Request object; NULL is accepted.
 *
 * @return 0 success; -1 for invalid input.
 */
static inline int pkgtool_http_message_request_release(
    struct pkgtool_http_message_request *this);

/**
 * @brief Returns parse state.
 *
 * @param this Request object.
 *
 * @return 1 complete, 0 incomplete or -1 invalid.
 */
static inline int pkgtool_http_message_request_state(
    const struct pkgtool_http_message_request *this);

/**
 * @brief Returns the parse error source offset.
 *
 * @param this Request object.
 *
 * @return Source offset or 0.
 */
static inline size_t pkgtool_http_message_request_error_offset(
    const struct pkgtool_http_message_request *this);

/**
 * @brief Returns the request method string.
 *
 * @param this Request object.
 *
 * @return Borrowed method string or NULL.
 */
static inline const char *pkgtool_http_message_request_method(
    const struct pkgtool_http_message_request *this);

/**
 * @brief Returns the request path without query.
 *
 * @param this Request object.
 *
 * @return Borrowed path string or NULL.
 */
static inline const char *pkgtool_http_message_request_path(
    const struct pkgtool_http_message_request *this);

/**
 * @brief Returns the raw query string without '?'.
 *
 * @param this Request object.
 *
 * @return Borrowed query string or NULL.
 */
static inline const char *pkgtool_http_message_request_query(
    const struct pkgtool_http_message_request *this);

/**
 * @brief Returns one borrowed request header value.
 *
 * @param this Request object.
 * @param name Case-insensitive header name.
 *
 * @return Borrowed header value or NULL.
 *
 * @note Header lookup remains available when the header section is parsed but
 *       the declared body is still incomplete. This is required for keep-alive,
 *       Expect and streaming-upload decisions before the body arrives.
 */
static inline const char *pkgtool_http_message_request_header(
    const struct pkgtool_http_message_request *this, const char *name);

/**
 * @brief Returns the borrowed request body span.
 *
 * @param this Request object.
 * @param size Optional body byte count.
 *
 * @return Borrowed body bytes or NULL.
 */
static inline const void *pkgtool_http_message_request_body(
    const struct pkgtool_http_message_request *this, size_t *size);

/**
 * @brief Returns the Content-Length body size declared by the request.
 *
 * @param this Request object.
 *
 * @return Declared body byte count or 0.
 */
static inline size_t pkgtool_http_message_request_declared_body_length(
    const struct pkgtool_http_message_request *this);

/**
 * @brief Returns one typed scalar pointer from a parsed request.
 *
 * @param this Request object.
 * @param request_type AUTO/GET/QUERY/POST/PUT/PATCH/DELETE/BODY/JSON/FORM/HEADER.
 * @param key Field key.
 * @param data_type int/uint/double/float/bool.
 *
 * @return Pointer to request-owned cache storage or NULL.
 */
static inline void *pkgtool_http_message_request_get(
    struct pkgtool_http_message_request *this, const char *request_type, const char *key,
    const char *data_type);

/**
 * @brief Measures one decoded request string.
 *
 * @param this Request object.
 * @param request_type Request source.
 * @param key Field key.
 * @param output_length Decoded byte count.
 *
 * @return Returns 0 on success; -1 otherwise.
 */
static inline int pkgtool_http_message_request_string_length(
    struct pkgtool_http_message_request *this, const char *request_type, const char *key,
    size_t *output_length);

/**
 * @brief Copies one decoded request string into a caller buffer.
 *
 * @param this Request object.
 * @param request_type Request source.
 * @param key Field key.
 * @param output Caller buffer.
 * @param capacity Capacity including NUL.
 *
 * @return Returns 0 on success; -1 otherwise.
 */
static inline int pkgtool_http_message_request_string_copy(
    struct pkgtool_http_message_request *this, const char *request_type, const char *key,
    char *output, size_t capacity);

/**
 * @brief Atomically binds a declarative request field set.
 *
 * @param this Request object.
 * @param fields Field descriptors.
 * @param field_count Descriptor count.
 * @param error_index Optional failing descriptor index.
 *
 * @return 0 success, -1 argument, -2 required missing, -3 invalid value,
 *         -4 string capacity, -5 unsupported type.
 */
static inline int pkgtool_http_message_request_bind(
    struct pkgtool_http_message_request *this, const struct pkgtool_http_message_field *fields,
    size_t field_count, size_t *error_index);

/* METHODS:request */

/**
 * @brief Initializes one caller-owned request object.
 *
 * @param this Caller-owned request storage.
 * @param source Request bytes.
 * @param length Byte count.
 *
 * @return 0 when parsing ran; -1 for invalid arguments.
 */
static inline int pkgtool_http_message_request_init(
    struct pkgtool_http_message_request *this, const char *source,
    size_t length) {
    if (this == NULL)
        return -1;
    this->file_pool = NULL;
    this->prebound_file = NULL;
    this->path_parameters = NULL;
    this->request_control = NULL;
    this->multipart_initialized = 0;
    (void)pkgtool_http_message_init(&this->message);
    if (source == NULL) {
        errno = EINVAL;
        (void)pkgtool_http_message_set_state(
            &this->message, PKGTOOL_HTTP_MESSAGE_INVALID);
        return -1;
    }
    (void)pkgtool_http_message_parse(&this->message, source, length);
    return 0;
}

/**
 * @brief Releases one caller-owned request object.
 *
 * @param this Request object.
 *
 * @return 0 success; -1 for invalid input.
 */
static inline int pkgtool_http_message_request_release(
    struct pkgtool_http_message_request *this) {
    if (this == NULL)
        return -1;
    if (this->prebound_file != NULL && this->file_pool != NULL)
        (void)http_file_pool_release_file(
            this->file_pool, this->prebound_file);
    this->prebound_file = NULL;
    this->path_parameters = NULL;
    this->request_control = NULL;
    if (this->multipart_initialized) {
        (void)http_multipart_form_release(&this->multipart);
        this->multipart_initialized = 0;
    }
    this->file_pool = NULL;
    return pkgtool_http_message_release(&this->message);
}

/**
 * @brief Returns request parse state.
 *
 * @param this Request object.
 *
 * @return COMPLETE, INCOMPLETE or INVALID.
 */
static inline int pkgtool_http_message_request_state(
    const struct pkgtool_http_message_request *this) {
    return this == NULL
        ? PKGTOOL_HTTP_MESSAGE_INVALID :
          pkgtool_http_message_get_state(
              pkgtool_http_message_request_get_const_message(this));
}

/**
 * @brief Returns the request parse error offset.
 *
 * @param this Request object.
 *
 * @return Source offset or 0.
 */
static inline size_t pkgtool_http_message_request_error_offset(
    const struct pkgtool_http_message_request *this) {
    return this == NULL ? 0U : pkgtool_http_message_get_error_offset(
        pkgtool_http_message_request_get_const_message(this));
}

/**
 * @brief Returns the parsed request method.
 *
 * @param this Request object.
 *
 * @return Borrowed method string or NULL.
 */
static inline const char *pkgtool_http_message_request_method(
    const struct pkgtool_http_message_request *this) {
    return this == NULL || pkgtool_http_message_get_state(
               pkgtool_http_message_request_get_const_message(this)) !=
        PKGTOOL_HTTP_MESSAGE_COMPLETE
        ? NULL : pkgtool_http_message_get_method(
            pkgtool_http_message_request_get_const_message(this));
}

/**
 * @brief Returns the parsed request path.
 *
 * @param this Request object.
 *
 * @return Borrowed path string or NULL.
 */
static inline const char *pkgtool_http_message_request_path(
    const struct pkgtool_http_message_request *this) {
    return this == NULL || pkgtool_http_message_get_state(
               pkgtool_http_message_request_get_const_message(this)) !=
        PKGTOOL_HTTP_MESSAGE_COMPLETE
        ? NULL : pkgtool_http_message_get_path(
            pkgtool_http_message_request_get_const_message(this));
}

/**
 * @brief Returns the parsed request query.
 *
 * @param this Request object.
 *
 * @return Borrowed query string or NULL.
 */
static inline const char *pkgtool_http_message_request_query(
    const struct pkgtool_http_message_request *this) {
    return this == NULL || pkgtool_http_message_get_state(
               pkgtool_http_message_request_get_const_message(this)) !=
        PKGTOOL_HTTP_MESSAGE_COMPLETE
        ? NULL : pkgtool_http_message_get_query(
            pkgtool_http_message_request_get_const_message(this));
}

/**
 * @brief Returns one borrowed request header value.
 *
 * @param this Request object.
 * @param name Case-insensitive header name.
 *
 * @return Borrowed header value or NULL.
 */
static inline const char *pkgtool_http_message_request_header(
    const struct pkgtool_http_message_request *this, const char *name) {
    size_t index;
    int state;
    if (this == NULL || name == NULL)
        return NULL;
    state = pkgtool_http_message_get_state(
        pkgtool_http_message_request_get_const_message(this));
    if (state == PKGTOOL_HTTP_MESSAGE_INVALID)
        return NULL;
    index = pkgtool_http_message_header_find(
        pkgtool_http_message_request_get_const_message(this), name);
    return index == SIZE_MAX ? NULL : pkgtool_http_message_get_header_value(
        pkgtool_http_message_request_get_const_message(this), index);
}

/**
 * @brief Returns the borrowed request body.
 *
 * @param this Request object.
 * @param size Optional body byte count.
 *
 * @return Borrowed body bytes or NULL.
 */
static inline const void *pkgtool_http_message_request_body(
    const struct pkgtool_http_message_request *this, size_t *size) {
    if (size != NULL)
        *size = 0U;
    if (this == NULL || pkgtool_http_message_get_state(
            pkgtool_http_message_request_get_const_message(this)) !=
            PKGTOOL_HTTP_MESSAGE_COMPLETE)
        return NULL;
    if (size != NULL)
        *size = pkgtool_http_message_get_body_length(
            pkgtool_http_message_request_get_const_message(this));
    return pkgtool_http_message_get_source(
               pkgtool_http_message_request_get_const_message(this)) +
        pkgtool_http_message_get_body_offset(
            pkgtool_http_message_request_get_const_message(this));
}

/**
 * @brief Returns one parsed or pending request body size.
 *
 * @param this Request object.
 *
 * @return Declared body byte count or 0.
 */
static inline size_t pkgtool_http_message_request_declared_body_length(
    const struct pkgtool_http_message_request *this) {
    return this == NULL ? 0U : pkgtool_http_message_get_body_length(
        pkgtool_http_message_request_get_const_message(this));
}

/**
 * @brief Returns one cached scalar request field.
 *
 * @param this Request object.
 * @param request_type Request source.
 * @param key Field key.
 * @param data_type Scalar data type.
 *
 * @return Request-owned typed cache pointer or NULL.
 */
static inline void *pkgtool_http_message_request_get(
    struct pkgtool_http_message_request *this, const char *request_type, const char *key,
    const char *data_type) {
    return this == NULL ? NULL : pkgtool_http_message_get(
        pkgtool_http_message_request_get_message(this), request_type, key, data_type);
}

/**
 * @brief Measures one decoded request string.
 *
 * @param this Request object.
 * @param request_type Request source.
 * @param key Field key.
 * @param output_length Decoded byte count.
 *
 * @return Returns 0 on success; -1 otherwise.
 */
static inline int pkgtool_http_message_request_string_length(
    struct pkgtool_http_message_request *this, const char *request_type, const char *key,
    size_t *output_length) {
    return this == NULL ? -1 : pkgtool_http_message_string_length(
        pkgtool_http_message_request_get_message(this), request_type, key, output_length);
}

/**
 * @brief Copies one decoded request string.
 *
 * @param this Request object.
 * @param request_type Request source.
 * @param key Field key.
 * @param output Caller buffer.
 * @param capacity Capacity including NUL.
 *
 * @return Returns 0 on success; -1 otherwise.
 */
static inline int pkgtool_http_message_request_string_copy(
    struct pkgtool_http_message_request *this, const char *request_type, const char *key,
    char *output, size_t capacity) {
    return this == NULL ? -1 : pkgtool_http_message_string_copy(
        pkgtool_http_message_request_get_message(this), request_type, key, output, capacity);
}

/**
 * @brief Atomically binds declarative request fields.
 *
 * @param this Request object.
 * @param fields Field descriptors.
 * @param field_count Descriptor count.
 * @param error_index Optional failing descriptor index.
 *
 * @return Binding status.
 */
static inline int pkgtool_http_message_request_bind(
    struct pkgtool_http_message_request *this, const struct pkgtool_http_message_field *fields,
    size_t field_count, size_t *error_index) {
    return this == NULL ? PKGTOOL_HTTP_MESSAGE_BIND_ARGUMENT
        : pkgtool_http_message_bind(
            pkgtool_http_message_request_get_message(this), fields, field_count, error_index);
}

/**
 * @brief Resolves one request source string to an internal source category.
 *
 * @param request Parsed request.
 * @param source Registered source text.
 *
 * @return Source category or -1 when unsupported.
 */
static inline int pkgtool_http_message_request_effective_source(
    const struct pkgtool_http_message_request *request, const char *source) {
    size_t header;
    const char *header_value;
    if (request == NULL || source == NULL)
        return -1;
    if (pkgtool_http_message_case_equal(
            NULL, source, strlen(source), "GET", 3U) ||
        pkgtool_http_message_case_equal(
            NULL, source, strlen(source), "QUERY", 5U))
        return PKGTOOL_HTTP_MESSAGE_REQUEST_SOURCE_QUERY;
    if (pkgtool_http_message_case_equal(
            NULL, source, strlen(source), "JSON", 4U))
        return PKGTOOL_HTTP_MESSAGE_REQUEST_SOURCE_JSON;
    if (pkgtool_http_message_case_equal(
            NULL, source, strlen(source), "FORM", 4U))
        return PKGTOOL_HTTP_MESSAGE_REQUEST_SOURCE_FORM;
    if (pkgtool_http_message_case_equal(
            NULL, source, strlen(source), "HEADER", 6U))
        return PKGTOOL_HTTP_MESSAGE_REQUEST_SOURCE_HEADER;
    if (pkgtool_http_message_case_equal(
            NULL, source, strlen(source), "AUTO", 4U)) {
        if (strcmp(pkgtool_http_message_get_method(
                       pkgtool_http_message_request_get_const_message(request)),
                   "GET") == 0 ||
            strcmp(pkgtool_http_message_get_method(
                       pkgtool_http_message_request_get_const_message(request)),
                   "HEAD") == 0)
            return PKGTOOL_HTTP_MESSAGE_REQUEST_SOURCE_QUERY;
        if (pkgtool_http_message_get_body_length(
                pkgtool_http_message_request_get_const_message(request)) == 0U)
            return PKGTOOL_HTTP_MESSAGE_REQUEST_SOURCE_QUERY;
        source = "BODY";
    }
    if (!pkgtool_http_message_case_equal(
            NULL, source, strlen(source), "BODY", 4U) &&
        !pkgtool_http_message_case_equal(
            NULL, source, strlen(source), "POST", 4U) &&
        !pkgtool_http_message_case_equal(
            NULL, source, strlen(source), "PUT", 3U) &&
        !pkgtool_http_message_case_equal(
            NULL, source, strlen(source), "PATCH", 5U) &&
        !pkgtool_http_message_case_equal(
            NULL, source, strlen(source), "DELETE", 6U))
        return -1;
    header = pkgtool_http_message_header_find(
        pkgtool_http_message_request_get_const_message(request),
        "Content-Type");
    header_value = header == SIZE_MAX ? NULL :
        pkgtool_http_message_get_header_value(
            pkgtool_http_message_request_get_const_message(request), header);
    if (header != SIZE_MAX &&
        (pkgtool_http_message_token_find(
             NULL, header_value, strlen(header_value),
             "application/json") ||
         pkgtool_http_message_token_find(
             NULL, header_value, strlen(header_value), "+json")))
        return PKGTOOL_HTTP_MESSAGE_REQUEST_SOURCE_JSON;
    return PKGTOOL_HTTP_MESSAGE_REQUEST_SOURCE_FORM;
}

/**
 * @brief Checks whether one named member exists in the current JSON body.
 *
 * @param this Parsed request object.
 * @param request_type Configured request source.
 * @param key JSON member name.
 *
 * @return 1 when present, 0 when the effective JSON body omits the member,
 *         or -1 when the source is not JSON or the body/root is malformed.
 *
 * @note For flattened object-array records, the current body offset already
 *       identifies the selected object record.
 */
static inline int pkgtool_http_message_request_json_member_state(
    struct pkgtool_http_message_request *this, const char *request_type,
    const char *key) {
    struct pkgtool_http_message *message;
    const char *body;
    size_t body_length;
    struct pkgtool_json json;
    size_t member;
    if (this == NULL || request_type == NULL || key == NULL ||
        pkgtool_http_message_request_effective_source(
            this, request_type) != PKGTOOL_HTTP_MESSAGE_REQUEST_SOURCE_JSON)
        return -1;
    message = pkgtool_http_message_request_get_message(this);
    body = pkgtool_http_message_get_source(message) +
           pkgtool_http_message_get_body_offset(message);
    body_length = pkgtool_http_message_get_body_length(message);
    if (body_length == 0U)
        return 0;
    if (pkgtool_json_init(&json, body, body_length) != 0 ||
        pkgtool_json_parse(&json) != 0 ||
        pkgtool_json_token_type(&json, 0U) != PKGTOOL_JSON_TYPE_OBJECT)
        return -1;
    return pkgtool_json_object_get(&json, 0U, key, &member) == 0 ? 1 : 0;
}

/**
 * @brief Binds one framework-owned request string.
 *
 * @param request Parsed request.
 * @param rule Request rule.
 * @param type Parsed string type.
 * @param argument Output argument.
 *
 * @return Returns 0 on success, 1 for optional missing, -1 on failure.
 */
static inline int pkgtool_http_message_request_bind_string(
    struct pkgtool_http_message_request *request, const struct pkgtool_http_field_rule *rule,
    const struct pkgtool_http_message_type_info *type,
    struct pkgtool_http_argument *argument) {
    const char *value;
    size_t raw_length;
    size_t length = 0U;
    int mode;
    int length_result;
    char *copy;
    (void)type;
    if (pkgtool_http_message_resolve(
            pkgtool_http_message_request_get_message(request), pkgtool_http_field_rule_get_request_source(rule), pkgtool_http_field_rule_get_name(rule), &value,
            &raw_length, &mode) != 0) {
        if ((pkgtool_http_field_rule_get_flags(rule) & PKGTOOL_HTTP_FIELD_REQUIRED) != 0U)
            return -1;
        return 1;
    }
    length_result = pkgtool_http_message_string_length(
        pkgtool_http_message_request_get_message(request),
        pkgtool_http_field_rule_get_request_source(rule),
        pkgtool_http_field_rule_get_name(rule), &length);
    if (length_result != 0 || length == SIZE_MAX) {
        if ((pkgtool_http_field_rule_get_flags(rule) &
             PKGTOOL_HTTP_FIELD_REQUIRED) == 0U &&
            pkgtool_http_message_request_json_member_state(
                request, pkgtool_http_field_rule_get_request_source(rule),
                pkgtool_http_field_rule_get_name(rule)) == 0)
            return 1;
        return -1;
    }
    copy = (char *)malloc(length + 1U);
    if (copy == NULL)
        return -1;
    if (pkgtool_http_message_string_copy(
            pkgtool_http_message_request_get_message(request), pkgtool_http_field_rule_get_request_source(rule), pkgtool_http_field_rule_get_name(rule), copy,
            length + 1U) != 0) {
        free(copy);
        return -1;
    }
    (void)pkgtool_http_argument_set_data(
        argument, (uint64_t)(uintptr_t)copy);
    (void)pkgtool_http_argument_set_length(argument, (uint64_t)length);
    return 0;
}

/**
 * @brief Binds one scalar request argument.
 *
 * @param request Parsed request.
 * @param rule Request rule.
 * @param type Parsed scalar type.
 * @param argument Output argument.
 *
 * @return Returns 0 on success, 1 for optional missing, -1 on failure.
 */
static inline int pkgtool_http_message_request_bind_scalar(
    struct pkgtool_http_message_request *request, const struct pkgtool_http_field_rule *rule,
    const struct pkgtool_http_message_type_info *type,
    struct pkgtool_http_argument *argument) {
    const char *value;
    size_t length;
    int mode;
    void *parsed;
    const char *generic_type;
    if (pkgtool_http_message_resolve(
            pkgtool_http_message_request_get_message(request), pkgtool_http_field_rule_get_request_source(rule), pkgtool_http_field_rule_get_name(rule), &value,
            &length, &mode) != 0) {
        if ((pkgtool_http_field_rule_get_flags(rule) & PKGTOOL_HTTP_FIELD_REQUIRED) != 0U)
            return -1;
        return 1;
    }
    if (pkgtool_http_message_type_info_get_kind(type) == PKGTOOL_HTTP_MESSAGE_TYPE_SIGNED ||
        pkgtool_http_message_type_info_get_kind(type) == PKGTOOL_HTTP_MESSAGE_TYPE_CHAR)
        generic_type = "int";
    else if (pkgtool_http_message_type_info_get_kind(type) == PKGTOOL_HTTP_MESSAGE_TYPE_UNSIGNED)
        generic_type = "uint";
    else if (pkgtool_http_message_type_info_get_kind(type) == PKGTOOL_HTTP_MESSAGE_TYPE_FLOAT)
        generic_type = "float";
    else if (pkgtool_http_message_type_info_get_kind(type) == PKGTOOL_HTTP_MESSAGE_TYPE_DOUBLE)
        generic_type = "double";
    else if (pkgtool_http_message_type_info_get_kind(type) == PKGTOOL_HTTP_MESSAGE_TYPE_BOOL)
        generic_type = "bool";
    else
        return -1;
    parsed = pkgtool_http_message_get(
        pkgtool_http_message_request_get_message(request), pkgtool_http_field_rule_get_request_source(rule), pkgtool_http_field_rule_get_name(rule), generic_type);
    if (parsed == NULL) {
        if ((pkgtool_http_field_rule_get_flags(rule) &
             PKGTOOL_HTTP_FIELD_REQUIRED) == 0U &&
            pkgtool_http_message_request_json_member_state(
                request, pkgtool_http_field_rule_get_request_source(rule),
                pkgtool_http_field_rule_get_name(rule)) == 0)
            return 1;
        return -1;
    }
    return pkgtool_http_message_request_store_argument(
        request, type, parsed, argument);
}

/**
 * @brief Binds one numeric JSON array argument.
 *
 * @param request Parsed request.
 * @param rule Request rule.
 * @param type Parsed array type.
 * @param argument Output argument.
 *
 * @return Returns 0 on success, 1 for optional missing, -1 on failure.
 */
static inline int pkgtool_http_message_request_bind_json_array(
    struct pkgtool_http_message_request *request, const struct pkgtool_http_field_rule *rule,
    const struct pkgtool_http_message_type_info *type,
    struct pkgtool_http_argument *argument) {
    const char *body;
    size_t body_length;
    int mode;
    struct pkgtool_json json;
    size_t root;
    size_t array;
    size_t token;
    size_t count = 0U;
    size_t index = 0U;
    void *data;
    if (pkgtool_http_message_resolve(
            pkgtool_http_message_request_get_message(request), pkgtool_http_field_rule_get_request_source(rule), pkgtool_http_field_rule_get_name(rule), &body,
            &body_length, &mode) != 0) {
        if ((pkgtool_http_field_rule_get_flags(rule) & PKGTOOL_HTTP_FIELD_REQUIRED) != 0U)
            return -1;
        return 1;
    }
    if (mode != PKGTOOL_HTTP_MESSAGE_SOURCE_JSON ||
        pkgtool_json_init(&json, body, body_length) != 0 ||
        pkgtool_json_parse(&json) != 0)
        return -1;
    root = 0U;
    if (pkgtool_json_object_get(
            &json, root, pkgtool_http_field_rule_get_name(rule),
            &array) != 0) {
        if ((pkgtool_http_field_rule_get_flags(rule) &
             PKGTOOL_HTTP_FIELD_REQUIRED) == 0U)
            return 1;
        return -1;
    }
    if (pkgtool_json_token_type(&json, array) != PKGTOOL_JSON_TYPE_ARRAY)
        return -1;
    for (token = 0U; token < pkgtool_json_token_count(&json); ++token) {
        if (pkgtool_json_token_parent(&json, token) == array)
            ++count;
    }
    if (count == 0U) {
        data = malloc(1U);
        if (data == NULL)
            return -1;
        (void)pkgtool_http_argument_set_data(
            argument, (uint64_t)(uintptr_t)data);
        (void)pkgtool_http_argument_set_length(argument, 0U);
        return 0;
    }
    if (count > SIZE_MAX / pkgtool_http_message_type_info_get_size(type))
        return -1;
    data = malloc(count * pkgtool_http_message_type_info_get_size(type));
    if (data == NULL)
        return -1;
    for (token = 0U; token < pkgtool_json_token_count(&json); ++token) {
        if (pkgtool_json_token_parent(&json, token) != array)
            continue;
        if (pkgtool_http_message_type_info_parse_json_element(
                type, &json, token,
                (char *)data + index * pkgtool_http_message_type_info_get_size(type)) != 0) {
            free(data);
            return -1;
        }
        ++index;
    }
    (void)pkgtool_http_argument_set_data(
        argument, (uint64_t)(uintptr_t)data);
    (void)pkgtool_http_argument_set_length(argument, (uint64_t)count);
    return 0;
}

/**
 * @brief Counts repeated URL/form parameters with one decoded key.
 *
 * @param text Parameter text.
 * @param length Byte count.
 * @param key Decoded key.
 *
 * @return Occurrence count.
 */
static inline size_t pkgtool_http_message_request_parameter_count(
    struct pkgtool_http_message_request *this,
    const char *text, size_t length, const char *key) {
    size_t cursor = 0U;
    size_t count = 0U;
    (void)this;
    while (cursor < length) {
        size_t item_end = cursor;
        size_t equals;
        while (item_end < length && text[item_end] != '&')
            ++item_end;
        equals = cursor;
        while (equals < item_end && text[equals] != '=')
            ++equals;
        if (pkgtool_http_message_parameter_key_equal(
                pkgtool_http_message_request_get_message(this), text, cursor, equals, key))
            ++count;
        cursor = item_end < length ? item_end + 1U : item_end;
    }
    return count;
}

/**
 * @brief Decodes one URL/form value into a newly allocated C string.
 *
 * @param text Source text.
 * @param start Value start.
 * @param end Value exclusive end.
 * @param output Output string.
 *
 * @return Returns 0 on success; -1 on malformed/empty allocation failure.
 */
static inline int pkgtool_http_message_request_decode_parameter(
    struct pkgtool_http_message_request *this,
    const char *text, size_t start, size_t end, char **output) {
    size_t position = start;
    size_t length = 0U;
    char *decoded;
    if (this == NULL || text == NULL || output == NULL || end < start)
        return -1;
    decoded = (char *)malloc(end - start + 1U);
    if (decoded == NULL)
        return -1;
    while (position < end) {
        char value;
        if (pkgtool_http_message_url_next(
                pkgtool_http_message_request_get_message(this), text, end, &position, &value) < 0 ||
            value == '\0') {
            free(decoded);
            return -1;
        }
        decoded[length++] = value;
    }
    decoded[length] = '\0';
    *output = decoded;
    return 0;
}

/**
 * @brief Binds one repeated query/form numeric array argument.
 *
 * @param request Parsed request.
 * @param rule Request rule.
 * @param type Parsed array type.
 * @param source Effective source category.
 * @param argument Output argument.
 *
 * @return Returns 0 on success, 1 for optional missing, -1 on failure.
 */
static inline int pkgtool_http_message_request_bind_repeated_array(
    struct pkgtool_http_message_request *request, const struct pkgtool_http_field_rule *rule,
    const struct pkgtool_http_message_type_info *type, int source,
    struct pkgtool_http_argument *argument) {
    const char *text;
    size_t text_length;
    size_t count;
    size_t cursor;
    size_t index = 0U;
    void *data;
    if (source == PKGTOOL_HTTP_MESSAGE_REQUEST_SOURCE_QUERY) {
        text = pkgtool_http_message_get_query(pkgtool_http_message_request_get_message(request));
        text_length = strlen(pkgtool_http_message_get_query(pkgtool_http_message_request_get_message(request)));
    } else if (source == PKGTOOL_HTTP_MESSAGE_REQUEST_SOURCE_FORM) {
        text = pkgtool_http_message_get_source(pkgtool_http_message_request_get_message(request)) + pkgtool_http_message_get_body_offset(pkgtool_http_message_request_get_message(request));
        text_length = pkgtool_http_message_get_body_length(pkgtool_http_message_request_get_message(request));
    } else {
        return -1;
    }
    count = pkgtool_http_message_request_parameter_count(
        request, text, text_length, pkgtool_http_field_rule_get_name(rule));
    if (count == 0U) {
        if ((pkgtool_http_field_rule_get_flags(rule) & PKGTOOL_HTTP_FIELD_REQUIRED) != 0U)
            return -1;
        return 1;
    }
    if (count > SIZE_MAX / pkgtool_http_message_type_info_get_size(type))
        return -1;
    data = malloc(count * pkgtool_http_message_type_info_get_size(type));
    if (data == NULL)
        return -1;
    cursor = 0U;
    while (cursor < text_length) {
        size_t item_end = cursor;
        size_t equals;
        char *decoded = NULL;
        while (item_end < text_length && text[item_end] != '&')
            ++item_end;
        equals = cursor;
        while (equals < item_end && text[equals] != '=')
            ++equals;
        if (pkgtool_http_message_parameter_key_equal(
                pkgtool_http_message_request_get_message(request), text, cursor, equals, pkgtool_http_field_rule_get_name(rule))) {
            size_t value_start = equals < item_end ? equals + 1U : item_end;
            if (pkgtool_http_message_request_decode_parameter(
                    request, text, value_start, item_end, &decoded) != 0 ||
                pkgtool_http_message_type_info_parse_text_value(
                    type, decoded, strlen(decoded),
                    (char *)data + index * pkgtool_http_message_type_info_get_size(type)) != 0) {
                free(decoded);
                free(data);
                return -1;
            }
            free(decoded);
            ++index;
        }
        cursor = item_end < text_length ? item_end + 1U : item_end;
    }
    (void)pkgtool_http_argument_set_data(
        argument, (uint64_t)(uintptr_t)data);
    (void)pkgtool_http_argument_set_length(argument, (uint64_t)count);
    return 0;
}

/**
 * @brief Copies the complete request body into one framework-owned file.
 *
 * The server file pool is borrowed from the request object. On success the
 * handler receives a pointer in argument.data and logical file size in
 * argument.length. The framework releases this file after the handler returns.
 *
 * @param request Parsed request.
 * @param rule Request file rule.
 * @param argument Output argument.
 * @return 0 on success; -1 on missing pool, allocation or write failure.
 */
static inline int pkgtool_http_message_request_bind_file(
    struct pkgtool_http_message_request *request,
    const struct pkgtool_http_field_rule *rule,
    struct pkgtool_http_argument *argument) {
    struct http_file_pool *pool;
    struct http_file *file;
    const void *body;
    size_t body_length;
    (void)rule;
    if (request == NULL || argument == NULL)
        return -1;
    pool = pkgtool_http_message_request_get_file_pool(request);
    if (pool == NULL)
        return -1;
    file = pkgtool_http_message_request_take_prebound_file(request);
    if (file == NULL) {
        body = pkgtool_http_message_request_body(request, &body_length);
        if (body == NULL && body_length != 0U)
            return -1;
        file = http_file_pool_request_file_auto(pool);
        if (file == NULL)
            return -1;
        if (http_file_write(
                file, 0U, body, body_length, NULL) != 0) {
            (void)http_file_pool_release_file(pool, file);
            return -1;
        }
        (void)http_file_set_read_only(file, 1);
    }
    (void)pkgtool_http_argument_set_data(
        argument, (uint64_t)(uintptr_t)file);
    (void)pkgtool_http_argument_set_length(
        argument, http_file_get_size(file));
    return 0;
}

/**
 * @brief Binds the complete Cookie header into one framework-owned map object.
 *
 * @param request Parsed request.
 * @param rule Cookie request rule.
 * @param argument Output argument.
 * @return 0 on success, 1 when optional header is missing, -1 on failure.
 */
static inline int pkgtool_http_message_request_bind_cookie(
    struct pkgtool_http_message_request *request,
    const struct pkgtool_http_field_rule *rule,
    struct pkgtool_http_argument *argument) {
    const char *header;
    struct http_cookie *cookie;
    (void)rule;
    if (request == NULL || argument == NULL)
        return -1;
    header = pkgtool_http_message_request_header(request, "Cookie");
    if (header == NULL) {
        if ((pkgtool_http_field_rule_get_flags(rule) &
             PKGTOOL_HTTP_FIELD_REQUIRED) != 0U)
            return -1;
        return 1;
    }
    cookie = (struct http_cookie *)malloc(sizeof(*cookie));
    if (cookie == NULL)
        return -1;
    if (http_cookie_init(cookie) != 0 ||
        http_cookie_set_value(cookie, header) != 0) {
        (void)http_cookie_release(cookie);
        free(cookie);
        return -1;
    }
    (void)pkgtool_http_argument_set_data(
        argument, (uint64_t)(uintptr_t)cookie);
    (void)pkgtool_http_argument_set_length(
        argument, (uint64_t)http_cookie_count(cookie));
    return 0;
}

/**
 * @brief Binds one scalar or string from captured path parameters.
 *
 * @param request Parsed request.
 * @param rule PATH request rule.
 * @param type Parsed target type.
 * @param argument Output argument.
 * @return 0 on success, 1 when optional parameter is missing, -1 on failure.
 */
static inline int pkgtool_http_message_request_bind_path(
    struct pkgtool_http_message_request *request,
    const struct pkgtool_http_field_rule *rule,
    const struct pkgtool_http_message_type_info *type,
    struct pkgtool_http_argument *argument) {
    struct http_path_parameter *parameters;
    const char *value;
    size_t length;
    int found;
    if (request == NULL || rule == NULL || type == NULL ||
        argument == NULL ||
        (type->is_array &&
         type->kind != PKGTOOL_HTTP_MESSAGE_TYPE_CHAR))
        return -1;
    parameters = pkgtool_http_message_request_get_path_parameters(request);
    if (parameters == NULL)
        return -1;
    found = http_path_parameter_get(
        parameters, pkgtool_http_field_rule_get_name(rule),
        &value, &length);
    if (found != 1) {
        if ((pkgtool_http_field_rule_get_flags(rule) &
             PKGTOOL_HTTP_FIELD_REQUIRED) != 0U)
            return -1;
        return 1;
    }
    if (pkgtool_http_message_type_info_is_input_string(type)) {
        char *copy = (char *)malloc(length + 1U);
        if (copy == NULL)
            return -1;
        memcpy(copy, value, length);
        copy[length] = '\0';
        (void)pkgtool_http_argument_set_data(
            argument, (uint64_t)(uintptr_t)copy);
        (void)pkgtool_http_argument_set_length(
            argument, (uint64_t)length);
        return 0;
    }
    {
        uint64_t storage = 0U;
        if (pkgtool_http_message_type_info_parse_text_value(
                type, value, length, &storage) != 0 ||
            pkgtool_http_message_request_store_argument(
                request, type, &storage, argument) != 0)
            return -1;
    }
    return 0;
}

/**
 * @brief Parses the current request's multipart form exactly once.
 *
 * @param this Request object.
 * @return 0 on success; -1 for missing content type, pool or malformed data.
 */
static inline int pkgtool_http_message_request_prepare_multipart(
    struct pkgtool_http_message_request *this) {
    struct http_file_pool *pool;
    struct http_file *body_file;
    const char *content_type;
    const void *body;
    size_t body_length;
    int result;
    if (this == NULL)
        return -1;
    if (this->multipart_initialized)
        return 0;
    pool = pkgtool_http_message_request_get_file_pool(this);
    content_type = pkgtool_http_message_request_header(
        this, "Content-Type");
    if (pool == NULL || content_type == NULL ||
        http_multipart_form_init(&this->multipart, pool) != 0)
        return -1;
    this->multipart_initialized = 1;
    body_file = pkgtool_http_message_request_take_prebound_file(this);
    if (body_file != NULL) {
        result = http_multipart_form_parse(
            &this->multipart, content_type, NULL, 0U, body_file);
        (void)http_file_pool_release_file(pool, body_file);
    } else {
        body = pkgtool_http_message_request_body(this, &body_length);
        result = http_multipart_form_parse(
            &this->multipart, content_type,
            (const unsigned char *)body, body_length, NULL);
    }
    if (result != 0) {
        (void)http_multipart_form_release(&this->multipart);
        this->multipart_initialized = 0;
        return -1;
    }
    return 0;
}

/**
 * @brief Binds one multipart field or file-part argument.
 *
 * @param request Parsed request.
 * @param rule MULTIPART request rule.
 * @param type Parsed target type.
 * @param argument Output argument.
 * @return 0 on success, 1 when optional missing, -1 on failure.
 */
static inline int pkgtool_http_message_request_bind_multipart(
    struct pkgtool_http_message_request *request,
    const struct pkgtool_http_field_rule *rule,
    const struct pkgtool_http_message_type_info *type,
    struct pkgtool_http_argument *argument) {
    struct http_multipart_form *form;
    struct http_part *part;
    struct http_file *content;
    uint64_t content_size;
    const char *name;
    if (request == NULL || rule == NULL || type == NULL ||
        argument == NULL ||
        pkgtool_http_message_request_prepare_multipart(request) != 0)
        return -1;
    form = &request->multipart;
    name = pkgtool_http_field_rule_get_name(rule);
    part = http_multipart_form_find(form, name);
    if (part == NULL) {
        if ((pkgtool_http_field_rule_get_flags(rule) &
             PKGTOOL_HTTP_FIELD_REQUIRED) != 0U)
            return -1;
        return 1;
    }
    content = http_part_get_content(part);
    content_size = http_file_get_size(content);
    if (type->kind == PKGTOOL_HTTP_MESSAGE_TYPE_PART) {
        (void)pkgtool_http_argument_set_data(
            argument, (uint64_t)(uintptr_t)part);
        (void)pkgtool_http_argument_set_length(
            argument, content_size);
        return 0;
    }
    if (http_part_is_file(part) ||
        content_size > CONFIG_PKGTOOL_HTTP_SERVER_BODY_CAPACITY)
        return -1;
    {
        char *value = (char *)malloc((size_t)content_size + 1U);
        size_t read_count = 0U;
        if (value == NULL)
            return -1;
        if (http_file_read(
                content, 0U, value, (size_t)content_size,
                &read_count) != 0 ||
            read_count != (size_t)content_size ||
            memchr(value, '\0', (size_t)content_size) != NULL) {
            free(value);
            return -1;
        }
        value[content_size] = '\0';
        if (pkgtool_http_message_type_info_is_input_string(type)) {
            (void)pkgtool_http_argument_set_data(
                argument, (uint64_t)(uintptr_t)value);
            (void)pkgtool_http_argument_set_length(
                argument, content_size);
            return 0;
        }
        {
            uint64_t storage = 0U;
            int parse_result;
            if (type->is_array) {
                free(value);
                return -1;
            }
            parse_result = pkgtool_http_message_type_info_parse_text_value(
                type, value, (size_t)content_size, &storage);
            free(value);
            if (parse_result != 0 ||
                pkgtool_http_message_request_store_argument(
                    request, type, &storage, argument) != 0)
                return -1;
            return 0;
        }
    }
}

/**
 * @brief Binds one request rule into its ordered handler argument.
 *
 * @param request Parsed request.
 * @param rule Request rule.
 * @param argument Output argument.
 *
 * @return Returns 0 on success, 1 for optional missing, -1 on failure.
 */
static inline int pkgtool_http_message_request_bind_argument(
    struct pkgtool_http_message_request *request, const struct pkgtool_http_field_rule *rule,
    struct pkgtool_http_argument *argument) {
    struct pkgtool_http_message_type_info type;
    const char *value;
    size_t length;
    int mode;
    int source;
    memset(argument, 0, sizeof(*argument));
    if (pkgtool_http_message_type_info_parse(&type, pkgtool_http_field_rule_get_data_type(rule)) != 0)
        return -1;
    if (pkgtool_http_field_rule_token_equal(
            rule, pkgtool_http_field_rule_get_request_source(rule),
            strlen(pkgtool_http_field_rule_get_request_source(rule)),
            "PATH", 4U))
        return pkgtool_http_message_request_bind_path(
            request, rule, &type, argument);
    if (pkgtool_http_field_rule_token_equal(
            rule, pkgtool_http_field_rule_get_request_source(rule),
            strlen(pkgtool_http_field_rule_get_request_source(rule)),
            "MULTIPART", 9U))
        return pkgtool_http_message_request_bind_multipart(
            request, rule, &type, argument);
    if (type.kind == PKGTOOL_HTTP_MESSAGE_TYPE_FILE)
        return pkgtool_http_message_request_bind_file(
            request, rule, argument);
    if (type.kind == PKGTOOL_HTTP_MESSAGE_TYPE_COOKIE)
        return pkgtool_http_message_request_bind_cookie(
            request, rule, argument);
    if (pkgtool_http_message_type_info_is_input_string(&type))
        return pkgtool_http_message_request_bind_string(
            request, rule, &type, argument);
    if (!type.is_array)
        return pkgtool_http_message_request_bind_scalar(
            request, rule, &type, argument);
    if (pkgtool_http_message_resolve(
            pkgtool_http_message_request_get_message(request), pkgtool_http_field_rule_get_request_source(rule), pkgtool_http_field_rule_get_name(rule), &value,
            &length, &mode) != 0) {
        if ((pkgtool_http_field_rule_get_flags(rule) & PKGTOOL_HTTP_FIELD_REQUIRED) != 0U)
            return -1;
        return 1;
    }
    source = pkgtool_http_message_request_effective_source(
        request, pkgtool_http_field_rule_get_request_source(rule));
    if (source == PKGTOOL_HTTP_MESSAGE_REQUEST_SOURCE_JSON)
        return pkgtool_http_message_request_bind_json_array(
            request, rule, &type, argument);
    return pkgtool_http_message_request_bind_repeated_array(
        request, rule, &type, source, argument);
}

/**
 * @brief Returns the JSON object-array record count for one request.
 *
 * @param this Request object.
 * @param record_count Output record count.
 * @param record_array Output non-zero for a top-level JSON object array.
 *
 * @return 0 success; -1 for malformed JSON or non-object array elements.
 *
 * @note A non-array source has exactly one record. An empty top-level JSON
 *       array has zero records.
 */
static inline int pkgtool_http_message_request_get_record_count(
    struct pkgtool_http_message_request *this, size_t *record_count,
    int *record_array) {
    const char *body;
    size_t body_length;
    struct pkgtool_json json;
    size_t token;
    size_t count = 0U;
    int source;
    if (this == NULL || record_count == NULL || record_array == NULL)
        return -1;
    *record_count = 1U;
    *record_array = 0;
    source = pkgtool_http_message_request_effective_source(this, "BODY");
    if (source != PKGTOOL_HTTP_MESSAGE_REQUEST_SOURCE_JSON)
        return 0;
    body = pkgtool_http_message_get_source(
        pkgtool_http_message_request_get_const_message(this));
    body_length = pkgtool_http_message_get_body_length(
        pkgtool_http_message_request_get_const_message(this));
    body += pkgtool_http_message_get_body_offset(
        pkgtool_http_message_request_get_const_message(this));
    if (body_length == 0U)
        return 0;
    if (pkgtool_json_init(&json, body, body_length) != 0 ||
        pkgtool_json_parse(&json) != 0)
        return -1;
    if (pkgtool_json_token_type(&json, 0U) != PKGTOOL_JSON_TYPE_ARRAY)
        return 0;
    *record_array = 1;
    for (token = 1U; token < pkgtool_json_token_count(&json); ++token) {
        if (pkgtool_json_token_parent(&json, token) != 0U)
            continue;
        if (pkgtool_json_token_type(&json, token) != PKGTOOL_JSON_TYPE_OBJECT)
            return -1;
        ++count;
    }
    *record_count = count;
    return 0;
}

/**
 * @brief Binds one flattened input record into ordered handler arguments.
 *
 * @param this Request object.
 * @param record_index Zero-based JSON object record index.
 * @param record_count Total flattened record count.
 * @param record_array Non-zero when records came from a top-level JSON array.
 * @param rules Request field rules.
 * @param rule_count Rules per record.
 * @param arguments Output arguments for this record.
 *
 * @return 0 success; -1 on argument, JSON or binding failure.
 */
static inline int pkgtool_http_message_request_bind_record(
    struct pkgtool_http_message_request *this, size_t record_index,
    size_t record_count, int record_array,
    const struct pkgtool_http_field_rule *rules, size_t rule_count,
    struct pkgtool_http_argument *arguments) {
    struct pkgtool_http_message *message;
    const char *body;
    size_t body_length;
    size_t original_offset;
    size_t original_length;
    struct pkgtool_json json;
    size_t token;
    size_t current = 0U;
    size_t index;
    if (this == NULL || record_count == 0U || rules == NULL ||
        arguments == NULL ||
        record_index >= record_count)
        return -1;
    if (record_array) {
        for (index = 0U; index < rule_count; ++index) {
            const char *source =
                pkgtool_http_field_rule_get_request_source(&rules[index]);
            if (source != NULL &&
                pkgtool_http_message_case_equal(
                    NULL, source, strlen(source), "RAW_BODY", 8U))
                return -1;
        }
    }
    if (!record_array) {
        for (index = 0U; index < rule_count; ++index) {
            if (pkgtool_http_message_request_bind_argument(
                    this, &rules[index], &arguments[index]) < 0)
                return -1;
        }
        return 0;
    }
    message = pkgtool_http_message_request_get_message(this);
    original_offset = pkgtool_http_message_get_body_offset(message);
    original_length = pkgtool_http_message_get_body_length(message);
    body = pkgtool_http_message_get_source(message) + original_offset;
    body_length = original_length;
    if (pkgtool_json_init(&json, body, body_length) != 0 ||
        pkgtool_json_parse(&json) != 0)
        return -1;
    for (token = 1U; token < pkgtool_json_token_count(&json); ++token) {
        if (pkgtool_json_token_parent(&json, token) != 0U)
            continue;
        if (current == record_index) {
            (void)pkgtool_http_message_set_body_offset(
                message, original_offset + pkgtool_json_token_start(&json, token));
            (void)pkgtool_http_message_set_body_length(
                message,
                pkgtool_json_token_end(&json, token) -
                    pkgtool_json_token_start(&json, token));
            break;
        }
        ++current;
    }
    if (token >= pkgtool_json_token_count(&json))
        return -1;
    for (index = 0U; index < rule_count; ++index) {
        if (pkgtool_http_message_request_bind_argument(
                this, &rules[index], &arguments[index]) < 0) {
            (void)pkgtool_http_message_set_body_offset(message, original_offset);
            (void)pkgtool_http_message_set_body_length(message, original_length);
            return -1;
        }
    }
    (void)pkgtool_http_message_set_body_offset(message, original_offset);
    (void)pkgtool_http_message_set_body_length(message, original_length);
    return 0;
}

/**
 * @brief Stores one parsed scalar in a request-owned argument output.
 *
 * @param this Parsed request.
 * @param type Parsed scalar type.
 * @param value Generic parsed value pointer.
 * @param argument Output argument.
 *
 * @return 0 success; -1 for range or type failure.
 */
static inline int pkgtool_http_message_request_store_argument(
    struct pkgtool_http_message_request *this,
    const struct pkgtool_http_message_type_info *type, const void *value,
    struct pkgtool_http_argument *argument) {
    (void)this;
    if (type == NULL || value == NULL || argument == NULL)
        return -1;
    if (pkgtool_http_message_type_info_get_kind(type) == PKGTOOL_HTTP_MESSAGE_TYPE_SIGNED ||
        pkgtool_http_message_type_info_get_kind(type) == PKGTOOL_HTTP_MESSAGE_TYPE_CHAR) {
        int64_t parsed = *(const int64_t *)value;
        if (parsed < pkgtool_http_message_type_info_get_signed_min(type) || parsed > pkgtool_http_message_type_info_get_signed_max(type))
            return -1;
        uint64_t bits = 0U;
        memcpy(&bits, &parsed, sizeof(parsed));
        (void)pkgtool_http_argument_set_data(argument, bits);
    } else if (pkgtool_http_message_type_info_get_kind(type) == PKGTOOL_HTTP_MESSAGE_TYPE_UNSIGNED) {
        uint64_t parsed = *(const uint64_t *)value;
        if (parsed > pkgtool_http_message_type_info_get_unsigned_max(type))
            return -1;
        (void)pkgtool_http_argument_set_data(argument, parsed);
    } else if (pkgtool_http_message_type_info_get_kind(type) == PKGTOOL_HTTP_MESSAGE_TYPE_FLOAT) {
        float parsed = *(const float *)value;
        uint32_t bits;
        memcpy(&bits, &parsed, sizeof(bits));
        (void)pkgtool_http_argument_set_data(argument, bits);
    } else if (pkgtool_http_message_type_info_get_kind(type) == PKGTOOL_HTTP_MESSAGE_TYPE_DOUBLE) {
        double parsed = *(const double *)value;
        uint64_t bits = 0U;
        memcpy(&bits, &parsed, sizeof(parsed));
        (void)pkgtool_http_argument_set_data(argument, bits);
    } else if (pkgtool_http_message_type_info_get_kind(type) == PKGTOOL_HTTP_MESSAGE_TYPE_BOOL) {
        (void)pkgtool_http_argument_set_data(
            argument, *(const int *)value != 0 ? 1U : 0U);
    } else {
        return -1;
    }
    (void)pkgtool_http_argument_set_length(argument, 1U);
    return 0;
}

#endif
