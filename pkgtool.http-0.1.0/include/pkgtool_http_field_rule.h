/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file pkgtool_http_field_rule.h
 * @brief Defines one unified request/response field rule.
 * @note A non-NULL request or response array must end with one all-zero rule:
 *       { 0 }. A NULL array declares an empty field list.
 *
 * Supported scalar types:
 * char, signed char, unsigned char, short, unsigned short, int,
 * unsigned int, long, unsigned long, long long, unsigned long long,
 * float, double, bool.
 *
 * Supported arrays:
 * all scalar types followed by [].
 *
 * Supported pointer-like types are char*, http_cookie and the dedicated
 * http_file object pointer. char[] and char* require a NUL terminator inside their declared
 * length/scan capacity.
 */
#ifndef PKGTOOL_HTTP_FIELD_RULE_H
#define PKGTOOL_HTTP_FIELD_RULE_H

#include <ctype.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "../internal/message/internal/pkgtool_http_message_type_info.h"

/**
 * @brief Maximum number of effective rules scanned before the terminator.
 */
#ifndef PKGTOOL_HTTP_FIELD_RULE_LIMIT
#define PKGTOOL_HTTP_FIELD_RULE_LIMIT 256U
#endif

/**
 * @brief Optional request field. Missing fields have data=0 and length=0.
 */
#define PKGTOOL_HTTP_FIELD_OPTIONAL 0U

/**
 * @brief Required request field. A missing field rejects the request binding.
 */
#define PKGTOOL_HTTP_FIELD_REQUIRED 1U

/**
 * @brief One request or response field.
 *
 * Request-rule usage:
 * - name: query/form/JSON member or header name
 * - data_type: supported C-like type
 * - request_source:
 *   AUTO/GET/QUERY/FORM/JSON/BODY/RAW_BODY/HEADER/COOKIE/PATH/MULTIPART
 * - offset: ignored, must be 0
 * - length: ignored, must be 0
 * - flags: optional or required
 *
 * Response-rule usage:
 * - name: JSON key
 * - data_type: memory type read from the returned structure
 * - request_source: ignored, must be NULL
 * - offset: byte offset from offsetof()
 * - length: scalar 0; numeric array count; char[]/char* scan capacity
 * - flags: ignored, must be 0
 */
struct pkgtool_http_field_rule {
    /**
     * @brief Request field name or response JSON key.
     */
    const char *name;

    /**
     * @brief C-like scalar, array or char* type.
     */
    const char *data_type;

    /**
     * @brief Request source selector; must be NULL for response rules.
     */
    const char *request_source;

    /**
     * @brief Response field byte offset from offsetof().
     */
    size_t offset;

    /**
     * @brief Response array count or char scan capacity.
     */
    size_t length;

    /**
     * @brief Request required/optional flags.
     */
    uint32_t flags;
};

