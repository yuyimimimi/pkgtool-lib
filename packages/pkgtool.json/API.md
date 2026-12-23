# pkgtool.json API

## Purpose

Implements a bounded, allocation-free JSON token interpreter. It stores source
spans and parent relationships rather than building an object tree.

## Limits and ownership

```text
maximum tokens: PKGTOOL_JSON_MAX_TOKENS (default 512)
maximum nesting during parse: 64
dynamic allocation: none
source ownership: caller-owned and borrowed
```

The source buffer must remain alive while any token text or decoded string is
being read.

## Lifecycle

```c
struct pkgtool_json json;
int pkgtool_json_init(
    struct pkgtool_json *this, const char *source, size_t length);
int pkgtool_json_parse(struct pkgtool_json *this);
int pkgtool_json_reset(struct pkgtool_json *this);
```

`init` binds input without parsing. `parse` clears previous token state and
validates one complete JSON value. `reset` removes the source binding and all
tokens.

## Tokens

```text
PKGTOOL_JSON_TYPE_OBJECT
PKGTOOL_JSON_TYPE_ARRAY
PKGTOOL_JSON_TYPE_STRING
PKGTOOL_JSON_TYPE_NUMBER
PKGTOOL_JSON_TYPE_TRUE
PKGTOOL_JSON_TYPE_FALSE
PKGTOOL_JSON_TYPE_NULL
```

Accessors:

```c
size_t pkgtool_json_token_count(...);
int pkgtool_json_token_type(..., size_t index);
size_t pkgtool_json_token_parent(..., size_t index);
size_t pkgtool_json_token_start(..., size_t index);
size_t pkgtool_json_token_end(..., size_t index);
size_t pkgtool_json_token_size(..., size_t index);
const char *pkgtool_json_token_text(..., size_t index);
```

For containers, `token_size` is the direct child count. For strings/numbers it
is the raw source span size. `token_text` points into the original source and is
not NUL-terminated.

## Value access

```c
int pkgtool_json_object_get(
    struct pkgtool_json *, size_t object_index,
    const char *key, size_t *output);
int pkgtool_json_string_copy(
    struct pkgtool_json *, size_t token_index,
    char *output, size_t capacity);
int pkgtool_json_string_equals(
    struct pkgtool_json *, size_t token_index, const char *expected);
int pkgtool_json_integer(
    struct pkgtool_json *, size_t token_index, int64_t *output);
int pkgtool_json_boolean(
    struct pkgtool_json *, size_t token_index, int *output);
```

String copy decodes escapes and UTF-8 surrogate pairs into a bounded C string.
Integer conversion accepts only signed decimal JSON number tokens representable
by `int64_t`.

## Errors

```text
PKGTOOL_JSON_ERROR_NONE
PKGTOOL_JSON_ERROR_ARGUMENT
PKGTOOL_JSON_ERROR_SYNTAX
PKGTOOL_JSON_ERROR_CAPACITY
PKGTOOL_JSON_ERROR_DEPTH
PKGTOOL_JSON_ERROR_TYPE
PKGTOOL_JSON_ERROR_RANGE
```

Read the first error with:

```c
int pkgtool_json_error(const struct pkgtool_json *);
size_t pkgtool_json_error_offset(const struct pkgtool_json *);
const char *pkgtool_json_error_message(const struct pkgtool_json *);
```

Errors are fail-closed and preserve the first failure.

## Minimal caller

```c
struct pkgtool_json json;
size_t port_token = 0U;
int64_t port = 0;
if (pkgtool_json_init(&json, body, body_size) == 0 &&
    pkgtool_json_parse(&json) == 0 &&
    pkgtool_json_object_get(&json, 0U, "port", &port_token) == 0 &&
    pkgtool_json_integer(&json, port_token, &port) == 0) {
    /* use port */
}
```

## Concurrency

Separate objects may be parsed concurrently. One object is mutable and requires
external synchronization if shared.

## Verification

```text
pkgtool_json_smoke: PASS
HTTP structured JSON request decoding: PASS
```
