# pkgtool.http

本文件说明 `pkgtool.http` 头文件库的 provider 对象、support contracts、注册
ABI、handler 生命周期和内部对象边界。

面向应用开发者的精简 API、参数编码、字段规则和完整示例见
[API.md](API.md)。本 README 继续保留包结构与内部对象边界说明。

临时文件分片缓存已作为内部头文件库实现。权威设计见：

```text
PROJECT-NOTES/学习资料/67-HTTP临时文件分片缓存.md
```

`include/http_file_pool.h` 和 `include/http_file.h` 提供固定块临时文件、可配置
多级页表、memory/file slab、随机页面换出和独立文件句柄。它们是 HTTP 网络文件
传输的实现基础。`http_server` 内嵌一个文件池，并把文件能力通过字段规则和
`http_server_request_file` 暴露给应用；完整用户语义写入 `API.md`。

## Package form

```text
packageType: object-repository
provider root: include/http_server.h
support contracts: 13 header-only ABI objects
source files: 0
```

`pkgtool.http` 不生成静态库对象。全部对象方法使用 `static inline`。
`include/http_server.h` 是 manager/provider 使用的 server 实现根，不作为业务
应用直接持有 server 的入口。其他 `include/*.h` 被显式分类为 `kind=support`
contracts，分别拥有自己的单头文件对象；它们不包含进程级全局实例。
内部仍按对象拆分 Request、Response、Route、Message、Server、Connection、
Exchange 和 TLS，每个定义结构体的头文件只定义一个结构体。

## Temporary file cache

```c
#include "http_file_pool.h"

struct http_file_pool pool;
struct http_file *file;

http_file_pool_init_config(
    &pool, "/tmp", 8192U,
    16U * 1024U * 1024U,
    256U * 1024U * 1024U,
    3U);

file = http_file_pool_request_file(&pool, "upload.bin.part");
http_file_write(file, 0U, block_data, 8192U, NULL);
http_file_read(file, 8192U, block_output, 8192U, NULL);
logical_size = http_file_get_size(file);
allocated_size = http_file_get_allocated_size(file);
http_file_pool_release_file(&pool, file);
http_file_pool_release(&pool);
```

不变量：

```text
table block and data block use one configured fixed size
all page tables stay resident in memory
only leaf BLOCK entries carry MEMORY/FILE location
file request allocates no root page table
zero-only sparse writes allocate no table or data block
writes prefer MEMORY and fall back to FILE without eviction
page-table expansion is the only automatic eviction trigger
reads of FILE pages do not swap them in
ordinary read/write provides byte offsets on top of block I/O
logical size and allocated footprint are separate APIs
pool mutex protects file list, slabs, page trees and random state
```

详细设计、失败事务和测试矩阵见 67 号工程手册。

## HTTP file transfer

```text
request_fields data_type=http_file
  -> framework copies raw request body into one server-owned file
  -> marks the file read-only
  -> passes struct http_file * through argv.data
  -> releases it after handler completion

response_fields data_type=http_file
  -> response structure contains one struct http_file *
  -> framework only reads it
  -> streams logical file content as application/octet-stream
  -> calls end_handler after send succeeds or fails
  -> user decides whether to release or retain the user-owned file
```

Server cache configuration:

```text
http_server_set_file_block_size
http_server_set_file_memory_cache_size
http_server_set_file_cache_size
http_server_set_file_table_levels
http_server_set_file_upload_limit
```

User-owned file APIs:

```text
http_server_request_file
http_server_release_file
http_file_read / http_file_write
http_file_get_size / http_file_get_allocated_size
```

After headers are complete, file routes stream each incoming network chunk directly
into the request `http_file`. `Content-Length` is checked against
`http_server_get_file_upload_limit`; oversized uploads return 413 before any body
file is created. This path bypasses the ordinary 2 MiB request-body buffer.

## HTTP cookie field

`include/http_cookie.h` defines one self-owning `char *` collection:

```text
key=value; key=value
```

Public operations manipulate pairs directly through that string:

```text
http_cookie_get / has / get_at / count
http_cookie_set / remove / clear
http_cookie_get_value / set_value
```

Request schema:

```text
data_type=cookie, request_source=COOKIE
```

The handler receives one framework-owned `struct http_cookie *`. The framework
parses the complete Cookie header lazily and releases the object after handler
completion.

