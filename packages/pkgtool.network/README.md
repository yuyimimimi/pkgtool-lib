# pkgtool.network

This file introduces the platform-neutral TCP/UDP subsystem, its source layout,
build boundary and generated Gen2 installation mirror.

The package exposes a platform-neutral object-oriented network communication
contract. The current implementation provides the Linux compatibility profile.

## CPU affinity

TCP client workers, UDP workers and the listener/accepted epoll reactor can bind
to a zero-based logical CPU index:

```text
pkgtool_network_TCP_connection_bind_cpu
pkgtool_network_TCP_listener_bind_cpu
pkgtool_network_UDP_bind_cpu
```

The CPU must be present in the process affinity mask. TCP client and UDP bindings
use their borrowed worker slot. Listener and accepted connections share the
network instance's epoll reactor, so either listener or accepted-connection
binding applies to that reactor thread. The API therefore expresses reactor
affinity for server transport rather than one thread per socket.

## Configuration and documents

- `config/pkgtool_network_config.h`: manual `CONFIG_*` configuration.
  A future Kconfig generator can replace this header at the same path.
- `document/`: package architecture and design evidence.

## Object headers

Each header defines exactly one structure:

```text
thread_slot.h        struct thread_slot
thread_pool.h        struct thread_pool
connection_slot.h    struct connection_slot
connection_pool.h    struct connection_pool
network_config.h     struct network_config
connection_record.h  struct connection_record
listener_record.h    struct listener_record
datagram_record.h    struct datagram_record
network_write_block.h struct network_write_block
network_reactor.h    struct network_reactor
network.h            struct network
network_subsystem.h  struct network_subsystem
```

Every object operation is named `<structure>_<operation>`, is `static inline`,
and receives a pointer to that structure as its first parameter. Fields are
accessed through matching get and set functions outside each structure's own
accessor implementation.

Every function has the same documentation structure: purpose, every parameter,
return value, and success/failure/boundary behavior. Runtime callback adapters
(`thread_pool_worker_entry`, `network_receive`, `network_accept`, and
`network_subsystem_event_entry`) use the `void *this` ABI required by pthread/task
or event dispatch and immediately convert that pointer to the documented object
type.

Each structure owns its constructor/destructor and exposes field access through
get/set functions. Every function comment states the purpose, every parameter,
the return path, and relevant success/failure/boundary conditions.

The source file only creates the package singleton and forwards the public
interface to `network_subsystem` methods. The exported subsystem interface is declared in
`include/pkgtool_network_port_0.1.0.h`:

```c
int pkgtool_network_init(void);
void pkgtool_network_release(void);
struct listener_record *pkgtool_network_TCP_request_listen(...);
int pkgtool_network_TCP_release_listener(struct listener_record *listener);
struct connection_record *pkgtool_network_TCP_request_connect(...);
int pkgtool_network_TCP_send(struct connection_record *connection, ...);
void *pkgtool_network_TCP_connection_owner_context(
    struct connection_record *connection);
int pkgtool_network_TCP_connection_set_owner_context(
    struct connection_record *connection, void *context);
int pkgtool_network_TCP_release_connection(struct connection_record *connection);
size_t pkgtool_network_TCP_connection_count(void);
size_t pkgtool_network_TCP_listener_count(void);

struct datagram_record *pkgtool_network_UDP_request_bind(...);
struct datagram_record *pkgtool_network_UDP_request_connect(...);
int pkgtool_network_UDP_send(struct datagram_record *datagram, ...);
int pkgtool_network_UDP_release(struct datagram_record *datagram);
size_t pkgtool_network_UDP_count(void);

struct connection_record *pkgtool_network_TCP_connection_first(void);
struct connection_record *pkgtool_network_TCP_connection_next(
    struct connection_record *connection);
struct connection_record *pkgtool_network_TCP_connection_find(const char *name);
struct listener_record *pkgtool_network_TCP_listener_first(void);
struct listener_record *pkgtool_network_TCP_listener_next(
    struct listener_record *listener);
struct listener_record *pkgtool_network_TCP_listener_find(const char *name);
struct datagram_record *pkgtool_network_UDP_first(void);
struct datagram_record *pkgtool_network_UDP_next(
    struct datagram_record *datagram);
struct datagram_record *pkgtool_network_UDP_find(const char *name);

size_t pkgtool_network_debug_worker_count(void);
size_t pkgtool_network_debug_leased_worker_count(void);
size_t pkgtool_network_debug_callback_count(void);
int pkgtool_network_debug_check(void);
```

TCP resources follow the same pool protocol as slab allocation:

```text
request(..., handler, context) -> internal resource pointer -> operation -> release
```

Clients receive raw internal resource pointers and must call only the subsystem
operations. `PKGTOOL_NETWORK_ACCEPTED=0` delivers a new server-side connection,
`PKGTOOL_NETWORK_CONNECTED=1` reports the client connection,
`PKGTOOL_NETWORK_DATA=2` carries received bytes, and
`PKGTOOL_NETWORK_DISCONNECTED=3` reports closure.

`pkgtool_network_init` creates worker, connection and buffer pools plus one
epoll/eventfd reactor from `config/pkgtool_network_config.h`;
`pkgtool_network_release` stops and reclaims them.
Every TCP listen/connect request binds its own handler and context. Connections
accepted by a listener inherit that listener's handler/context, so independent
modules can own independent connections without replacing a process-wide callback.

Traversal APIs expose manager linked lists directly for trusted diagnostics. Name
lookup returns the first matching record; names are labels and are not enforced as
unique keys. State queries expose active, connected and closing flags.
`debug_check` validates list lengths, manager counters and connection-pool occupancy
without mutating state.

```c
struct listener_record *listener;
struct connection_record *connection;

listener = pkgtool_network_TCP_request_listen(
    "127.0.0.1", 0U, 16, "server", server_event, server_context, NULL);
connection = pkgtool_network_TCP_request_connect(
    "127.0.0.1", port, "client", client_event, client_context);
pkgtool_network_TCP_send(connection, "ping", 4U, NULL);

pkgtool_network_TCP_release_connection(connection);
pkgtool_network_TCP_release_listener(listener);
```

## Implementation

- Persistent pthread worker objects dispatched as raw pool slot pointers.
- Connected socket slots with close-once ownership.
- TCP client connect.
- TCP listener registered directly in the epoll reactor.
- Accepted nonblocking sockets registered in one level-triggered epoll reactor.
- `TCP_NODELAY` enabled on every connected/accepted TCP socket.
- One borrowed opaque owner-context pointer per connection for upper protocol
  routing without scanning a server session list.
- Per-connection write FIFO, EPOLLOUT flushing and monotonic timeout deadlines.
- Blocking client receive/send plus reactor accepted/connected/data/disconnected
  callbacks.
- UDP bind/connect records, poll-driven datagram receive and send/sendto.
- Explicit object initialization and release.

The owner context is never dereferenced by `pkgtool.network`. The upper layer
must keep it alive until it clears the pointer and must synchronize access when
it can be changed outside the network callback thread.

Accepted `TCP_send` copies bytes into the server-owned write FIFO and returns
after enqueue. The server allows at most 8 MiB queued per connection; exceeding
that limit returns `-1` with `errno=ENOBUFS`. This removes worker-per-connection
from transport capacity, but still requires response-stream continuation for
arbitrarily large slow-client downloads.

The implementation uses ordinary object composition and avoids fixed addresses,
hand-computed offsets, magic-header routing and hidden slot-array topology.

Gen2 `data/libraries/pkgtool.network` is a generated installation mirror.

