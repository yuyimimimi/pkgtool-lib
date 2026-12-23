/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file pkgtool_http_message_response_entry.h
 * @brief Defines one owned key-value node in an HTTP response builder.
 */
#ifndef PKGTOOL_HTTP_MESSAGE_RESPONSE_ENTRY_H
#define PKGTOOL_HTTP_MESSAGE_RESPONSE_ENTRY_H

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define PKGTOOL_HTTP_RESPONSE_VALUE_NULL 0
#define PKGTOOL_HTTP_RESPONSE_VALUE_INT 1
#define PKGTOOL_HTTP_RESPONSE_VALUE_UINT 2
#define PKGTOOL_HTTP_RESPONSE_VALUE_DOUBLE 3
#define PKGTOOL_HTTP_RESPONSE_VALUE_BOOL 4
#define PKGTOOL_HTTP_RESPONSE_VALUE_STRING 5
#define PKGTOOL_HTTP_RESPONSE_VALUE_JSON 6

/**
 * @brief Stores one response value without a per-value heap allocation.
 */
union pkgtool_http_message_response_value {
    int64_t integer;
    uint64_t unsigned_integer;
    double number;
    int boolean;
};

/**
 * @brief One response key/value entry linked in insertion order.
 */
struct pkgtool_http_message_response_entry {
    char *key;
    int kind;
    union pkgtool_http_message_response_value value;
    char *text;
    size_t text_length;
    struct pkgtool_http_message_response_entry *next;
};

/** @brief Reads the response key. @param this Entry. @return Borrowed key. */
static inline char *pkgtool_http_message_response_entry_get_key(
    const struct pkgtool_http_message_response_entry *this) { return this->key; }
/** @brief Sets the response key. @param this Entry. @param value Owned key. @return 0. */
static inline int pkgtool_http_message_response_entry_set_key(
    struct pkgtool_http_message_response_entry *this, char *value) { this->key = value; return 0; }
/** @brief Reads the response value kind. @param this Entry. @return Kind. */
static inline int pkgtool_http_message_response_entry_get_kind(
    const struct pkgtool_http_message_response_entry *this) { return this->kind; }
/** @brief Sets the response value kind. @param this Entry. @param value Kind. @return 0. */
static inline int pkgtool_http_message_response_entry_set_kind(
    struct pkgtool_http_message_response_entry *this, int value) { this->kind = value; return 0; }
/** @brief Reads a signed value. @param this Entry. @return Value. */
static inline int64_t pkgtool_http_message_response_entry_get_integer(
    const struct pkgtool_http_message_response_entry *this) { return this->value.integer; }
/** @brief Sets a signed value. @param this Entry. @param value Value. @return 0. */
static inline int pkgtool_http_message_response_entry_set_integer(
    struct pkgtool_http_message_response_entry *this, int64_t value) { this->value.integer = value; return 0; }
/** @brief Reads an unsigned value. @param this Entry. @return Value. */
static inline uint64_t pkgtool_http_message_response_entry_get_unsigned_integer(
    const struct pkgtool_http_message_response_entry *this) { return this->value.unsigned_integer; }
/** @brief Sets an unsigned value. @param this Entry. @param value Value. @return 0. */
static inline int pkgtool_http_message_response_entry_set_unsigned_integer(
    struct pkgtool_http_message_response_entry *this, uint64_t value) { this->value.unsigned_integer = value; return 0; }
/** @brief Reads a double value. @param this Entry. @return Value. */
static inline double pkgtool_http_message_response_entry_get_number(
    const struct pkgtool_http_message_response_entry *this) { return this->value.number; }
/** @brief Sets a double value. @param this Entry. @param value Value. @return 0. */
static inline int pkgtool_http_message_response_entry_set_number(
    struct pkgtool_http_message_response_entry *this, double value) { this->value.number = value; return 0; }
/** @brief Reads a boolean value. @param this Entry. @return Value. */
static inline int pkgtool_http_message_response_entry_get_boolean(
    const struct pkgtool_http_message_response_entry *this) { return this->value.boolean; }
/** @brief Sets a boolean value. @param this Entry. @param value Value. @return 0. */
static inline int pkgtool_http_message_response_entry_set_boolean(
    struct pkgtool_http_message_response_entry *this, int value) { this->value.boolean = value; return 0; }
/** @brief Sets the complete tagged scalar payload. @param this Entry. @param value Payload. @return 0. */
static inline int pkgtool_http_message_response_entry_set_value(
    struct pkgtool_http_message_response_entry *this,
    const union pkgtool_http_message_response_value *value) {
    if (this == NULL || value == NULL) return -1;
    this->value = *value;
    return 0;
}
/** @brief Reads owned text. @param this Entry. @return Text. */
static inline char *pkgtool_http_message_response_entry_get_text(
    const struct pkgtool_http_message_response_entry *this) { return this->text; }
/** @brief Sets owned text. @param this Entry. @param value Text. @return 0. */
static inline int pkgtool_http_message_response_entry_set_text(
    struct pkgtool_http_message_response_entry *this, char *value) { this->text = value; return 0; }
/** @brief Reads text length. @param this Entry. @return Byte count. */
static inline size_t pkgtool_http_message_response_entry_get_text_length(
    const struct pkgtool_http_message_response_entry *this) { return this->text_length; }
/** @brief Sets text length. @param this Entry. @param value Byte count. @return 0. */
static inline int pkgtool_http_message_response_entry_set_text_length(
    struct pkgtool_http_message_response_entry *this, size_t value) { this->text_length = value; return 0; }
/** @brief Reads the next entry. @param this Entry. @return Next entry. */
static inline struct pkgtool_http_message_response_entry *
pkgtool_http_message_response_entry_get_next(
    const struct pkgtool_http_message_response_entry *this) { return this->next; }
/** @brief Sets the next entry. @param this Entry. @param value Next entry. @return 0. */
static inline int pkgtool_http_message_response_entry_set_next(
    struct pkgtool_http_message_response_entry *this,
    struct pkgtool_http_message_response_entry *value) { this->next = value; return 0; }
/** @brief Initializes an empty entry. @param this Entry. @return 0. */
static inline int pkgtool_http_message_response_entry_init(
    struct pkgtool_http_message_response_entry *this) {
    if (this == NULL) return -1;
    memset(this, 0, sizeof(*this));
    return 0;
}
/** @brief Releases owned key and text. @param this Entry. @return 0. */
static inline int pkgtool_http_message_response_entry_release(
    struct pkgtool_http_message_response_entry *this) {
    if (this == NULL) return -1;
    free(this->key);
    free(this->text);
    memset(this, 0, sizeof(*this));
    return 0;
}

#endif