Response schema:

```text
data_type=cookie
response structure field type: struct http_cookie *
```

Cookie response fields are omitted from JSON. Each pair is emitted as one
`Set-Cookie` header. CR/LF and invalid key separators are rejected.

## Response headers, CORS and request IDs

`include/http_header.h` is a self-owning response-header collection:

```text
X-Pkgtool-Test: yes\r\n
Content-Type: application/vnd.pkgtool+json\r\n
```

`response_fields` may contain one `data_type=http_header` pointer alongside
ordinary JSON fields. Cookie and header metadata are excluded from JSON.
Content-Length, Connection, Date, Transfer-Encoding and X-Request-Id are protected;
Content-Type is applied as the single effective response type.

CORS is an injected policy provider:

```text
http_server_set_cors_policy(server, http_cors_callback, &cors)
```

`struct http_cors` supplies an origin allow-list, methods, request headers,
exposed headers, credentials and preflight max-age. OPTIONS preflight can be
answered with 204 without registering a normal route.

Every connection receives an automatic `X-Request-Id` header. A logger callback
can be injected with `http_server_set_log_callback`.

Every final response also receives a framework-generated RFC 7231 `Date` header.
`Date` is protected from business-header overrides just like `Content-Length`,
`Connection` and `Transfer-Encoding`.

Common redirect/status reason phrases include 202, 206, 301, 302, 303, 304, 307,
308, 409, 415, 422, 429, 502 and 503.

File responses automatically support one byte range:

```text
bytes=start-end
bytes=start-
bytes=-suffix
```

Valid ranges return 206 with Content-Range and Accept-Ranges; unsatisfiable ranges
return 416 with `Content-Range: bytes */size`. Multiple ranges are currently
ignored and the full file is returned.

If a handler sets an `ETag` response header, GET/HEAD requests with matching
`If-None-Match` return 304 with no body. Weak tags and comma-separated lists are
supported; conditional 304 takes precedence over Range.

## Sequential keep-alive

`http_exchange` now contains connection/session state plus one reusable
`http_request_context`. HTTP/1.1 requests default to keep-alive; HTTP/1.0 requires
`Connection: keep-alive`. `Connection: close` and the configured maximum request
count force closure.

After each response and deferred cleanup, request state is reset while
`network_connection` and the TLS session remain alive. Pipelining and multiple
complete requests in one receive chunk remain unsupported. Chunked request bodies
are supported and are described below.

## Path parameters

Route templates support full-segment captures:

```text
/api/projects/{project}/environment/{environment}
```

Request field rules use `request_source=PATH`. Exact routes win over templates;
more literal segments make a template more specific. Numeric and string scalar
binding is supported.

Additional route modes:

```text
/static/*    one non-empty segment, captured as "*"
/api/**      zero or more trailing segments, captured as "**"
REGEX        explicit POSIX ERE, captured as "0".."n"
```

Priority is exact, template, wildcard (`*` before `**`), then regex. Regex routes
are compiled at registration and must match the complete request path.

## Multipart requests

`request_source=MULTIPART` binds text fields directly to `char*` or ordinary
scalar arguments. File parts use `data_type=http_part`; the framework-owned part
exposes field name, filename, content type and a read-only `http_file`. Routes
with file parts stream the aggregate body into the temporary file pool and parse
it in bounded chunks. Text-only multipart requests remain within the normal
memory body limit.

## Route deadline, body limits and cancellation

Registration ABI v3 adds `path_mode`, `request_timeout_ms` and
`request_body_limit`. A route timeout overrides the server's
`http_server_set_request_timeout_ms` setting. Body limits are intersected with
the server's memory or file-upload ceiling.

Each request owns a `http_request_control`, borrowed through
`pkgtool_http_status`. Handlers can poll `pkgtool_http_status_is_cancelled` or
wait with `http_request_control_wait`. Client disconnect, HTTP/2 RST_STREAM and
force stop propagate cancellation. Expired deadlines send 504 with a frozen
response; late handler output is discarded safely.

## Concurrency baseline

Accepted TCP connections now enter one level-triggered epoll reactor and no longer
rent a worker thread. The epoll reactor also owns listener accept. The default
worker pool is 16 threads for blocking TCP clients and UDP; network connection capacity and HTTP active exchanges
remain 128. The application smoke test runs 96 real loopback requests concurrently.

