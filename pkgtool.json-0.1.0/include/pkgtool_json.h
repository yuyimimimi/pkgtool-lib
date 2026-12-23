/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file pkgtool_json.h
 * @brief Defines a bounded, allocation-free JSON token interpreter.
 * @note The interpreter copies no input text and stores only token boundaries.
 */
#ifndef PKGTOOL_JSON_H
#define PKGTOOL_JSON_H

#include <errno.h>
#include <limits.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#ifndef PKGTOOL_JSON_MAX_TOKENS
#define PKGTOOL_JSON_MAX_TOKENS 512U
#endif

#define PKGTOOL_JSON_TYPE_OBJECT 1U
#define PKGTOOL_JSON_TYPE_ARRAY 2U
#define PKGTOOL_JSON_TYPE_STRING 3U
#define PKGTOOL_JSON_TYPE_NUMBER 4U
#define PKGTOOL_JSON_TYPE_TRUE 5U
#define PKGTOOL_JSON_TYPE_FALSE 6U
#define PKGTOOL_JSON_TYPE_NULL 7U

#define PKGTOOL_JSON_ERROR_NONE 0
#define PKGTOOL_JSON_ERROR_ARGUMENT -1
#define PKGTOOL_JSON_ERROR_SYNTAX -2
#define PKGTOOL_JSON_ERROR_CAPACITY -3
#define PKGTOOL_JSON_ERROR_DEPTH -4
#define PKGTOOL_JSON_ERROR_TYPE -5
#define PKGTOOL_JSON_ERROR_RANGE -6

#if PKGTOOL_JSON_MAX_TOKENS == 0
#error "PKGTOOL_JSON_MAX_TOKENS must be greater than zero"
#endif

/**
 * @brief Stores one bounded JSON interpretation state and all token metadata.
 *
 * @note The caller owns this object; the input text must remain alive during use.
 */
struct pkgtool_json {
    const char *source;
    size_t length;
    size_t cursor;
    size_t token_count;
    uint8_t token_type[PKGTOOL_JSON_MAX_TOKENS];
    size_t token_parent[PKGTOOL_JSON_MAX_TOKENS];
    size_t token_start[PKGTOOL_JSON_MAX_TOKENS];
    size_t token_end[PKGTOOL_JSON_MAX_TOKENS];
    size_t token_size[PKGTOOL_JSON_MAX_TOKENS];
    int error_code;
    size_t error_offset;
    char error_message[128];
};

/**
 * @brief Resets parser state and binds one JSON input buffer.
 *
 * @param this JSON interpreter object.
 * @param source JSON text; it must remain valid until the last token access.
 * @param length Source byte count.
 *
 * @return Returns 0 on success; -1 when object or source is invalid.
 */
static inline int pkgtool_json_init(struct pkgtool_json *this, const char *source, size_t length) {
    if (this == NULL || source == NULL)
        return -1;
    memset(this, 0, sizeof(*this));
    this->source = source;
    this->length = length;
    this->error_code = PKGTOOL_JSON_ERROR_NONE;
    return 0;
}

/**
 * @brief Clears all interpreted tokens while preserving no source pointer.
 *
 * @param this JSON interpreter object.
 *
 * @return Returns 0 on success; -1 when object is NULL.
 */
static inline int pkgtool_json_reset(struct pkgtool_json *this) {
    if (this == NULL)
        return -1;
    memset(this, 0, sizeof(*this));
    return 0;
}

/**
 * @brief Stores one parser error if no earlier error exists.
 *
 * @param this JSON interpreter object.
 * @param code Stable error code.
 * @param message Short literal error message.
 * @param offset Source byte offset.
 *
 * @return Returns -1 to propagate a fail-closed parser result.
 */
static inline int pkgtool_json_set_error(struct pkgtool_json *this, int code, const char *message,
                                         size_t offset) {
    size_t copy_length;
    if (this == NULL)
        return -1;
    if (this->error_code != PKGTOOL_JSON_ERROR_NONE)
        return -1;
    this->error_code = code;
    this->error_offset = offset;
    copy_length = message == NULL ? 0U : strlen(message);
    if (copy_length >= sizeof(this->error_message))
        copy_length = sizeof(this->error_message) - 1U;
    if (copy_length != 0U)
        memcpy(this->error_message, message, copy_length);
    this->error_message[copy_length] = '\0';
    return -1;
}