/** @brief Reads the field name. @param this Rule. @return Borrowed name. */
static inline const char *pkgtool_http_field_rule_get_name(
    const struct pkgtool_http_field_rule *this) {
    return this->name;
}
/** @brief Sets the field name. @param this Rule. @param value Name. @return 0. */
static inline int pkgtool_http_field_rule_set_name(
    struct pkgtool_http_field_rule *this, const char *value) {
    this->name = value;
    return 0;
}
/** @brief Reads the field type. @param this Rule. @return Borrowed type. */
static inline const char *pkgtool_http_field_rule_get_data_type(
    const struct pkgtool_http_field_rule *this) {
    return this->data_type;
}
/** @brief Sets the field type. @param this Rule. @param value Type. @return 0. */
static inline int pkgtool_http_field_rule_set_data_type(
    struct pkgtool_http_field_rule *this, const char *value) {
    this->data_type = value;
    return 0;
}
/** @brief Reads the request source. @param this Rule. @return Borrowed source. */
static inline const char *pkgtool_http_field_rule_get_request_source(
    const struct pkgtool_http_field_rule *this) {
    return this->request_source;
}
/** @brief Sets the request source. @param this Rule. @param value Source. @return 0. */
static inline int pkgtool_http_field_rule_set_request_source(
    struct pkgtool_http_field_rule *this, const char *value) {
    this->request_source = value;
    return 0;
}
/** @brief Reads the response offset. @param this Rule. @return Byte offset. */
static inline size_t pkgtool_http_field_rule_get_offset(
    const struct pkgtool_http_field_rule *this) {
    return this->offset;
}
/** @brief Sets the response offset. @param this Rule. @param value Offset. @return 0. */
static inline int pkgtool_http_field_rule_set_offset(
    struct pkgtool_http_field_rule *this, size_t value) {
    this->offset = value;
    return 0;
}
/** @brief Reads the field length. @param this Rule. @return Length. */
static inline size_t pkgtool_http_field_rule_get_length(
    const struct pkgtool_http_field_rule *this) {
    return this->length;
}
/** @brief Sets the field length. @param this Rule. @param value Length. @return 0. */
static inline int pkgtool_http_field_rule_set_length(
    struct pkgtool_http_field_rule *this, size_t value) {
    this->length = value;
    return 0;
}
/** @brief Reads flags. @param this Rule. @return Flags. */
static inline uint32_t pkgtool_http_field_rule_get_flags(
    const struct pkgtool_http_field_rule *this) {
    return this->flags;
}
/** @brief Sets flags. @param this Rule. @param value Flags. @return 0. */
static inline int pkgtool_http_field_rule_set_flags(
    struct pkgtool_http_field_rule *this, uint32_t value) {
    this->flags = value;
    return 0;
}
/** @brief Initializes an empty rule. @param this Rule. @return 0. */
static inline int pkgtool_http_field_rule_init(
    struct pkgtool_http_field_rule *this) {
    if (this == NULL)
        return -1;
    memset(this, 0, sizeof(*this));
    return 0;
}
/** @brief Releases borrowed rule fields. @param this Rule. @return 0. */
static inline int pkgtool_http_field_rule_release(
    struct pkgtool_http_field_rule *this) {
    if (this == NULL)
        return -1;
    memset(this, 0, sizeof(*this));
    return 0;
}

/**
 * @brief Sets one request field rule.
 *
 * @param this Rule.
 * @param name Request field name.
 * @param data_type C-like data type.
 * @param request_source AUTO/GET/QUERY/FORM/JSON/BODY/RAW_BODY/HEADER.
 * @param required Nonzero for required; zero for optional.
 *
 * @return 0 success; -1 for NULL required input.
 *
 * @note Full type/source/sentinel validation is deferred to register.
 */
static inline int pkgtool_http_field_rule_set_request(
    struct pkgtool_http_field_rule *this, const char *name,
    const char *data_type, const char *request_source, int required) {
    if (this == NULL || name == NULL || data_type == NULL ||
        request_source == NULL)
        return -1;
    this->name = name;
    this->data_type = data_type;
    this->request_source = request_source;
    this->offset = 0U;
    this->length = 0U;
    this->flags = required
        ? PKGTOOL_HTTP_FIELD_REQUIRED : PKGTOOL_HTTP_FIELD_OPTIONAL;
    return 0;
}

/**
 * @brief Sets one response structure field rule.
 *
 * @param this Rule.
 * @param name JSON key.
 * @param data_type C-like data type.
 * @param offset Byte offset in the returned structure.
 * @param length Scalar 0; numeric array count; char[]/char* scan capacity.
 *
 * @return 0 success; -1 for NULL required input.
 *
 * @note Full bounds, type and sentinel validation is deferred to
 *       http_server_register.
 */
static inline int pkgtool_http_field_rule_set_response(
    struct pkgtool_http_field_rule *this, const char *name,
    const char *data_type, size_t offset, size_t length) {
    if (this == NULL || name == NULL || data_type == NULL)
        return -1;
    this->name = name;
    this->data_type = data_type;
    this->request_source = NULL;
    this->offset = offset;
    this->length = length;
    this->flags = 0U;
    return 0;
}


/* METHODS:field_rule */

/**
 * @brief Tests whether one rule is the all-zero array terminator.
 *
 * @param rule Field rule.
 *
 * @return Returns 1 for the terminator; otherwise 0.
 */
static inline int pkgtool_http_field_rule_is_end(
    const struct pkgtool_http_field_rule *this) {
    return this != NULL && this->name == NULL && this->data_type == NULL &&
        this->request_source == NULL && this->offset == 0U &&
        this->length == 0U && this->flags == 0U;
}