This is no longer worker-per-connection. Ordinary HTTP handlers execute on a
bounded server-owned pool (4 workers, 256 queued jobs); reactor parsing and other
accepted connections continue while a handler is slow. Queue saturation returns
503. Accepted writes use an 8 MiB per-connection FIFO followed by EPOLLOUT.
Multi-reactor sharding and asynchronous large-file continuations remain future
work.

Handler jobs and route `argv` descriptors use fixed inline/free-list storage on
the hot path. HTTP/1 request headers/body storage grows geometrically up to the
configured limit and is reused by keep-alive connections; bodyless HTTP/2 streams
never allocate it. Normal route responses transfer the serializer buffer into the
exchange instead of copying through a fixed 4 MiB temporary.

Connected and accepted TCP sockets enable `TCP_NODELAY`. This removes the
40–44 ms Nagle/delayed-ACK stall caused by small response header/body writes.
Exact routes use an owner/method/path open-addressing index, so template lookup
only scans parameterized routes. HTTP/1 memory responses up to 16 KiB combine
their generated headers and body into one transport block; file, chunked and
large responses retain streaming paths.

Run the opt-in Release loopback benchmark with:

```bash
cmake -S . -B /tmp/pkgtool-http-release -DCMAKE_BUILD_TYPE=Release
cmake --build /tmp/pkgtool-http-release -j2 --target pkgtool_http_benchmark
/tmp/pkgtool-http-release/packages/pkgtool.http/pkgtool_http_benchmark 8 2000 64
```

This harness is not part of ctest. Results depend on CPU, kernel and load
generator; record the command and exact build type with any reported number.

For an external `wrk` comparison against libevent `evhttp` and Node.js built-in
HTTP, including identical response headers and an optional CPU-handler
workload, see [benchmarks/README.md](benchmarks/README.md). Those baselines are
optional benchmark dependencies only.

## Chunked requests

The HTTP/1.1 request side supports `Transfer-Encoding: chunked`, including split
size/data/CRLF boundaries, chunk extensions and ignored trailers. Normal bodies are
decoded into the bounded request buffer; file routes write decoded chunk data
directly to `http_file`. Transfer-Encoding and Content-Length are mutually exclusive.

Malformed chunk framing returns 400; decoded body-limit violations return 413; and
file-cache write failure returns 500. If non-empty bytes follow the final empty
trailer in the same receive chunk, the current response is completed with
`Connection: close` instead of silently discarding the extra bytes.

HTTP/1.1 body requests may use `Expect: 100-continue`. After route selection and
declared-size validation, the server emits the interim response and waits for the
body. Unsupported expectations return 417 and close the connection.

## HTTPS

HTTPS is a transport adapter around the existing HTTP server:

```text
http_server
  owns http_tls_context / SSL_CTX

http_exchange
  owns http_tls_session / SSL / memory BIOs

encrypted socket bytes
  -> http_tls_session
  -> plaintext HTTP parser
```

Minimal configuration:

```c
http_server_enable_tls(
    &server,
    "/etc/pkgtool/fullchain.pem",
    "/etc/pkgtool/private-key.pem");
```

Certificate paths are copied as configuration and loaded by `start`; invalid
files fail before listener startup. TLS 1.2 is the minimum, TLS 1.3 is accepted,
and compression/renegotiation are disabled where OpenSSL supports those options.
ALPN advertises `http/1.1` by default. Calling `http_server_enable_http2` after
TLS configuration adds `h2`; no HTTP/2 bytes can enter the HTTP/1 parser.
Plaintext h2c prior knowledge uses the separate
`http_server_enable_http2_cleartext` API; no HTTP/1 Upgrade or sniffing is
implemented.

HTTP and HTTPS share routes, handler ABI, keep-alive, chunked requests,
`http_file`, CORS, request IDs and cleanup. TLS session allocation or handshake
and record failures use a fail-closed reactor deadline rather than leaving a
half-open connection.

Current extension boundary:

```text
not implemented:
  mTLS
  SNI multi-certificate
  certificate hot reload
  ACME
  OCSP / CRL
```

Detailed ownership, handshake state machine, deployment modes and troubleshooting:

```text
PROJECT-NOTES/学习资料/68-HTTPS服务器接入与TLS架构.md
```

## HTTP/2 provider

The runtime now separates accepted transport state from HTTP stream state:

```text
http_session
  server / network connection / TLS session / protocol / active exchange

http_exchange
  session / stream_id / request context / response
```

HTTP/1.1 keeps one active exchange per session. Enabled HTTP/2 sessions allocate
one exchange per client stream and share the same route/handler registry.

The built-in provider is opt-in:

```c
http_server_enable_tls(&server, certificate, private_key);
http_server_enable_http2(&server);
```

For one dedicated plaintext prior-knowledge listener:

```c
http_server_enable_http2_cleartext(&server);
```

Implemented wire behavior:

```text
connection preface / SETTINGS / PING / GOAWAY / RST_STREAM
WINDOW_UPDATE / DATA / HEADERS / CONTINUATION dispatch
stream state table and signed send-window accounting
HPACK integer, static table, dynamic table, raw string and Huffman codec
decoded HTTP/2 header fields -> shared structured request binder
HPACK response HEADERS plus flow-controlled DATA
GET / POST / HEAD and schema-bound JSON routes
request and response receive/send window replenishment
request_fields=http_file streaming upload over DATA
request trailers and ready-stream FIFO
HTTP/2 response trailers through response_fields=http_trailer
HTTP/1.1 response trailers through opt-in chunked framing
asynchronous handlers outside the reactor through a bounded worker pool
extended CONNECT with raw WebSocket DATA tunneling
server push through PUSH_PROMISE and synthetic GET dispatch
h2c prior knowledge
connection/stream errors -> GOAWAY or RST_STREAM
```

HTTP/2 extended CONNECT routes are registered before `start` with a copied
path/protocol pair. The callback receives OPEN, borrowed DATA and CLOSE events;
`http_server_extended_connect_send()` writes DATA on the same stream. This is a
raw tunnel, so an application implementing WebSocket is responsible for RFC 6455
opcodes, masking, fragmentation and close payloads.

A normal route handler can call
`http_server_request_push(server, exchange, "/asset.css")` before returning. The server
sends PUSH_PROMISE, then dispatches the promised path as a synthetic GET through
the shared route registry. A peer `SETTINGS_ENABLE_PUSH=0` skips the push without
failing the parent response. Only one push request per parent response is
currently supported.

Current limitations:

```text
ordinary non-file request bodies are bounded by the existing 2 MiB memory limit
handlers execute on the bounded worker pool, not one thread per request
one requested server push per parent response
extended CONNECT WebSocket mode tunnels bytes without RFC 6455 framing
no browser-specific exhaustive acceptance matrix yet
```

When HTTP/2 is not explicitly enabled, ALPN still advertises only `http/1.1` and
an h2-only client fails closed.

Implementation order and required invariants:

```text
PROJECT-NOTES/学习资料/69-HTTP2架构预埋与Session-Stream拆分.md
```

## Public model

用户只引用：

```c
#include "http_server.h"
```

公共对象直接是具体服务器类型，对象本体由调用者提供：

```c
struct http_server server;
```

不直接使用 request parser、exchange、server connection、TLS session、
Content-Length 或 JSON/form 解码接口。

## Lifecycle

```c
struct http_server server;

if (http_server_init(&server, "main") != 0)
    return -1;

http_server_set_bind_address(&server, "0.0.0.0");
http_server_set_port(&server, 15080);

http_server_register(&server, &home_registration);
http_server_register(&server, &login_registration);

http_server_start(&server, NULL);

http_server_stop(&server);
/* or, from a control thread:
 * http_server_stop_force(&server);
 */
http_server_release(&server);
```

配置 setter 在 start 前使用。路由在 start 前后都可以注册。stop 后路由保留，
可以再次 start。`http_server_init/release` 只管理对象状态，不管理对象本体；
调用者负责栈、静态区或自行分配的堆内存生命周期。

`http_server_stop` is graceful and rejects active exchanges. The explicit
`http_server_stop_force` operation is for process shutdown or configuration
reload: it stops accept first, closes idle and active TCP/TLS connections, joins
receive workers, resolves framework request files and deferred end hooks, and
only then returns. It must be called from a control thread; it cannot preempt a
handler that never returns.