/**
 * @brief Appends one token with source span and parent index.
 *
 * @param this JSON interpreter object.
 * @param type Token type.
 * @param parent Parent token index, or SIZE_MAX for root.
 * @param start Start source offset.
 * @param end Exclusive source end offset.
 * @param size Type-specific child count or raw character count.
 * @param output Optional token index output.
 *
 * @return Returns 0 on success; -1 on invalid input or capacity exhaustion.
 */
static inline int pkgtool_json_add_token(struct pkgtool_json *this, uint8_t type, size_t parent,
                                         size_t start, size_t end, size_t size,
                                         size_t *output) {
    size_t index;
    if (this == NULL || start > end || end > this->length)
        return -1;
    if (this->token_count >= PKGTOOL_JSON_MAX_TOKENS) {
        (void)pkgtool_json_set_error(this, PKGTOOL_JSON_ERROR_CAPACITY, "JSON token capacity exhausted",
                                     start);
        return -1;
    }
    index = this->token_count++;
    this->token_type[index] = type;
    this->token_parent[index] = parent;
    this->token_start[index] = start;
    this->token_end[index] = end;
    this->token_size[index] = size;
    if (output != NULL)
        *output = index;
    return 0;
}

/**
 * @brief Skips JSON whitespace at the parser cursor.
 *
 * @param this JSON interpreter object.
 *
 * @return Always returns 0.
 */
static inline int pkgtool_json_skip_space(struct pkgtool_json *this) {
    if (this == NULL)
        return -1;
    while (this->cursor < this->length) {
        char value = this->source[this->cursor];
        if (value != ' ' && value != '\t' && value != '\n' && value != '\r')
            break;
        ++this->cursor;
    }
    return 0;
}

/**
 * @brief Converts one hexadecimal digit.
 *
 * @param this JSON interpreter object.
 * @param value Character to convert.
 *
 * @return Returns 0..15 or -1 for an invalid digit.
 */
static inline int pkgtool_json_hex_value(struct pkgtool_json *this, char value) {
    if (this == NULL)
        return -1;
    if (value >= '0' && value <= '9')
        return value - '0';
    if (value >= 'a' && value <= 'f')
        return 10 + value - 'a';
    if (value >= 'A' && value <= 'F')
        return 10 + value - 'A';
    return -1;
}

/**
 * @brief Reads four hexadecimal digits for one JSON unicode escape.
 *
 * @param this JSON interpreter object.
 * @param value Output codepoint.
 *
 * @return Returns 0 on success; -1 for insufficient or invalid digits.
 */
static inline int pkgtool_json_parse_hex4(struct pkgtool_json *this, uint32_t *value) {
    uint32_t result = 0U;
    size_t index;
    if (this == NULL || value == NULL || this->length - this->cursor < 4U)
        return -1;
    for (index = 0U; index < 4U; ++index) {
        int digit = pkgtool_json_hex_value(this, this->source[this->cursor + index]);
        if (digit < 0)
            return -1;
        result = (result << 4U) | (uint32_t)digit;
    }
    this->cursor += 4U;
    *value = result;
    return 0;
}

/**
 * @brief Validates and records one JSON string token.
 *
 * @param this JSON interpreter object.
 * @param parent Parent token index.
 * @param output Optional token index output.
 *
 * @return Returns 0 on success; -1 on syntax or capacity failure.
 */
