# pkgtool.network API

## Purpose

Owns the reusable TCP/UDP transport subsystem: worker slots, connection slots,
epoll reactors, listeners, accepted connections, client connections and UDP
records.

The current implementation profile is Linux. Returned record pointers are opaque
capabilities. Callers must use subsystem operations and never dereference private
layouts.

## Lifecycle

```c
int pkgtool_network_init(void);
void pkgtool_network_release(void);
```

`init` creates worker, connection and buffer pools from
`config/pkgtool_network_config.h`. `release` stops workers and reclaims all
resources still owned by the subsystem.

## TCP callback ABI

```c
void handler(
    void *context,
    int event,
    struct connection_record *connection,
    const void *data,
    size_t data_size,
    int system_error);
```

Event numbers:

```text
PKGTOOL_NETWORK_ACCEPTED       = 0
PKGTOOL_NETWORK_CONNECTED      = 1
PKGTOOL_NETWORK_DATA           = 2
PKGTOOL_NETWORK_DISCONNECTED   = 3
```

Every listen/connect request binds its own handler and context. Accepted
connections inherit the listener callback/context.

## TCP listeners

```c
struct listener_record *pkgtool_network_TCP_request_listen(
    const char *bind_address,
    uint16_t port,
    int backlog,
    const char *name,
    handler,
    void *handler_context,
    uint16_t *out_port);

int pkgtool_network_TCP_release_listener(
    struct listener_record *listener);
```

`bind_address=""` selects a wildcard address. `port=0` requests an OS-assigned
port. `backlog` must be positive. The listener fd is registered directly in the
network epoll reactor.

## TCP clients and send

```c
struct connection_record *pkgtool_network_TCP_request_connect(
    const char *host, uint16_t port, const char *name,
    handler, void *handler_context);

int pkgtool_network_TCP_send(
    struct connection_record *connection,
    const void *data, size_t size, size_t *out_sent);

int pkgtool_network_TCP_release_connection(
    struct connection_record *connection);
```

Accepted `send` copies into a server-owned FIFO and returns after enqueue.
Default FIFO limit is 8 MiB; overflow returns `-1/ENOBUFS`. Release is
single-use and invalidates the pointer.

## TCP configuration

```c
int pkgtool_network_TCP_connection_bind_cpu(
    struct connection_record *, size_t cpu);
int pkgtool_network_TCP_connection_cpu_affinity(
    struct connection_record *);
int pkgtool_network_TCP_connection_set_timeout(
    struct connection_record *, uint32_t timeout_ms);
int pkgtool_network_TCP_connection_timeout(
    struct connection_record *);
void *pkgtool_network_TCP_connection_owner_context(
    struct connection_record *);
int pkgtool_network_TCP_connection_set_owner_context(
    struct connection_record *, void *context);
```

Provider or listener owner context is borrowed and never dereferenced by
`pkgtool.network`. The upper protocol must synchronize access and clear the
pointer before destroying the context.

## UDP

```c
struct datagram_record *pkgtool_network_UDP_request_bind(...);
struct datagram_record *pkgtool_network_UDP_request_connect(...);
int pkgtool_network_UDP_send(...);
int pkgtool_network_UDP_bind_cpu(...);
int pkgtool_network_UDP_cpu_affinity(...);
int pkgtool_network_UDP_release(...);
size_t pkgtool_network_UDP_count(void);
```

`request_bind` receives source address/port in the handler.
`request_connect` establishes a default peer but preserves datagram semantics.
One `send` call maps to one datagram.

## Enumeration and state

```c
struct connection_record *pkgtool_network_TCP_connection_first(void);
struct connection_record *pkgtool_network_TCP_connection_next(...);
struct connection_record *pkgtool_network_TCP_connection_find(const char *name);
const char *pkgtool_network_TCP_connection_name(...);
int pkgtool_network_TCP_connection_active(...);
int pkgtool_network_TCP_connection_closing(...);

struct listener_record *pkgtool_network_TCP_listener_first(void);
struct listener_record *pkgtool_network_TCP_listener_next(...);
struct listener_record *pkgtool_network_TCP_listener_find(const char *name);
const char *pkgtool_network_TCP_listener_name(...);
int pkgtool_network_TCP_listener_closing(...);

struct datagram_record *pkgtool_network_UDP_first(void);
struct datagram_record *pkgtool_network_UDP_next(...);
struct datagram_record *pkgtool_network_UDP_find(const char *name);
const char *pkgtool_network_UDP_name(...);
int pkgtool_network_UDP_active(...);
int pkgtool_network_UDP_connected(...);
int pkgtool_network_UDP_closing(...);
```

Returned names and records are borrowed. Name lookup returns the first match;
names are labels and not unique keys. Do not release records during traversal.

## Counts and diagnostics

```c
size_t pkgtool_network_TCP_connection_count(void);
size_t pkgtool_network_TCP_listener_count(void);
size_t pkgtool_network_UDP_count(void);
size_t pkgtool_network_debug_worker_count(void);
size_t pkgtool_network_debug_leased_worker_count(void);
size_t pkgtool_network_debug_callback_count(void);
int pkgtool_network_debug_check(void);
```

`debug_check` validates counters, lists and pool occupancy without mutation.

## Errors and concurrency

```text
EINVAL    invalid arguments or closed handle
ENOENT    missing lookup target or resource
ENOBUFS   per-connection send FIFO limit exceeded
ECONN...  socket connection failures
ETIMEDOUT deadline expiry
EIO       internal/socket operation failure
```

Listener and accepted sockets share one epoll reactor. TCP client and UDP
records use borrowed worker slots. Callbacks run on reactor or worker threads;
do not block them with long CPU work.

Handle release waits for callback quiescence where required. Do not assume that
release can be called concurrently with another operation on the same record.

## Minimal caller

```c
pkgtool_network_init();
uint16_t port = 0U;
struct listener_record *listener =
    pkgtool_network_TCP_request_listen(
        "127.0.0.1", 0U, 16, "smoke",
        event_handler, context, &port);
struct connection_record *client =
    pkgtool_network_TCP_request_connect(
        "127.0.0.1", port, "client",
        event_handler, context);
pkgtool_network_TCP_send(client, "ping", 4U, NULL);
pkgtool_network_TCP_release_connection(client);
pkgtool_network_TCP_release_listener(listener);
pkgtool_network_release();
```

## Verification

```text
pkgtool_network_smoke: PASS
HTTP/HTTPS/HTTP2 integration tests pass through this transport
network sanitizer and TSan coverage is part of the native matrix
```