/**
 * @brief Counts field rules before the all-zero terminator.
 *
 * @param rules Rule array.
 * @param count Output rule count.
 *
 * @return Returns 0 on success; -1 for invalid or unterminated input. A NULL
 *         rule array is a valid empty list and reports count 0.
 */
static inline int pkgtool_http_field_rule_count(
    const struct pkgtool_http_field_rule *this, size_t *count) {
    size_t index;
    if (count == NULL)
        return -1;
    if (this == NULL) {
        *count = 0U;
        return 0;
    }
    for (index = 0U; index < PKGTOOL_HTTP_FIELD_RULE_LIMIT; ++index) {
        if (pkgtool_http_field_rule_is_end(&this[index])) {
            *count = index;
            return 0;
        }
        if (this[index].name == NULL || this[index].data_type == NULL)
            return -1;
    }
    return -1;
}

/**
 * @brief Compares two bounded ASCII token ranges without case sensitivity.
 *
 * @param this Field rule providing the operation context.
 * @param left Left bytes.
 * @param left_length Left byte count.
 * @param right Right bytes.
 * @param right_length Right byte count.
 *
 * @return 1 when equal; otherwise 0.
 */
static inline int pkgtool_http_field_rule_token_equal(
    const struct pkgtool_http_field_rule *this,
    const char *left, size_t left_length,
    const char *right, size_t right_length) {
    size_t index;
    (void)this;
    if (left == NULL || right == NULL || left_length != right_length)
        return 0;
    for (index = 0U; index < left_length; ++index) {
        if (tolower((unsigned char)left[index]) !=
            tolower((unsigned char)right[index]))
            return 0;
    }
    return 1;
}

/**
 * @brief Tests one accepted request source name.
 *
 * @param source Source text.
 *
 * @return Returns 1 when accepted; otherwise 0.
 */
static inline int pkgtool_http_field_rule_request_source_valid(
    const struct pkgtool_http_field_rule *this, const char *source) {
    (void)this;
    if (source == NULL)
        return 0;
    return pkgtool_http_field_rule_token_equal(
               this, source, strlen(source), "AUTO", 4U) ||
           pkgtool_http_field_rule_token_equal(
               this, source, strlen(source), "GET", 3U) ||
           pkgtool_http_field_rule_token_equal(
               this, source, strlen(source), "QUERY", 5U) ||
           pkgtool_http_field_rule_token_equal(
               this, source, strlen(source), "FORM", 4U) ||
           pkgtool_http_field_rule_token_equal(
               this, source, strlen(source), "JSON", 4U) ||
           pkgtool_http_field_rule_token_equal(
               this, source, strlen(source), "BODY", 4U) ||
           pkgtool_http_field_rule_token_equal(
               this, source, strlen(source), "RAW_BODY", 8U) ||
           pkgtool_http_field_rule_token_equal(
               this, source, strlen(source), "COOKIE", 6U) ||
           pkgtool_http_field_rule_token_equal(
               this, source, strlen(source), "PATH", 4U) ||
           pkgtool_http_field_rule_token_equal(
               this, source, strlen(source), "MULTIPART", 9U) ||
           pkgtool_http_field_rule_token_equal(
               this, source, strlen(source), "HEADER", 6U);
}

/**
 * @brief Validates one request registration rule.
 *
 * @param rule Field rule.
 *
 * @return Returns 0 on success; -1 when invalid.
 */