static inline int pkgtool_json_parse_string_token(struct pkgtool_json *this, size_t parent,
                                                  size_t *output) {
    size_t start;
    size_t raw_length;
    if (this == NULL || this->cursor >= this->length || this->source[this->cursor] != '"')
        return this == NULL ? -1 : pkgtool_json_set_error(this, PKGTOOL_JSON_ERROR_SYNTAX,
                                                          "expected JSON string", this->cursor);
    ++this->cursor;
    start = this->cursor;
    while (this->cursor < this->length) {
        unsigned char value = (unsigned char)this->source[this->cursor];
        if (value == '"') {
            raw_length = this->cursor - start;
            ++this->cursor;
            return pkgtool_json_add_token(this, PKGTOOL_JSON_TYPE_STRING, parent, start,
                                          this->cursor - 1U, raw_length, output);
        }
        if (value < 0x20U)
            return pkgtool_json_set_error(this, PKGTOOL_JSON_ERROR_SYNTAX,
                                          "control character in JSON string", this->cursor);
        if (value == '\\') {
            char escape;
            size_t index;
            if (this->cursor + 1U >= this->length)
                return pkgtool_json_set_error(this, PKGTOOL_JSON_ERROR_SYNTAX,
                                              "unterminated JSON escape", this->cursor);
            escape = this->source[this->cursor + 1U];
            if (escape == 'u') {
                if (this->length - this->cursor < 6U)
                    return pkgtool_json_set_error(this, PKGTOOL_JSON_ERROR_SYNTAX,
                                                  "invalid JSON unicode escape", this->cursor);
                for (index = 2U; index < 6U; ++index) {
                    if (pkgtool_json_hex_value(this, this->source[this->cursor + index]) < 0)
                        return pkgtool_json_set_error(this, PKGTOOL_JSON_ERROR_SYNTAX,
                                                      "invalid JSON unicode escape",
                                                      this->cursor);
                }
                this->cursor += 6U;
            } else if (escape == '"' || escape == '\\' || escape == '/' || escape == 'b' ||
                       escape == 'f' || escape == 'n' || escape == 'r' || escape == 't') {
                this->cursor += 2U;
            } else {
                return pkgtool_json_set_error(this, PKGTOOL_JSON_ERROR_SYNTAX,
                                              "invalid JSON escape", this->cursor);
            }
            continue;
        }
        ++this->cursor;
    }
    return pkgtool_json_set_error(this, PKGTOOL_JSON_ERROR_SYNTAX, "unterminated JSON string",
                                  this->cursor);
}

/**
 * @brief Validates and records one JSON number token.
 *
 * @param this JSON interpreter object.
 * @param parent Parent token index.
 * @param output Optional token index output.
 *
 * @return Returns 0 on success; -1 on invalid number or capacity failure.
 */
static inline int pkgtool_json_parse_number_token(struct pkgtool_json *this, size_t parent,
                                                  size_t *output) {
    size_t start;
    if (this == NULL)
        return -1;
    start = this->cursor;
    if (this->cursor < this->length && this->source[this->cursor] == '-')
        ++this->cursor;
    if (this->cursor >= this->length)
        goto invalid;
    if (this->source[this->cursor] == '0') {
        ++this->cursor;
    } else {
        if (this->source[this->cursor] < '1' || this->source[this->cursor] > '9')
            goto invalid;
        while (this->cursor < this->length && this->source[this->cursor] >= '0' &&
               this->source[this->cursor] <= '9')
            ++this->cursor;
    }
    if (this->cursor < this->length && this->source[this->cursor] == '.') {
        ++this->cursor;
        if (this->cursor >= this->length || this->source[this->cursor] < '0' ||
            this->source[this->cursor] > '9')
            goto invalid;
        while (this->cursor < this->length && this->source[this->cursor] >= '0' &&
               this->source[this->cursor] <= '9')
            ++this->cursor;
    }
    if (this->cursor < this->length &&
        (this->source[this->cursor] == 'e' || this->source[this->cursor] == 'E')) {
        ++this->cursor;
        if (this->cursor < this->length &&
            (this->source[this->cursor] == '+' || this->source[this->cursor] == '-'))
            ++this->cursor;
        if (this->cursor >= this->length || this->source[this->cursor] < '0' ||
            this->source[this->cursor] > '9')
            goto invalid;
        while (this->cursor < this->length && this->source[this->cursor] >= '0' &&
               this->source[this->cursor] <= '9')
            ++this->cursor;
    }
    return pkgtool_json_add_token(this, PKGTOOL_JSON_TYPE_NUMBER, parent, start, this->cursor,
                                  this->cursor - start, output);
invalid:
    return pkgtool_json_set_error(this, PKGTOOL_JSON_ERROR_SYNTAX, "invalid JSON number", start);
}

static inline int pkgtool_json_parse_value(struct pkgtool_json *this, size_t parent, size_t depth,
                                           size_t *output);