生命周期统一规则：

```text
caller-owned object      -> <object>_init / <object>_release
parsed input object      -> <object>_init / <object>_release
response builder         -> <object>_init / <object>_release
transient value object   -> caller-owned stack/embedded value
```

`http_server`、`http_route`、`http_exchange`、`http_tls_context` 和
`http_tls_session` 都遵循这条边界；`pkgtool_http_message` 的源报文是借用值，
其 `init/release` 只清理内联解析状态。内部值节点不会伪装成全局生命周期对象。

## Object header contract

每个对象头只有一个顶层结构体定义，文件名与结构体名对应。普通操作必须：

```text
static inline
<struct_name>_<operation>
struct <struct_name> * 或 const struct <struct_name> * 作为首参
```

HTTP 包内不存在 `<object>_create`、`<object>_destroy` 或返回新对象的
`<object>_parse` 工厂。所有普通操作和生命周期函数都以对象指针为首参，由调用者
提供对象本体。线程/系统 ABI 适配器使用 `<object>_*_callback`。字段的跨对象
访问必须经过 get/set，禁止直接读取其它对象的布局。

`internal/server/config/pkgtool_http_server_config.h` 是宏配置头，不定义对象，
因此不参与“一文件一结构体”门禁。

## Registration

```c
struct pkgtool_http_registration registration;

pkgtool_http_registration_init(
    &registration,
    "POST",
    "/api/login",
    login_requests,
    login_responses,
    sizeof(struct login_response),
    login_handler,
    login_end);

http_server_register(server, &registration);
```

请求与响应规则都以：

```c
{ 0 }
```

结束。注册期间深拷贝 method、path、规则和规则字符串。

## Handler ABI

```c
void *handler(
    int argc,
    struct pkgtool_http_argument argv[],
    int *response_count,
    struct pkgtool_http_status *status);
```

`argc` 是扁平化参数数：单记录请求为 request field count；JSON 顶层对象数组按
记录平铺，`argc = request field count × record count`。`argv` 对每条记录重复
request fields 顺序，由框架持有并且只读。标量在 `data` 中保存
64 位值表示；数组、`char[]` 和 `char*` 在 `data` 中保存指针，在 `length`
中保存数量或 NUL 前字节数。

`status` 由框架初始化并持有，默认 `200`。遵循“约定优于配置”，普通成功
handler 不设置；需要业务化 `401/403/404` 时调用
`pkgtool_http_status_set_code(status, code)`。

handler 返回 malloc 兼容结构体。`response_count`：

```text
< 0  invalid
0    NULL, output []
1    one structure, output {}
> 1  contiguous structure array, output [{...}]
```

框架通过注册的 `end_handler(original_pointer)` 清理返回值。只要返回值非 NULL，
无论序列化成功或失败，都恰好调用一次。

## Field descriptors

支持普通 C 标量、对应 `T[]` 数组，以及唯一指针类型 `char*`。

响应结构字段：

```text
普通 C 结构体，无 8 字节对齐要求
无响应字段时 response_fields 可为 NULL、response_struct_size 可为 0
非 NULL rule 数组以 {0} 结束
标量 length = 0
数值数组 length = 元素数量
char[] / char* length = 包含 NUL 的最大扫描容量
```

## Internal object segmentation

```text
http_server
  owns lifecycle state, listener, route mappings, active exchanges,
  one connection-reaper queue/worker, file pool and TLS context

pkgtool_http_runtime
  owns shared per-translation-unit route head and server subsystem

pkgtool_http_status
  framework-owned handler response-status override

http_request_control
  request-scoped deadline and cancellation signal borrowed by status

http_multipart_form / http_part
  parsed form collection and read-only text/file parts

pkgtool_http_message_request
  owns parsed request state; borrows the raw request bytes

pkgtool_http_message_response
  owns ordered response entries and serialized buffer

pkgtool_http_message_route
  owns one deep-copied route registration

http_route
  owns one logical inbound route mapping; not an outbound connection

http_session
  owns one accepted TCP/TLS connection, protocol family and active stream index

http_exchange
  owns one HTTP stream/transaction request context

http_server_cleanup_job
  one queued borrowed network-connection release request

http_tls_context
  owns reusable server TLS configuration

http_tls_session
  owns one accepted TLS session and is referenced by http_session
```