static inline int pkgtool_http_field_rule_validate_request(
    const struct pkgtool_http_field_rule *this) {
    struct pkgtool_http_message_type_info type;
    if (this == NULL || this->name == NULL || this->name[0] == '\0' ||
        this->data_type == NULL ||
        pkgtool_http_message_type_info_parse(&type, this->data_type) != 0 ||
        !pkgtool_http_field_rule_request_source_valid(
            this, this->request_source) ||
        this->offset != 0U || this->length != 0U ||
        (this->flags & ~PKGTOOL_HTTP_FIELD_REQUIRED) != 0U)
        return -1;
    if (type.is_array && type.kind != PKGTOOL_HTTP_MESSAGE_TYPE_CHAR &&
        pkgtool_http_field_rule_token_equal(
            this, this->request_source, strlen(this->request_source),
            "HEADER", 6U))
        return -1;
    if (type.is_array && type.kind != PKGTOOL_HTTP_MESSAGE_TYPE_CHAR &&
        pkgtool_http_field_rule_token_equal(
            this, this->request_source, strlen(this->request_source),
            "PATH", 4U))
        return -1;
    if (pkgtool_http_field_rule_token_equal(
            this, this->request_source, strlen(this->request_source),
            "RAW_BODY", 8U) &&
        !pkgtool_http_message_type_info_is_input_string(&type))
        return -1;
    if (type.kind == PKGTOOL_HTTP_MESSAGE_TYPE_FILE &&
        !pkgtool_http_field_rule_token_equal(
            this, this->request_source, strlen(this->request_source),
            "BODY", 4U) &&
        !pkgtool_http_field_rule_token_equal(
            this, this->request_source, strlen(this->request_source),
            "AUTO", 4U))
        return -1;
    if (type.kind == PKGTOOL_HTTP_MESSAGE_TYPE_COOKIE &&
        !pkgtool_http_field_rule_token_equal(
            this, this->request_source, strlen(this->request_source),
            "COOKIE", 6U))
        return -1;
    if (type.kind == PKGTOOL_HTTP_MESSAGE_TYPE_PART &&
        !pkgtool_http_field_rule_token_equal(
            this, this->request_source, strlen(this->request_source),
            "MULTIPART", 9U))
        return -1;
    if (pkgtool_http_field_rule_token_equal(
            this, this->request_source, strlen(this->request_source),
            "MULTIPART", 9U) &&
        type.kind != PKGTOOL_HTTP_MESSAGE_TYPE_PART &&
        type.kind != PKGTOOL_HTTP_MESSAGE_TYPE_STRING &&
        type.kind != PKGTOOL_HTTP_MESSAGE_TYPE_CHAR &&
        type.kind != PKGTOOL_HTTP_MESSAGE_TYPE_SIGNED &&
        type.kind != PKGTOOL_HTTP_MESSAGE_TYPE_UNSIGNED &&
        type.kind != PKGTOOL_HTTP_MESSAGE_TYPE_FLOAT &&
        type.kind != PKGTOOL_HTTP_MESSAGE_TYPE_DOUBLE &&
        type.kind != PKGTOOL_HTTP_MESSAGE_TYPE_BOOL)
        return -1;
    if (type.kind == PKGTOOL_HTTP_MESSAGE_TYPE_HEADER)
        return -1;
    return 0;
}

/**
 * @brief Validates one response registration rule against a structure size.
 *
 * @param rule Field rule.
 * @param struct_size Returned structure size.
 *
 * @return Returns 0 on success; -1 when invalid.
 */
static inline int pkgtool_http_field_rule_validate_response(
    const struct pkgtool_http_field_rule *this, size_t struct_size) {
    struct pkgtool_http_message_type_info type;
    size_t field_size;
    if (this == NULL || this->name == NULL || this->name[0] == '\0' ||
        this->data_type == NULL || this->request_source != NULL ||
        this->flags != 0U ||
        pkgtool_http_message_type_info_parse(&type, this->data_type) != 0)
        return -1;
    if (type.kind == PKGTOOL_HTTP_MESSAGE_TYPE_FILE ||
        type.kind == PKGTOOL_HTTP_MESSAGE_TYPE_COOKIE ||
        type.kind == PKGTOOL_HTTP_MESSAGE_TYPE_HEADER ||
        type.kind == PKGTOOL_HTTP_MESSAGE_TYPE_PART) {
        if (type.kind == PKGTOOL_HTTP_MESSAGE_TYPE_PART)
            return -1;
        if (type.is_array || this->length != 0U)
            return -1;
        field_size = sizeof(void *);
    } else if (type.kind == PKGTOOL_HTTP_MESSAGE_TYPE_STRING) {
        if (type.is_array) {
            if (this->length == 0U)
                return -1;
            field_size = this->length;
        } else {
            if (this->length == 0U)
                return -1;
            field_size = sizeof(char *);
        }
    } else if (type.is_array) {
        if (this->length == 0U || this->length > SIZE_MAX / type.size)
            return -1;
        field_size = this->length * type.size;
    } else {
        if (this->length != 0U)
            return -1;
        field_size = type.size;
    }
    if (this->offset > struct_size ||
        field_size > struct_size - this->offset)
        return -1;
    return 0;
}

#endif