/**
 * @brief Parses one JSON object into a token subtree.
 *
 * @param this JSON interpreter object.
 * @param parent Parent token index.
 * @param depth Current recursion depth.
 * @param output Output object token index.
 *
 * @return Returns 0 on success; -1 on syntax, depth or capacity failure.
 */
static inline int pkgtool_json_parse_object(struct pkgtool_json *this, size_t parent, size_t depth,
                                            size_t *output) {
    size_t object_index;
    size_t pairs = 0U;
    if (this == NULL || output == NULL)
        return -1;
    ++this->cursor;
    if (pkgtool_json_add_token(this, PKGTOOL_JSON_TYPE_OBJECT, parent, this->cursor - 1U,
                               this->cursor - 1U, 0U, &object_index) != 0)
        return -1;
    (void)pkgtool_json_skip_space(this);
    if (this->cursor < this->length && this->source[this->cursor] == '}') {
        ++this->cursor;
        this->token_end[object_index] = this->cursor;
        *output = object_index;
        return 0;
    }
    for (;;) {
        size_t key_index;
        size_t value_index;
        if (pkgtool_json_parse_string_token(this, object_index, &key_index) != 0)
            return -1;
        (void)key_index;
        (void)pkgtool_json_skip_space(this);
        if (this->cursor >= this->length || this->source[this->cursor] != ':')
            return pkgtool_json_set_error(this, PKGTOOL_JSON_ERROR_SYNTAX,
                                          "expected ':' after JSON key", this->cursor);
        ++this->cursor;
        (void)pkgtool_json_skip_space(this);
        if (pkgtool_json_parse_value(this, object_index, depth + 1U, &value_index) != 0)
            return -1;
        (void)value_index;
        ++pairs;
        (void)pkgtool_json_skip_space(this);
        if (this->cursor < this->length && this->source[this->cursor] == '}') {
            ++this->cursor;
            this->token_end[object_index] = this->cursor;
            this->token_size[object_index] = pairs;
            *output = object_index;
            return 0;
        }
        if (this->cursor >= this->length || this->source[this->cursor] != ',')
            return pkgtool_json_set_error(this, PKGTOOL_JSON_ERROR_SYNTAX,
                                          "expected ',' in JSON object", this->cursor);
        ++this->cursor;
        (void)pkgtool_json_skip_space(this);
    }
}

/**
 * @brief Parses one JSON array into a token subtree.
 *
 * @param this JSON interpreter object.
 * @param parent Parent token index.
 * @param depth Current recursion depth.
 * @param output Output array token index.
 *
 * @return Returns 0 on success; -1 on syntax, depth or capacity failure.
 */
static inline int pkgtool_json_parse_array(struct pkgtool_json *this, size_t parent, size_t depth,
                                           size_t *output) {
    size_t array_index;
    size_t count = 0U;
    if (this == NULL || output == NULL)
        return -1;
    ++this->cursor;
    if (pkgtool_json_add_token(this, PKGTOOL_JSON_TYPE_ARRAY, parent, this->cursor - 1U,
                               this->cursor - 1U, 0U, &array_index) != 0)
        return -1;
    (void)pkgtool_json_skip_space(this);
    if (this->cursor < this->length && this->source[this->cursor] == ']') {
        ++this->cursor;
        this->token_end[array_index] = this->cursor;
        *output = array_index;
        return 0;
    }
    for (;;) {
        size_t value_index;
        if (pkgtool_json_parse_value(this, array_index, depth + 1U, &value_index) != 0)
            return -1;
        (void)value_index;
        ++count;
        (void)pkgtool_json_skip_space(this);
        if (this->cursor < this->length && this->source[this->cursor] == ']') {
            ++this->cursor;
            this->token_end[array_index] = this->cursor;
            this->token_size[array_index] = count;
            *output = array_index;
            return 0;
        }
        if (this->cursor >= this->length || this->source[this->cursor] != ',')
            return pkgtool_json_set_error(this, PKGTOOL_JSON_ERROR_SYNTAX,
                                          "expected ',' in JSON array", this->cursor);
        ++this->cursor;
        (void)pkgtool_json_skip_space(this);
    }
}