内部 message/server 保留对象分割，但不再形成公共包边界。

Lifecycle is one explicit state machine:

```text
STOPPED -> STARTING -> RUNNING -> STOPPING -> STOPPED
```

Only `RUNNING` admits exchanges and keeps a connection reusable. Graceful stop
requires no active exchange; forced stop changes `RUNNING` to `STOPPING`, closes
the listener and all exchanges, drains the cleanup queue, joins the single
cleanup worker, then returns to `STOPPED`. This replaces the previous
`bool started` plus one detached release thread per disconnect.
State changes use compare-and-transition operations that name both the expected
and next state; there is no unrestricted lifecycle setter.

`http_session` is now the accepted TCP/TLS connection and owns TLS/protocol
state. `http_exchange` is one HTTP stream/transaction. Current HTTP/1.1 keeps one
active exchange per session; the split exists so a future HTTP/2 provider can
attach multiple concurrent stream exchanges to the same session without moving
TLS or connection ownership into the request layer.

## Dependencies

```text
pkgtool.network
pkgtool.json
pthread
OpenSSL SSL + Crypto
```

network/message/system-subsystem runtime 由 `http_server_init/release` 进行内部引用管理。
用户不需要单独初始化或释放它们。

由于这是头文件库，运行时静态状态按翻译单元实例化。一个 server 的初始化、全部
操作和释放必须由同一个编译单元完成，或者由更高层组合根保证该边界。网络连接、
TLS 和线程资源仍然进入系统 ABI。

## Verification

```text
strict object-header classification: 0 violations
HTTP strict object-header tests: 19 / 19 PASS
native ctest: 32 / 32 PASS
HTTP/2 frame parser split-boundary smoke: PASS
HTTP/2 SETTINGS/stream/connection/error smoke: PASS
HTTP/2 HPACK RFC/vector/dynamic-table/Huffman smoke: PASS
HTTP/2 structured request binder smoke: PASS
ordinary C response layout without 8-byte alignment: PASS
NULL request/response field-rule arrays and zero struct size: PASS
HTTP/2 TLS ALPN GET/POST/schema/flow-control loopback: PASS
HTTP/2 2.2 MiB request_fields=http_file upload: PASS
HTTP/2 request trailers and 413 stream isolation: PASS
HTTP/2 low-level and schema-bound response trailers: PASS
HTTP/1.1 in-memory response trailers over chunked framing: PASS
HTTP/1.1 file response trailers over chunked framing: PASS
HTTP/1.0 trailer fallback to Content-Length: PASS
HTTP/1.1 chunked trailer response keep-alive reuse: PASS
HTTP/2 multiplex-ready FIFO: PASS
HTTP/2 async handler pool isolation and restart: PASS
HTTP/2 extended CONNECT raw WebSocket tunnel: PASS
HTTP/2 PUSH_PROMISE parent/pushed responses: PASS
HTTP/2 peer ENABLE_PUSH=0 parent fallback: PASS
h2c prior-knowledge smoke: PASS
Node built-in HTTP/2 independent client GET/POST/trailer interop: PASS
ALPN h1 / mixed fallback / h2-only fail-closed: PASS
ALPN wire-list lifetime under ASan: PASS
96 simultaneous loopback HTTP requests: PASS
10 MiB streamed file response through 8 MiB FIFO: PASS
reactor keep-alive idle timeout: PASS
network + HTTP/2 + HTTPS + multipart/routing + application/async ASan + UBSan: 16 / 16 PASS
network + HTTP/2 + HTTPS + multipart/routing + application/async TSan: 16 / 16 PASS
GCC -fanalyzer -Werror focused targets: PASS
subsystems:check: 17 packages PASS
pkgtool.http policy-check: ok=true, headersOnly=true, sourceFileCount=0
Gen2 backend: 231 tests, 231 PASS, 0 skipped, 0 failed
Gen2 frontend: 179 / 179 PASS; production build 141 modules
Gen3 frontend: 212 / 212 PASS; production build 204 modules
Latest Release benchmark, 64 routes, 8 clients x 20,000 requests:
20,010 req/s. The earlier 1/4/8/16-client matrix is retained in
`PROJECT-NOTES/学习资料/64-HTTP请求解析与响应构建.md`.
```
