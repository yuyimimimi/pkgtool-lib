/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file pkgtool_http_message_field.h
 * @brief Defines one declarative HTTP field binding request.
 * @note A request type of NULL or "AUTO" selects query or body automatically.
 */
#ifndef PKGTOOL_HTTP_MESSAGE_FIELD_H
#define PKGTOOL_HTTP_MESSAGE_FIELD_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define PKGTOOL_HTTP_MESSAGE_FIELD_OPTIONAL 0U
#define PKGTOOL_HTTP_MESSAGE_FIELD_REQUIRED 1U

/**
 * @brief Describes one typed output and its HTTP field source.
 *
 * @note Scalar outputs use int64_t, uint64_t, double, float or int storage.
 *       String outputs use a caller-owned char buffer.
 */
struct pkgtool_http_message_field {
    const char *request_type;
    const char *key;
    const char *data_type;
    void *output;
    size_t output_capacity;
    uint32_t flags;
};

/** @brief Reads request source. @param this Field. @return Source. */
static inline const char *pkgtool_http_message_field_get_request_type(
    const struct pkgtool_http_message_field *this) { return this->request_type; }
/** @brief Sets request source. @param this Field. @param value Source. @return 0. */
static inline int pkgtool_http_message_field_set_request_type_value(
    struct pkgtool_http_message_field *this, const char *value) { this->request_type = value; return 0; }
/** @brief Reads key. @param this Field. @return Key. */
static inline const char *pkgtool_http_message_field_get_key(
    const struct pkgtool_http_message_field *this) { return this->key; }
/** @brief Sets key. @param this Field. @param value Key. @return 0. */
static inline int pkgtool_http_message_field_set_key(
    struct pkgtool_http_message_field *this, const char *value) { this->key = value; return 0; }
/** @brief Reads data type. @param this Field. @return Type. */
static inline const char *pkgtool_http_message_field_get_data_type(
    const struct pkgtool_http_message_field *this) { return this->data_type; }
/** @brief Sets data type. @param this Field. @param value Type. @return 0. */
static inline int pkgtool_http_message_field_set_data_type(
    struct pkgtool_http_message_field *this, const char *value) { this->data_type = value; return 0; }
/** @brief Reads output pointer. @param this Field. @return Output. */
static inline void *pkgtool_http_message_field_get_output(
    const struct pkgtool_http_message_field *this) { return this->output; }
/** @brief Sets output pointer. @param this Field. @param value Output. @return 0. */
static inline int pkgtool_http_message_field_set_output(
    struct pkgtool_http_message_field *this, void *value) { this->output = value; return 0; }
/** @brief Reads output capacity. @param this Field. @return Capacity. */
static inline size_t pkgtool_http_message_field_get_output_capacity(
    const struct pkgtool_http_message_field *this) { return this->output_capacity; }
/** @brief Sets output capacity. @param this Field. @param value Capacity. @return 0. */
static inline int pkgtool_http_message_field_set_output_capacity(
    struct pkgtool_http_message_field *this, size_t value) { this->output_capacity = value; return 0; }
/** @brief Reads flags. @param this Field. @return Flags. */
static inline uint32_t pkgtool_http_message_field_get_flags(
    const struct pkgtool_http_message_field *this) { return this->flags; }
/** @brief Sets flags. @param this Field. @param value Flags. @return 0. */
static inline int pkgtool_http_message_field_set_flags(
    struct pkgtool_http_message_field *this, uint32_t value) { this->flags = value; return 0; }
/** @brief Releases one borrowed field descriptor. @param this Field. @return 0. */
static inline int pkgtool_http_message_field_release(
    struct pkgtool_http_message_field *this) {
    if (this == NULL) return -1;
    memset(this, 0, sizeof(*this));
    return 0;
}

/**
 * @brief Initializes one optional automatic field binding.
 *
 * @param this Field binding.
 * @param key Field key.
 * @param data_type Supported data type.
 * @param output Caller-owned output.
 * @param output_capacity String capacity including NUL; ignored for scalars.
 *
 * @return Returns 0 on success; -1 for NULL field, key, type or output.
 */
static inline int pkgtool_http_message_field_init(
    struct pkgtool_http_message_field *this, const char *key,
    const char *data_type, void *output, size_t output_capacity) {
    if (this == NULL || key == NULL || data_type == NULL || output == NULL)
        return -1;
    this->request_type = "AUTO";
    this->key = key;
    this->data_type = data_type;
    this->output = output;
    this->output_capacity = output_capacity;
    this->flags = PKGTOOL_HTTP_MESSAGE_FIELD_OPTIONAL;
    return 0;
}

/**
 * @brief Selects an explicit source instead of automatic source detection.
 *
 * @param this Field binding.
 * @param request_type GET/QUERY/HEADER/JSON/FORM/BODY or a body method.
 *
 * @return Returns 0 on success; -1 for NULL input.
 */
static inline int pkgtool_http_message_field_set_request_type(
    struct pkgtool_http_message_field *this, const char *request_type) {
    if (this == NULL || request_type == NULL)
        return -1;
    this->request_type = request_type;
    return 0;
}

/**
 * @brief Marks one field optional or required.
 *
 * @param this Field binding.
 * @param required Non-zero for required; zero for optional.
 *
 * @return Returns 0 on success; -1 for NULL field or unknown flags.
 */
static inline int pkgtool_http_message_field_set_required(
    struct pkgtool_http_message_field *this, int required) {
    if (this == NULL)
        return -1;
    this->flags = required
        ? PKGTOOL_HTTP_MESSAGE_FIELD_REQUIRED
        : PKGTOOL_HTTP_MESSAGE_FIELD_OPTIONAL;
    return 0;
}

#endif