/**
 * @brief Parses one JSON value into a token subtree.
 *
 * @param this JSON interpreter object.
 * @param parent Parent token index.
 * @param depth Current recursion depth.
 * @param output Output token index.
 *
 * @return Returns 0 on success; -1 on syntax, depth or capacity failure.
 */
static inline int pkgtool_json_parse_value(struct pkgtool_json *this, size_t parent, size_t depth,
                                           size_t *output) {
    size_t start;
    if (this == NULL || output == NULL)
        return -1;
    if (depth > 64U)
        return pkgtool_json_set_error(this, PKGTOOL_JSON_ERROR_DEPTH, "JSON nesting limit exceeded",
                                      this->cursor);
    (void)pkgtool_json_skip_space(this);
    if (this->cursor >= this->length)
        return pkgtool_json_set_error(this, PKGTOOL_JSON_ERROR_SYNTAX, "unexpected JSON end",
                                      this->cursor);
    start = this->cursor;
    switch (this->source[this->cursor]) {
    case '{':
        return pkgtool_json_parse_object(this, parent, depth, output);
    case '[':
        return pkgtool_json_parse_array(this, parent, depth, output);
    case '"':
        return pkgtool_json_parse_string_token(this, parent, output);
    case 't':
        if (this->length - this->cursor >= 4U &&
            memcmp(this->source + this->cursor, "true", 4U) == 0) {
            this->cursor += 4U;
            return pkgtool_json_add_token(this, PKGTOOL_JSON_TYPE_TRUE, parent, start, this->cursor,
                                          1U, output);
        }
        break;
    case 'f':
        if (this->length - this->cursor >= 5U &&
            memcmp(this->source + this->cursor, "false", 5U) == 0) {
            this->cursor += 5U;
            return pkgtool_json_add_token(this, PKGTOOL_JSON_TYPE_FALSE, parent, start,
                                          this->cursor, 1U, output);
        }
        break;
    case 'n':
        if (this->length - this->cursor >= 4U &&
            memcmp(this->source + this->cursor, "null", 4U) == 0) {
            this->cursor += 4U;
            return pkgtool_json_add_token(this, PKGTOOL_JSON_TYPE_NULL, parent, start, this->cursor,
                                          1U, output);
        }
        break;
    default:
        if (this->source[this->cursor] == '-' ||
            (this->source[this->cursor] >= '0' && this->source[this->cursor] <= '9'))
            return pkgtool_json_parse_number_token(this, parent, output);
        break;
    }
    return pkgtool_json_set_error(this, PKGTOOL_JSON_ERROR_SYNTAX, "invalid JSON value", start);
}

/**
 * @brief Parses the complete bound JSON source into tokens.
 *
 * @param this Initialized JSON interpreter object.
 *
 * @return Returns 0 on success; -1 on malformed JSON or capacity/depth failure.
 */
static inline int pkgtool_json_parse(struct pkgtool_json *this) {
    size_t root;
    if (this == NULL || this->source == NULL)
        return -1;
    this->cursor = 0U;
    this->token_count = 0U;
    this->error_code = PKGTOOL_JSON_ERROR_NONE;
    this->error_offset = 0U;
    this->error_message[0] = '\0';
    if (pkgtool_json_parse_value(this, SIZE_MAX, 0U, &root) != 0 || root != 0U)
        return -1;
    (void)pkgtool_json_skip_space(this);
    if (this->cursor != this->length)
        return pkgtool_json_set_error(this, PKGTOOL_JSON_ERROR_SYNTAX,
                                      "trailing data after JSON value", this->cursor);
    return 0;
}

/**
 * @brief Returns the number of interpreted tokens.
 *
 * @param this JSON interpreter object.
 *
 * @return Returns token count or 0 for invalid input.
 */
static inline size_t pkgtool_json_token_count(const struct pkgtool_json *this) {
    return this == NULL ? 0U : this->token_count;
}

/**
 * @brief Returns one token type.
 *
 * @param this JSON interpreter object.
 * @param index Token index.
 *
 * @return Returns a token type or 0 for an invalid index.
 */
static inline int pkgtool_json_token_type(const struct pkgtool_json *this, size_t index) {
    return this == NULL || index >= this->token_count ? 0 : (int)this->token_type[index];
}

/**
 * @brief Returns one token parent index.
 *
 * @param this JSON interpreter object.
 * @param index Token index.
 *
 * @return Returns parent index, SIZE_MAX for root, or SIZE_MAX on invalid input.
 */
static inline size_t pkgtool_json_token_parent(const struct pkgtool_json *this, size_t index) {
    return this == NULL || index >= this->token_count ? SIZE_MAX : this->token_parent[index];
}

/**
 * @brief Returns one token's raw start offset.
 *
 * @param this JSON interpreter object.
 * @param index Token index.
 *
 * @return Returns source offset or 0 for invalid input.
 */
static inline size_t pkgtool_json_token_start(const struct pkgtool_json *this, size_t index) {
    return this == NULL || index >= this->token_count ? 0U : this->token_start[index];
}

/**
 * @brief Returns one token's raw end offset.
 *
 * @param this JSON interpreter object.
 * @param index Token index.
 *
 * @return Returns exclusive source offset or 0 for invalid input.
 */
static inline size_t pkgtool_json_token_end(const struct pkgtool_json *this, size_t index) {
    return this == NULL || index >= this->token_count ? 0U : this->token_end[index];
}

/**
 * @brief Returns one token's type-specific size.
 *
 * @param this JSON interpreter object.
 * @param index Token index.
 *
 * @return Returns child count, raw character count or 0 for invalid input.
 */
static inline size_t pkgtool_json_token_size(const struct pkgtool_json *this, size_t index) {
    return this == NULL || index >= this->token_count ? 0U : this->token_size[index];
}

/**
 * @brief Returns one token's raw source pointer.
 *
 * @param this JSON interpreter object.
 * @param index Token index.
 *
 * @return Returns a borrowed pointer or NULL for invalid input.
 */
static inline const char *pkgtool_json_token_text(const struct pkgtool_json *this, size_t index) {
    if (this == NULL || index >= this->token_count)
        return NULL;
    return this->source + this->token_start[index];
}

/**
 * @brief Returns the current parser error code.
 *
 * @param this JSON interpreter object.
 *
 * @return Returns a stable error code.
 */
static inline int pkgtool_json_error(const struct pkgtool_json *this) {
    return this == NULL ? PKGTOOL_JSON_ERROR_ARGUMENT : this->error_code;
}

/**
 * @brief Returns the current parser error source offset.
 *
 * @param this JSON interpreter object.
 *
 * @return Returns source offset or 0 for invalid input.
 */
static inline size_t pkgtool_json_error_offset(const struct pkgtool_json *this) {
    return this == NULL ? 0U : this->error_offset;
}

/**
 * @brief Returns the current parser error message.
 *
 * @param this JSON interpreter object.
 *
 * @return Returns a borrowed message or an empty string.
 */
static inline const char *pkgtool_json_error_message(const struct pkgtool_json *this) {
    return this == NULL ? "" : this->error_message;
}

/**
 * @brief Appends one UTF-8 codepoint to a bounded output buffer.
 *
 * @param this JSON interpreter object.
 * @param output Output buffer.
 * @param capacity Output capacity.
 * @param length Current output length.
 * @param codepoint Unicode codepoint.
 *
 * @return Returns 0 on success; -1 on invalid codepoint or insufficient capacity.
 */
static inline int pkgtool_json_append_utf8(struct pkgtool_json *this, char *output, size_t capacity,
                                           size_t *length, uint32_t codepoint) {
    size_t needed;
    (void)this;
    if (output == NULL || length == NULL)
        return -1;
    needed = codepoint <= 0x7fU ? 1U : codepoint <= 0x7ffU ? 2U
           : codepoint <= 0xffffU ? 3U : codepoint <= 0x10ffffU ? 4U : 0U;
    if (needed == 0U || *length + needed > capacity)
        return -1;
    if (needed == 1U) {
        output[(*length)++] = (char)codepoint;
    } else if (needed == 2U) {
        output[(*length)++] = (char)(0xc0U | (codepoint >> 6U));
        output[(*length)++] = (char)(0x80U | (codepoint & 0x3fU));
    } else if (needed == 3U) {
        output[(*length)++] = (char)(0xe0U | (codepoint >> 12U));
        output[(*length)++] = (char)(0x80U | ((codepoint >> 6U) & 0x3fU));
        output[(*length)++] = (char)(0x80U | (codepoint & 0x3fU));
    } else {
        output[(*length)++] = (char)(0xf0U | (codepoint >> 18U));
        output[(*length)++] = (char)(0x80U | ((codepoint >> 12U) & 0x3fU));
        output[(*length)++] = (char)(0x80U | ((codepoint >> 6U) & 0x3fU));
        output[(*length)++] = (char)(0x80U | (codepoint & 0x3fU));
    }
    return 0;
}

/**
 * @brief Decodes one source character or escape from a JSON string token.
 *
 * @param this JSON interpreter object.
 * @param token_index String token index.
 * @param position Decoded-source cursor inside the raw token.
 * @param output Four-byte UTF-8 output buffer.
 * @param output_length Number of output bytes.
 *
 * @return Returns 0 on success; -1 for invalid token or escape.
 */
static inline int pkgtool_json_decode_next(struct pkgtool_json *this, size_t token_index,
                                           size_t *position, char output[4],
                                           size_t *output_length) {
    size_t current;
    unsigned char value;
    if (this == NULL || position == NULL || output == NULL || output_length == NULL ||
        token_index >= this->token_count || this->token_type[token_index] != PKGTOOL_JSON_TYPE_STRING)
        return -1;
    current = this->token_start[token_index] + *position;
    if (current >= this->token_end[token_index])
        return 1;
    value = (unsigned char)this->source[current++];
    if (value != '\\') {
        output[0] = (char)value;
        *output_length = 1U;
        *position = current - this->token_start[token_index];
        return 0;
    }
    if (current >= this->token_end[token_index])
        return -1;
    value = (unsigned char)this->source[current++];
    switch (value) {
    case '"': output[0] = '"'; break;
    case '\\': output[0] = '\\'; break;
    case '/': output[0] = '/'; break;
    case 'b': output[0] = '\b'; break;
    case 'f': output[0] = '\f'; break;
    case 'n': output[0] = '\n'; break;
    case 'r': output[0] = '\r'; break;
    case 't': output[0] = '\t'; break;
    case 'u': {
        uint32_t codepoint;
        size_t saved_cursor = this->cursor;
        this->cursor = current;
        if (pkgtool_json_parse_hex4(this, &codepoint) != 0) {
            this->cursor = saved_cursor;
            return -1;
        }
        current = this->cursor;
        this->cursor = saved_cursor;
        if (codepoint >= 0xd800U && codepoint <= 0xdbffU) {
            uint32_t low;
            if (current + 6U > this->token_end[token_index] ||
                this->source[current] != '\\' || this->source[current + 1U] != 'u')
                return -1;
            this->cursor = current + 2U;
            if (pkgtool_json_parse_hex4(this, &low) != 0 ||
                low < 0xdc00U || low > 0xdfffU) {
                this->cursor = saved_cursor;
                return -1;
            }
            current = this->cursor;
            this->cursor = saved_cursor;
            codepoint = 0x10000U + ((codepoint - 0xd800U) << 10U) +
                        (low - 0xdc00U);
        }
        *output_length = 0U;
        if (pkgtool_json_append_utf8(this, output, 4U, output_length, codepoint) != 0)
            return -1;
        *position = current - this->token_start[token_index];
        return 0;
    }
    default:
        return -1;
    }
    *output_length = 1U;
    *position = current - this->token_start[token_index];
    return 0;
}

/**
 * @brief Compares one JSON string token with a UTF-8 C string after escape decoding.
 *
 * @param this JSON interpreter object.
 * @param token_index String token index.
 * @param expected Expected UTF-8 string.
 *
 * @return Returns 1 when equal; 0 when different or invalid.
 */
static inline int pkgtool_json_string_equals(struct pkgtool_json *this, size_t token_index,
                                             const char *expected) {
    size_t position = 0U;
    size_t expected_index = 0U;
    if (this == NULL || expected == NULL)
        return 0;
    for (;;) {
        char decoded[4];
        size_t decoded_length;
        int result = pkgtool_json_decode_next(this, token_index, &position, decoded,
                                              &decoded_length);
        if (result == 1)
            return expected[expected_index] == '\0';
        if (result != 0)
            return 0;
        if (expected_index + decoded_length > strlen(expected))
            return 0;
        if (memcmp(decoded, expected + expected_index, decoded_length) != 0)
            return 0;
        expected_index += decoded_length;
    }
}

/**
 * @brief Copies and decodes one JSON string token into a bounded C string.
 *
 * @param this JSON interpreter object.
 * @param token_index String token index.
 * @param output Destination buffer.
 * @param capacity Destination capacity including terminating NUL.
 *
 * @return Returns 0 on success; -1 for invalid token, escape or insufficient capacity.
 */
static inline int pkgtool_json_string_copy(struct pkgtool_json *this, size_t token_index,
                                           char *output, size_t capacity) {
    size_t position = 0U;
    size_t length = 0U;
    if (this == NULL || output == NULL || capacity == 0U ||
        token_index >= this->token_count || this->token_type[token_index] != PKGTOOL_JSON_TYPE_STRING)
        return -1;
    for (;;) {
        char decoded[4];
        size_t decoded_length;
        int result = pkgtool_json_decode_next(this, token_index, &position, decoded,
                                              &decoded_length);
        if (result == 1)
            break;
        if (result != 0 || length + decoded_length >= capacity)
            return -1;
        memcpy(output + length, decoded, decoded_length);
        length += decoded_length;
    }
    output[length] = '\0';
    return 0;
}

/**
 * @brief Finds one direct object member by decoded key.
 *
 * @param this JSON interpreter object.
 * @param object_index Object token index.
 * @param key Member key.
 * @param output Output value token index.
 *
 * @return Returns 0 when found; -1 when absent or invalid.
 */
static inline int pkgtool_json_object_get(struct pkgtool_json *this, size_t object_index,
                                          const char *key, size_t *output) {
    size_t index;
    if (this == NULL || key == NULL || output == NULL || object_index >= this->token_count ||
        this->token_type[object_index] != PKGTOOL_JSON_TYPE_OBJECT)
        return -1;
    for (index = 0U; index < this->token_count; ++index) {
        if (this->token_parent[index] == object_index &&
            this->token_type[index] == PKGTOOL_JSON_TYPE_STRING &&
            pkgtool_json_string_equals(this, index, key)) {
            if (index + 1U >= this->token_count || this->token_parent[index + 1U] != object_index)
                return -1;
            *output = index + 1U;
            return 0;
        }
    }
    return -1;
}

/**
 * @brief Reads one JSON number token as signed 64-bit integer.
 *
 * @param this JSON interpreter object.
 * @param token_index Number token index.
 * @param output Integer output.
 *
 * @return Returns 0 on success; -1 for invalid token or conversion failure.
 */
static inline int pkgtool_json_integer(struct pkgtool_json *this, size_t token_index,
                                       int64_t *output) {
    char buffer[64];
    char *end = NULL;
    long long value;
    size_t length;
    if (this == NULL || output == NULL || token_index >= this->token_count ||
        this->token_type[token_index] != PKGTOOL_JSON_TYPE_NUMBER)
        return -1;
    length = this->token_end[token_index] - this->token_start[token_index];
    if (length == 0U || length >= sizeof(buffer))
        return -1;
    memcpy(buffer, this->source + this->token_start[token_index], length);
    buffer[length] = '\0';
    errno = 0;
    value = strtoll(buffer, &end, 10);
    if (errno == ERANGE || end == buffer || *end != '\0')
        return -1;
    *output = (int64_t)value;
    return 0;
}

/**
 * @brief Reads one JSON true/false token as boolean.
 *
 * @param this JSON interpreter object.
 * @param token_index Token index.
 * @param output Boolean output.
 *
 * @return Returns 0 on success; -1 for invalid token type.
 */
static inline int pkgtool_json_boolean(struct pkgtool_json *this, size_t token_index, int *output) {
    if (this == NULL || output == NULL || token_index >= this->token_count)
        return -1;
    if (this->token_type[token_index] == PKGTOOL_JSON_TYPE_TRUE) {
        *output = 1;
        return 0;
    }
    if (this->token_type[token_index] == PKGTOOL_JSON_TYPE_FALSE) {
        *output = 0;
        return 0;
    }
    return -1;
}

#endif
