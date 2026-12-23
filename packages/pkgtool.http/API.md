# pkgtool.http Provider API 手册

> 应用接口边界：业务应用应包含
> `http_server_manager.h`，通过
> `pkgtool_http_server_create(config)`、按名称的 server 操作和后续连接槽位
> 使用 HTTP。完整 `http_server.h` 是 provider/manager 实现接口，不是业务
> 应用持有 server 的入口。`http_file`、cookie、header、multipart part 等
> 直接对象接口仍可按头文件方式使用。

本文件说明 `pkgtool.http@0.1.0` 的 provider 实现接口。内部 request parser、
route registry、connection、exchange 和 TLS session 不属于业务用户接口；
provider 实现访问器不得发布为应用 API。

临时文件池已内嵌到 `http_server`。用户可以通过 `http_file` 请求/响应字段接收
或发送文件，也可以主动申请临时文件。完整缓存语义见
`PROJECT-NOTES/学习资料/67-HTTP临时文件分片缓存.md`。

### Support contract 分类

包头文件不是单一“public 或 private”二分。`pkgtool.http` 当前使用三类接口：

```text
provider root
  pkgtool_http_port_0.1.0 -> include/http_server.h

support contracts (kind=support, group=provider)
  13 个 header-only caller-owned/handle ABI 对象

implementation-private
  runtime/message/server/storage/TLS/HTTP2/handler-pool headers
```

13 个 support contracts：

```text
pkgtool_http_argument_contract_0.1.0
pkgtool_http_field_rule_contract_0.1.0
pkgtool_http_registration_contract_0.1.0
pkgtool_http_status_contract_0.1.0
pkgtool_http_cookie_contract_0.1.0
pkgtool_http_cors_contract_0.1.0
pkgtool_http_file_contract_0.1.0
pkgtool_http_file_pool_contract_0.1.0
pkgtool_http_header_contract_0.1.0
pkgtool_http_multipart_form_contract_0.1.0
pkgtool_http_part_contract_0.1.0
pkgtool_http_request_control_contract_0.1.0
pkgtool_http_extended_connect_registration_contract_0.1.0
```

它们只描述 `static inline` 值对象、调用方持有对象或框架签发句柄的操作 ABI，
不拥有进程级生命周期，不是第二个全局能力根。`pkgtool.http.manager` 对这 13 个
support interfaces 与 provider server root 都有显式 `requires` 边。manifest
检查要求每个 support 对象恰好拥有一个 `kind=support` interface 和一个
`support-header` 文件；支持对象不得声明 `global_instance` 或 `entryFunction`。

当前稳定接口快照：

```text
provider server access: private implementation graph behind pkgtool.http.manager
application server access: no server pointer; config-only create by unique name
support contracts: 13 header-only ABI objects, no process-global lifecycle
registration ABI: 3
route modes: EXACT / TEMPLATE / WILDCARD / REGEX
request formats: query / form / JSON / cookie / header / path / multipart
body modes: memory / chunked / raw http_file / multipart http_part
handler execution: bounded asynchronous worker pool
request control: route/server deadline + cooperative cancellation
transports: HTTP/1.0, HTTP/1.1, HTTPS, HTTP/2 ALPN, h2c prior knowledge
responses: JSON, files, cookies, headers and HTTP/2/HTTP1.1 trailers
```

## 目录

1. [引入方式](#1-引入方式)
2. [最小完整示例](#2-最小完整示例)
3. [对象生命周期](#3-对象生命周期)
4. [HTTP 服务器 API](#4-http-服务器-api)
5. [路由注册 API](#5-路由注册-api)
6. [请求字段规则](#6-请求字段规则)
7. [Handler ABI](#7-handler-abi)
8. [响应字段规则](#8-响应字段规则)
9. [状态码与失败行为](#9-状态码与失败行为)
10. [默认限制](#10-默认限制)
11. [协议边界](#11-协议边界)
12. [用户 API 清单](#12-用户-api-清单)

## 1. 引入方式

Manager 私有实现和 provider 测试使用完整服务器头：

```c
#include "http_server.h"
```

业务应用注册路由时使用 manager 公共头：

```c
#include "http_server_manager.h"
```

依赖为：

```text
pkgtool.network
pkgtool.json
pthread
OpenSSL SSL + Crypto
```

当前包使用 C11 和 POSIX/Linux 运行环境。

## 2. 最小完整示例

```c
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "http_server.h"

struct ping_response {
    int64_t code;
    char message[32];
};

static void *ping_handler(
    int argc,
    struct pkgtool_http_argument argv[],
    int *response_count,
    struct pkgtool_http_status *status) 
{
    struct ping_response *response;
    (void)argc;
    (void)argv;
    (void)status;

    response = calloc(1U, sizeof(*response));
    if (response == NULL)
        return NULL;

    response->code = 200;
    memcpy(response->message, "pong", sizeof("pong"));
    *response_count = 1;
    return response;
}

static int ping_end(void *response) {
    free(response);
    return 0;
}

int prepare_http_server(struct http_server *server, uint16_t *out_port) {
    static const struct pkgtool_http_field_rule response_fields[] = {
        {
            "code",
            "long long",
            NULL,
            offsetof(struct ping_response, code),
            0U,
            0U
        },
        {
            "message",
            "char[]",
            NULL,
            offsetof(struct ping_response, message),
            sizeof(((struct ping_response *)0)->message),
            0U
        },
        {0}
    };
    struct pkgtool_http_registration registration;
    if (server == NULL)
        return -1;

    if (http_server_init(server, "example-http") != 0)
        return -1;

    if (http_server_set_bind_address(server, "127.0.0.1") != 0 ||
        http_server_set_port(server, 0U) != 0 ||
        pkgtool_http_registration_init(
            &registration,
            "GET",
            "/api/ping",
            NULL,
            response_fields,
            sizeof(struct ping_response),
            ping_handler,
            ping_end) != 0 ||
        http_server_register(server, &registration) != 0 ||
        http_server_start(server, out_port) != 0) {
        (void)http_server_release(server);
        return -1;
    }

    /*
     * server 由后台网络 reactor 与必要的 worker 驱动。
     * 关闭时先 stop，再 release。
     */
    return 0;
}
```

调用者先定义对象本体，再把地址交给库：

```c
struct http_server server;
uint16_t port;

if (prepare_http_server(&server, &port) != 0)
    return -1;

/* 使用期间 server 必须保持存活。 */
(void)http_server_release(&server);
```

无论 `struct http_server` 位于栈、静态存储区还是调用者自行分配的堆内存，
`http_server_init` 和 `http_server_release` 都不会分配或释放对象本体。

该规则是机器可检查的接口语法，不是命名偏好：

```text
<struct>_init     生命周期开始，第一个参数为 struct 指针
<struct>_release  生命周期结束，第一个参数为 struct 指针
<struct>_get_*    只读字段/状态访问
<struct>_set_*    写入字段/状态
```

HTTP 包不提供 `create/destroy` 或返回新对象本体的 `parse` 工厂。

向 `/api/ping` 发起 `GET` 后，响应正文为：

```json
{"code":200,"message":"pong"}
```

## 3. 对象生命周期

```text
http_server_init
  -> http_server_set_* / http_server_register
  -> http_server_start
  -> http_server_stop 或 http_server_stop_force
  -> http_server_release
```

生命周期是显式状态机，不再用单个布尔值推断：

```text
STOPPED -> STARTING -> RUNNING -> STOPPING -> STOPPED
```

只有 `RUNNING` 接受新 exchange 和复用 keep-alive。`STOPPING` 期间 accept 会失败，
当前连接响应完成后不再复用。

规则：

- 调用者负责提供并保持 `struct http_server` 本体存活。
- `http_server_init` 初始化对象状态并挂接到当前翻译单元的 runtime。
- `http_server_release` 释放内部资源并解除挂接，但绝不释放对象本体。
- `release(NULL)` 或对同一对象重复 `release` 返回 `-1`，不会释放对象存储。
- bind address、port、backlog 和 TLS 配置应在 `start` 前完成。
- 路由建议在 `start` 前注册。运行中注册没有提供并发注册保护。
- `http_server_stop` 在仍有活动 exchange 时返回 `-1`；等请求结束后重试。
- `http_server_stop_force` 用于进程退出、配置重载或运维取消。它先停止
  listener，再关闭所有活动连接并等待延迟回收完成。
- `http_server_stop_force` 必须由控制线程调用，不能在 handler 或网络回调中调用。
  它不能抢占一直不返回的业务 handler。
- `stop` 后路由仍保留，可以再次 `start`。
- `release` 会尝试停止已启动服务器；若仍有活动资源而停止失败，则返回 `-1`。
- 一个 server 的初始化、操作和释放应位于同一编译单元。该库是头文件库，
  runtime 静态状态按翻译单元实例化。

## 4. HTTP 服务器 API

### 4.1 初始化与释放

```c
int http_server_init(struct http_server *this, const char *name);
int http_server_release(struct http_server *this);
```

`this` 必须指向调用者提供的对象本体。`name` 为 `NULL` 时使用
`"HTTP Server"`。对象本体可以是栈对象、静态对象或调用者自行管理的堆对象。

### 4.2 Listener 配置

```c
int http_server_set_bind_address(struct http_server *this,
                                 const char *bind_address);
int http_server_set_port(struct http_server *this, uint16_t port);
int http_server_set_backlog(struct http_server *this, int backlog);
int http_server_set_connection_timeout_ms(struct http_server *this,
                                          uint32_t timeout_ms);
int http_server_set_request_timeout_ms(struct http_server *this,
                                       uint32_t timeout_ms);
int http_server_set_keep_alive_enabled(struct http_server *this, int enabled);
int http_server_set_keep_alive_timeout_ms(struct http_server *this,
                                          uint32_t timeout_ms);
int http_server_set_max_requests_per_connection(struct http_server *this,
                                                size_t count);
```

| API | 语义 |
|---|---|
| `set_bind_address` | `NULL` 或空字符串表示通配地址；`start` 后拒绝修改 |
| `set_port` | `0` 表示由系统分配；实际端口由 `start` 写回 |
| `set_backlog` | 必须大于 `0`；`start` 后拒绝修改 |
| `set_connection_timeout_ms` | `0` 表示禁用；用于新接受的连接 |
| `set_request_timeout_ms` | 默认 handler 请求超时；`0` 表示默认不设置执行 deadline |
| `set_keep_alive_enabled` | 启用顺序连接复用；HTTP/1.1 默认开启 |
| `set_keep_alive_timeout_ms` | 请求间空闲超时；0 时回退到普通连接超时 |
| `set_max_requests_per_connection` | 达到上限的当前响应发送后关闭连接 |

### 4.3 TLS

```c
int http_server_enable_tls(
    struct http_server *this,
    const char *certificate_path,
    const char *private_key_path);
```

证书链和私钥均为 PEM 文件，在 `http_server_start` 时加载。最低 TLS 版本为
TLS 1.2。配置失败后可以修正路径并重新 `start`。

最小完整顺序：

```c
struct http_server server;

http_server_init(&server, "https-main");
http_server_enable_tls(
    &server,
    "/etc/pkgtool/fullchain.pem",
    "/etc/pkgtool/private-key.pem");
http_server_register(&server, &registration);
http_server_start(&server, NULL);
```

#### 4.3.1 HTTPS 复用范围

启用 TLS 后，HTTP 与 HTTPS 使用完全相同的：

```text
route registration
handler / end_handler ABI
JSON/form/path/cookie/header binding
Expect: 100-continue
chunked request
sequential keep-alive
http_file upload/download
Range / ETag / CORS / request logging
```

handler 不需要判断请求是否来自 HTTPS。

#### 4.3.2 证书与协议

```text
certificate: PEM certificate chain
private key: PEM private key
minimum TLS version: 1.2
TLS 1.3: allowed when negotiated
compression: disabled when supported by OpenSSL
renegotiation: disabled when supported by OpenSSL
ALPN advertised/selected before enable_http2: http/1.1 only
```

无效路径、不可读文件、PEM 解析失败或证书/私钥不匹配会使 `start` 返回 `-1`。
此时不会开放 listener，也不会进入 `RUNNING`。

私钥应由部署系统管理，推荐权限 `0600` 或 `0640`；不得提交到仓库，也不得通过
HTTP 静态文件能力暴露。

当前 ALPN 行为：

```text
默认：
  h2 + http/1.1 -> select http/1.1
  http/1.1 only -> select http/1.1
  h2 only       -> TLS handshake fails closed
  no ALPN       -> HTTP/1.1 compatibility

http_server_enable_http2 后：
  h2 + http/1.1 -> select h2
  h2 only       -> select h2
  http/1.1 only -> select http/1.1
  no ALPN       -> HTTP/1.1 compatibility
```

HTTP/2 使用显式启用，避免只在 HTTP 上运行的部署无意改变 ALPN：

```c
http_server_enable_tls(&server, certificate_path, private_key_path);
http_server_enable_http2(&server);
```

`http_server_enable_http2` 必须在启用 TLS 后、`start` 前调用，重复调用是幂等
成功。未启用的服务器不会宣告 `h2`，也不会让 HTTP/2 bytes 进入 HTTP/1 parser。

纯明文 h2c prior knowledge 使用独立入口：

```c
http_server_enable_http2_cleartext(&server);
```

它与 TLS 互斥；启用后 plaintext server 只接受先发送 HTTP/2 connection preface
的客户端，不实现 HTTP/1.1 Upgrade，也不做同端口协议嗅探。

#### 4.3.3 HTTP/2 handler 并发与扩展流

HTTP/1 和 HTTP/2 的普通业务 handler 不再在 reactor 回调中同步执行。每个 server
拥有一个固定 worker pool：

```text
worker threads                 4
queued jobs                    256
timeout/empty queue            condition variable wait
queue full or pool stopped     503 Service Unavailable
server stop                     waits for queued and active handlers
```

reactor 只完成报文解析、请求字段绑定和入队；不同请求的 handler 可以并行执行。
同一连接上的协议输出仍由 server 串行化，因此共享的 TLS/HTTP/2 response sink
不会并发写入。业务代码仍需自行保护进程级共享可变状态。

框架热路径不为每个 handler 任务单独调用 `malloc`：job 槽位在 server start 时
预分配，完成后退回 free list。常用 route 的 `argv` 描述数组使用栈内固定容量，
只有超出上限才分配堆数组。请求 body 存储按实际需要增长并由 HTTP/1 keep-alive
复用；普通响应直接转移序列化缓冲区所有权，不再先分配固定 4 MiB 临时区。
全 literal 路由使用 owner/method/path 哈希索引，模板路由只在 exact miss 后扫描。
不超过 16 KiB 的普通 HTTP/1 内存响应会把 headers 与 body 合并为一个发送块。
Exact route 使用 owner+method+path 的开放寻址索引，模板路由只扫描真正含参数的
候选。HTTP/1 小型内存响应的 headers/body 默认合并为一次 transport block；
大型响应、文件响应和 trailer/chunked 响应仍走流式路径。

Extend CONNECT / WebSocket-over-HTTP/2 使用独立注册表，并保留原始 DATA 字节：

```c
static int websocket_handler(
    void *context,
    struct http_exchange *exchange,
    enum http_extended_connect_event event,
    const void *data,
    size_t size)
{
    (void)context;
    if (event == HTTP_EXTENDED_CONNECT_OPEN)
        return 1;
    if (event == HTTP_EXTENDED_CONNECT_DATA)
        return http_server_extended_connect_send(
            (struct http_server *)context, exchange,
            data, size, 0) < 0 ? -1 : 0;
    if (event == HTTP_EXTENDED_CONNECT_CLOSE)
        return http_server_extended_connect_send(
            (struct http_server *)context, exchange,
            NULL, 0U, 1) < 0 ? -1 : 0;
    return -1;
}

struct http_extended_connect_registration registration;
http_extended_connect_registration_init(
    &registration, "/websocket", "websocket",
    websocket_handler, &server);
http_server_register_extended_connect(&server, &registration);
http_extended_connect_registration_release(&registration);
```

规则：

```text
route/protocol must be registered before start
OPEN return: 1 accept, 0 not found, -1 failure
DATA/CLOSE return: 0 success, -1 failure
DATA pointer is borrowed only during that callback
send end_stream=1 only at the normal WebSocket/HTTP close handshake
at most 8 extended CONNECT routes per server
```

当前实现是 HTTP/2 extended CONNECT 的原始字节隧道，不解析 RFC 6455 opcode、掩码、
fragment 或 WebSocket subprotocol。需要标准 WebSocket framing 时由 handler
自行实现，或后续增加 WebSocket framing 插件。

Server push 由 route handler 在发送父响应前申请：

```c
if (http_server_request_push(server, exchange, "/app.css") != 0)
    return NULL;
```

框架发送 `PUSH_PROMISE` 后，用同一路由表以合成 `GET` 请求 dispatch
`/app.css`。push 不能用于 HTTP/1；客户端 `SETTINGS_ENABLE_PUSH=0` 时请求会被
忽略，父响应仍正常完成。当前每次父响应最多申请一个 push，pushed response 与
普通 route 一样受 response schema、worker pool 和 HTTP/2 flow control 约束。

#### 4.3.4 握手和失败

Accepted connection 创建独立 TLS session，并使用 memory BIO 适配现有 epoll byte
stream。握手完成前不会向 HTTP parser 交付数据。

以下情况采用 fail-closed：

```text
TLS session allocation/init failure
invalid ClientHello or TLS record
unrecoverable SSL_do_handshake
unrecoverable SSL_read / SSL_write
HTTP response transport failure
```

失败连接不会长期保持半开状态，而是通过 reactor deadline 快速进入正常
`disconnected` 清理路径。

#### 4.3.5 部署选择

```text
单 HTTPS server
  最简单；server 自己拥有 TLS session

HTTP server :80 + HTTPS server :443
  可复用同一组 registration；适合重定向和渐进迁移

HTTPS reverse proxy -> HTTP loopback app
  适合 ACME、SNI、OCSP 和多域名；应用侧不持有 TLS session

同一端口自动嗅探 HTTP/TLS
  当前不支持，也不推荐直接塞进 HTTP parser
```

当前未实现：

```text
mTLS / client certificate
SNI multi-certificate
certificate hot reload
ACME
OCSP stapling
CRL policy
 explicit cipher-suite policy
```

完整架构、状态机、故障矩阵和扩展顺序见：

```text
PROJECT-NOTES/学习资料/68-HTTPS服务器接入与TLS架构.md
```

### 4.4 启动与停止

```c
int http_server_start(struct http_server *this, uint16_t *out_port);
int http_server_stop(struct http_server *this);
int http_server_stop_force(struct http_server *this);
```

`start`：

- 创建 listener 并开始后台接收请求。
- `out_port` 可为 `NULL`；非 `NULL` 时返回实际监听端口。
- TLS 配置存在时自动建立 TLS context。
- 失败返回 `-1`，不进入 `RUNNING` 状态。

`stop`：

- 不删除已注册路由。
- 有活动 exchange 或延迟释放任务时返回 `-1`。
- 成功后可再次调用 `start`。

`stop_force`：

- 停止 accept，然后关闭所有 TCP/TLS exchange 和空闲 keep-alive 连接。
- 释放框架拥有的请求文件；执行已经挂起的 `end_handler`。
- 等待网络 reactor、worker 和延迟回收完成后返回。
- 成功后可再次调用 `start`；路由和 server 配置保留。
- 有仍未返回的 handler 时，停止操作会等待该 handler，不能用于抢占死循环。

### 4.5 只读状态

```c
const char *http_server_get_name(struct http_server *this);
const char *http_server_get_bind_address(struct http_server *this);
uint16_t http_server_get_port(struct http_server *this);
int http_server_get_backlog(struct http_server *this);
uint32_t http_server_get_connection_timeout_ms(struct http_server *this);
uint32_t http_server_get_request_timeout_ms(struct http_server *this);
int http_server_get_keep_alive_enabled(struct http_server *this);
uint32_t http_server_get_keep_alive_timeout_ms(struct http_server *this);
size_t http_server_get_max_requests_per_connection(struct http_server *this);
bool http_server_tls_enabled(struct http_server *this);
bool http_server_http2_enabled(struct http_server *this);
size_t http_server_get_route_count(struct http_server *this);
size_t http_server_get_session_count(struct http_server *this);
size_t http_server_get_exchange_count(struct http_server *this);
int http_server_get_started(struct http_server *this);
enum http_server_lifecycle_state
http_server_get_lifecycle_state(const struct http_server *this);
size_t http_server_get_file_count(struct http_server *this);
```

这些函数只用于配置检查和诊断。不要直接访问 `struct http_server` 的实现字段。
`http_server_get_started` 是 `lifecycle_state == RUNNING` 的兼容投影。
`session_count` 表示 accepted TCP/TLS 连接数；`exchange_count` 表示活动 HTTP
stream/transaction 数。HTTP/1.1 一连接只有一个活动 exchange；启用 HTTP/2 后，
一个 session 可以拥有多个 stream exchange。

### 4.6 内嵌文件缓存

```c
int http_server_set_file_block_size(
    struct http_server *this, size_t size);
int http_server_set_file_memory_cache_size(
    struct http_server *this, size_t size);
int http_server_set_file_cache_size(
    struct http_server *this, size_t size);
int http_server_set_file_table_levels(
    struct http_server *this, uint32_t levels);
int http_server_set_file_upload_limit(
    struct http_server *this, size_t size);

size_t http_server_get_file_block_size(struct http_server *this);
size_t http_server_get_file_memory_cache_size(struct http_server *this);
size_t http_server_get_file_cache_size(struct http_server *this);
uint32_t http_server_get_file_table_levels(struct http_server *this);
size_t http_server_get_file_upload_limit(struct http_server *this);
```

setter 只在当前没有活动文件时成功；失败时旧配置保持不变。缓存目录默认为
`/tmp`，临时文件使用匿名文件语义。上传上限可在运行中修改，默认 256 MiB。

用户主动申请文件：

```c
struct http_file *file = http_server_request_file(server);

http_file_write(file, 0U, data, data_size, NULL);
http_file_read(file, 0U, output, output_size, &read_count);

logical_size = http_file_get_size(file);
allocated_size = http_file_get_allocated_size(file);
```

`http_server_request_file` 返回用户拥有生命周期的文件。用户可以：

- 在 `end_handler` 中调用 `http_server_release_file` 归还。
- 暂时不归还，保留文件句柄供后续请求或业务逻辑复用。

`http_server_release_file` 只能释放同一 server 缓存发放的文件。

### 4.7 顺序 Keep-Alive

首版 keep-alive 支持同一 TCP/TLS 连接上的顺序请求，不支持 pipelining。

协商规则：

```text
HTTP/1.1                       默认 keep-alive
HTTP/1.0                       仅显式 Connection: keep-alive
Connection: close              当前请求后关闭
达到 max requests per connection 后关闭
keep-alive 配置关闭            始终返回 Connection: close
```

响应协议版本与请求版本一致，例如 HTTP/1.1 请求返回：

```text
HTTP/1.1 200 OK
Connection: keep-alive
```

每个响应仍必须有明确的 `Content-Length`。发送完成且 deferred end_handler
执行后，框架：

```text
释放本次请求拥有的临时资源
清空 http_request_context
保留 network_connection 和 TLS session
等待同一连接的下一次输入
```

不支持：

```text
HTTP pipelining
一次网络分片中的多个完整请求
```

`http_server_stop` 仍要求活动连接退出；keep-alive 空闲连接可在 idle timeout
到期后断开，或由客户端发送 Connection: close。

### 4.8 Chunked 请求

支持：

```text
Transfer-Encoding: chunked
chunk extensions（忽略其内容）
trailers（解析并忽略）
跨多个网络分片到达的 size/data/CRLF
```

限制：

```text
Transfer-Encoding 与 Content-Length 不允许同时出现
chunk size line 最大 1023 bytes
普通 route 解码后 body 仍受 2 MiB 限制
http_file route 解码后累计大小受 file upload limit 限制
最终 0-size chunk 和空 trailer 行完成后才 dispatch
```

普通请求把分块解码到 request body buffer；`http_file` 请求在 headers 后创建文件，
每个 chunk 的 data 直接写入文件。Chunked 请求同样兼容顺序 keep-alive。

畸形 chunk size、非法 chunk CRLF 返回 `400 Bad Request`。解码后超过普通 body
或文件上传上限返回 `413 Payload Too Large`；文件缓存写入失败返回 `500`。如果
最后一个空 trailer 后同一网络分片仍有多余请求字节，当前单请求状态机仍完成本次
响应，但强制使用 `Connection: close`，避免把未消费字节误认为下一请求。

### 4.9 Expect: 100-continue

HTTP/1.1 请求带有正文且声明以下 header 时，server 在完成 route 和容量检查后发送：

```http
HTTP/1.1 100 Continue
```

客户端随后发送正文；最终响应仍按正常 Content-Length 规则返回。已知超限请求会在
发送 `100 Continue` 前直接返回 `413`。其他不支持的 expectation 返回
`417 Expectation Failed` 并关闭连接。HTTP/1.0 客户端不会收到 interim response。

## 5. 路由注册 API

```c
int http_server_register(
    struct http_server *this,
    const struct pkgtool_http_registration *registration);
```

注册结构和规则数组会在成功后深拷贝，因此注册函数返回后可以释放临时字符串和
rule 数组。重复的 method/path 会被拒绝；template/wildcard 只改变捕获名称、
匹配语义相同的 pattern 也视为重复；不同 owner/server 之间保持隔离。

### 5.1 Registration 初始化

```c
int pkgtool_http_registration_init(
    struct pkgtool_http_registration *this,
    const char *method,
    const char *path,
    const struct pkgtool_http_field_rule *request_fields,
    const struct pkgtool_http_field_rule *response_fields,
    size_t response_struct_size,
    pkgtool_http_handler handler,
    pkgtool_http_end_handler end_handler);

int pkgtool_http_registration_release(
    struct pkgtool_http_registration *this);
```

约束：

- `abi_version` 固定为 `PKGTOOL_HTTP_REGISTRATION_ABI_VERSION`，当前为 `3`。
- `reserved` 必须为 `0`。
- method 只接受大小写敏感的 `GET`、`HEAD`、`POST`、`PUT`、`PATCH`、
  `DELETE`、`OPTIONS`。
- `path_mode` 默认 `PKGTOOL_HTTP_PATH_AUTO`，自动识别 exact、`{name}` template
  和末尾 `*` / `**` wildcard；正则路由必须显式设置
  `PKGTOOL_HTTP_PATH_REGEX`。
- 精确、模板和 wildcard path 必须以 `/` 开头。regex path 是 POSIX ERE，
  必须匹配完整请求 path，且不能包含 query。
- `request_timeout_ms=0` 表示继承 `http_server_set_request_timeout_ms`；
  registration 的 timeout 非零时优先。
- `request_body_limit` 是 route 级上限；`0` 表示使用 server 全局 body/file
  upload 上限。非零值只会在全局上限内进一步收紧，不能绕过 server ceiling。
- `flags` 和 `reserved2` 必须为 `0`。
- `request_fields` 和 `response_fields` 可以为 `NULL`，表示该方向没有字段规则。
- 非 `NULL` 字段表必须提供终止项：`{0}`。
- `response_struct_size` 是响应记录步长；没有响应字段规则时可以为 `0`。
- 存在响应字段规则时，每条规则必须完整落在 `response_struct_size` 范围内。
- `response_struct_size` 和字段 offset 不要求是 8 的倍数，也不要求 `_Alignas`。
- `handler` 和 `end_handler` 都必须非 `NULL`。

`registration_release` 只清零本地描述，不释放已复制到 server 的路由。

### 5.2 Registration 路由策略

初始化后、注册前可以追加路由策略：

```c
pkgtool_http_registration_init(
    &registration, "POST", "/api/upload/**",
    upload_fields, response_fields, sizeof(struct upload_response),
    upload_handler, upload_end);

pkgtool_http_registration_set_path_mode(
    &registration, PKGTOOL_HTTP_PATH_AUTO);
pkgtool_http_registration_set_request_timeout_ms(
    &registration, 15000U);
pkgtool_http_registration_set_request_body_limit(
    &registration, 8U * 1024U * 1024U);

if (http_server_register(server, &registration) != 0)
    /* route rejected before it becomes visible */;
```

策略规则：

```text
path_mode       AUTO can infer exact/template/wildcard; regex is explicit
timeout         route value wins; zero inherits server request timeout
body limit      zero inherits; nonzero narrows the server ceiling
registration    copied before the function returns
```

路由策略不会在前端或 handler 中绕过后端能力判断。它们限制的是协议层请求资源，
不是用户授权、项目权限或文件访问权限。

## 6. 请求字段规则

```c
struct pkgtool_http_field_rule {
    const char *name;
    const char *data_type;
    const char *request_source;
    size_t offset;
    size_t length;
    uint32_t flags;
};
```

请求规则使用：

| 字段 | 请求规则语义 |
|---|---|
| `name` | query、form、JSON 成员或 header 名称 |
| `data_type` | 下表中的 C-like 类型字符串 |
| `request_source` | `AUTO`、`GET`、`QUERY`、`FORM`、`JSON`、`BODY`、`RAW_BODY`、`HEADER`、`COOKIE`、`PATH`、`MULTIPART` |
| `offset` | 必须为 `0` |
| `length` | 必须为 `0` |
| `flags` | `PKGTOOL_HTTP_FIELD_REQUIRED` 或 `PKGTOOL_HTTP_FIELD_OPTIONAL` |

`AUTO` 的选择顺序：

```text
GET / HEAD             -> query
其他无 body 请求       -> query
FORM                   -> application/x-www-form-urlencoded body
JSON                   -> JSON body
BODY                   -> 根据 Content-Type 选择 JSON 或 form
RAW_BODY               -> 完整的原始 request body，不做 Content-Type 解释
其他有 body 的请求     -> 根据 Content-Type 选择 JSON 或 form
```

`RAW_BODY` 只允许绑定到 `char*` 或 `char[]`，其 `name` 被忽略。它返回 body
的原始字节，不进行 URL 解码或 JSON 字符串反转义。`RAW_BODY` 不能与顶层 JSON
对象数组展开同时使用，因为数组展开会把 body 临时收窄到单个对象；这种组合
fail-closed 返回 `400`。需要同时解析 JSON 成员和数组时，应使用普通 `JSON`
规则，而不是 `RAW_BODY`。

支持的数据类型：

```text
char
signed char
unsigned char
short
unsigned short
int
unsigned int
long
unsigned long
long long
unsigned long long
float
double
bool

数值类型[]             数值数组
char[]                 NUL 终止字符串
char*                  字符串指针
http_file              框架创建的只读上传文件指针
http_part              multipart 普通字段或文件 part 的只读视图
cookie                 框架创建或用户持有的键值集合指针
http_header            response 结构中的自管理响应头集合
http_trailer           response 结构中的 HTTP/2 trailing header 集合（复用 struct http_header）
```

`HEADER` 规则不能使用数值数组。query/form 的重复键可绑定为数组；JSON 数组使用
`T[]`。缺失的 required 字段返回 HTTP 400；类型、范围或溢出错误同样返回 400。

可以手工填写规则，也可以使用：

```c
pkgtool_http_field_rule_set_request(
    &rule, name, data_type, request_source, required);
```

规则数组必须以全零元素结束：

```c
static const struct pkgtool_http_field_rule rules[] = {
    {"name", "char[]", "JSON", 0U, 0U, PKGTOOL_HTTP_FIELD_REQUIRED},
    {0}
};
```

有效规则数量上限默认为 256。

### 6.1 http_file 请求字段

`http_file` 请求字段把完整 raw request body 写入该 server 的内嵌文件缓存。
`request_source` 只能是 `BODY` 或 `AUTO`，声明为指针字段：

```c
{"file", "http_file", "BODY", 0U, 0U,
 PKGTOOL_HTTP_FIELD_REQUIRED}
```

handler 收到：

```text
argv[i].data    = const struct http_file * 的指针位
argv[i].length  = 文件逻辑大小
```

所有权规则：

- 文件由框架创建。
- 交给 handler 前切换为只读；用户调用 `http_file_write` 返回 `EACCES`。
- handler 返回后框架自动释放该文件，用户不得保存或主动释放。
- 一条 route 最多一个 `http_file` 请求字段。
- 同时存在的其它请求字段必须来自 `GET`、`QUERY` 或 `HEADER`。
- JSON 顶层对象数组不能与 `http_file` 请求字段组合。

文件上传在 headers 完成后直接选择 route：

```text
Content-Length <= http_server_get_file_upload_limit
  -> create http_file
  -> each network body chunk writes directly into the file
  -> ordinary 2 MiB request-body buffer is not used

Content-Length > limit
  -> no upload file allocation
  -> HTTP 413 Payload Too Large
```

### 6.2 cookie 请求字段

`cookie` 请求字段接收完整 `Cookie:` 请求头，并作为键值集合交给 handler：

```c
{"cookies", "cookie", "COOKIE", 0U, 0U,
 PKGTOOL_HTTP_FIELD_REQUIRED}
```

handler 收到：

```text
argv[i].data   = struct http_cookie *
argv[i].length = 键值对数量
```

读取键值：

```c
const char *value;
size_t value_length;

if (http_cookie_get(cookie, "session", &value, &value_length) == 1)
    /* value/value_length point directly into the owned cookie string */
```

框架创建的请求 cookie 由框架持有并在 handler 返回后自动释放。一条 route 最多
一个 `cookie` 请求字段。

### 6.3 PATH 路径参数

Route path 可以使用完整 segment 参数：

```text
/api/users/{id}
/api/projects/{project}/environment/{environment}
```

字段：

```c
{"id", "long long", "PATH", 0U, 0U,
 PKGTOOL_HTTP_FIELD_REQUIRED}

{"project", "char[]", "PATH", 0U, 0U,
 PKGTOOL_HTTP_FIELD_REQUIRED}
```

规则：

```text
参数必须占满整个 path segment
参数值至少一个字符
参数值不能包含 '/'
字符串和普通标量支持 PATH
数值数组不支持 PATH
精确 route 优先于模板 route
模板按 literal segment 数量选择更具体者
等价模板（仅参数名不同）注册时拒绝
```

路径参数作为 framework-owned、单次请求生命周期数据保存，handler 返回后释放。

### 6.4 Wildcard 与 regex 路由

`PKGTOOL_HTTP_PATH_AUTO` 下：

```text
/static/*       匹配恰好一个非空 path segment
/api/**         匹配零个或多个后续 path segments
/api/{id}       template，捕获名为 id 的单 segment
```

规则：

```text
*       只能作为完整 segment；捕获名为 "*"
**      只能作为最后一个 segment；捕获名为 "**"
{name}  捕获一个 segment
{name:*} 与 {name} 相同，显式使用 * 语法
{name:**} 捕获剩余 segments，必须位于 pattern 末尾
```

参数顺序和路径参数规则与 `{name}` 相同。`/static/*` 不匹配 `/static`，
`/api/**` 匹配 `/api`、`/api/` 和 `/api/users/1`；double wildcard 捕获
不包含开头 `/`。

正则路由示例：

```c
pkgtool_http_registration_init(
    &registration, "GET", "^/assets/([0-9]+)\\.js$",
    request_fields, response_fields, sizeof(response),
    handler, end_handler);
pkgtool_http_registration_set_path_mode(
    &registration, PKGTOOL_HTTP_PATH_REGEX);
```

regex 使用 POSIX ERE，由注册时预编译，匹配必须覆盖完整请求 path。捕获组
`1`、`2` 等作为 PATH 字段名暴露；`0` 表示完整匹配，未参与匹配的组不写入。
最多捕获 15 个子表达式，非法表达式或超限注册失败。优先级固定为：

```text
EXACT > TEMPLATE > WILDCARD(* 优先于 **) > REGEX
```

同类别按 literal segment 数、literal 字符数、注册顺序决定确定性。重复等价
pattern 注册失败；owner-scoped 删除和 server 停止不影响其它 owner。

### 6.5 multipart/form-data

请求字段使用 `request_source="MULTIPART"`。文本字段可直接声明为 `char*` 或
普通标量；文件 part 使用 `http_part`：

```c
static const struct pkgtool_http_field_rule fields[] = {
    {"title", "char*", "MULTIPART", 0U, 0U,
     PKGTOOL_HTTP_FIELD_REQUIRED},
    {"upload", "http_part", "MULTIPART", 0U, 0U,
     PKGTOOL_HTTP_FIELD_REQUIRED},
    {0}
};
```

`http_part` 提供：

```text
http_part_get_name
http_part_get_filename
http_part_get_content_type
http_part_get_content
http_part_get_size
http_part_is_file
```

最小读取示例：

```c
static void *upload_handler(
    int argc, struct pkgtool_http_argument argv[], int *response_count,
    struct pkgtool_http_status *status)
{
    const char *title;
    struct http_part *upload;
    struct http_file *content;
    char buffer[4096];
    size_t read_count = 0U;

    if (argc != 2 || response_count == NULL)
        return NULL;

    title = (const char *)(uintptr_t)argv[0].data;
    upload = (struct http_part *)(uintptr_t)argv[1].data;
    if (title == NULL || upload == NULL || !http_part_is_file(upload))
        return NULL;

    content = http_part_get_content(upload);
    if (http_file_read(
            content, 0U, buffer, sizeof(buffer), &read_count) != 0)
        return NULL;

    (void)pkgtool_http_status_set_code(status, 201);
    *response_count = 1;
    return make_upload_response(title, http_part_get_filename(upload));
}
```

`http_file_read` 读取的是 part 的扁平逻辑字节流；大文件应使用循环和块大小，
不要把整个 part 一次性复制到栈或堆。

part content 是框架持有的只读 `http_file`，文本和文件都使用同一内容存储。
framework 在 handler 返回后释放 form、part 和内容文件；handler 不得释放这些
对象。当前限制：

```text
multipart Content-Type 必须是 multipart/form-data
boundary 必须有界、无控制字符
Content-Disposition 必须有唯一 name
同一 form 的 name 不允许重复
文本 part 仍受 2 MiB 内存上限约束
文件 part 直接写入临时文件池，受 route/server 文件上传上限约束
multipart 文件在内存解析和 http_file 流式解析两条路径行为一致
```

multipart 只支持 form-data 的普通字段和文件 part；不支持嵌套 multipart、
multipart/mixed、RFC 2231 filename* 或自动感知非 multipart 请求。

## 7. Handler ABI

```c
typedef void *(*pkgtool_http_handler)(
    int argc,
    struct pkgtool_http_argument argv[],
    int *response_count,
    struct pkgtool_http_status *status);

typedef int (*pkgtool_http_end_handler)(void *response);
```

`argc` 等于扁平化后的参数数量。单记录请求中：

```text
argc = 请求规则数量
```

如果 JSON body 顶层是对象数组，则按记录逐条绑定并平铺：

```text
argc = 请求规则数量 × 对象记录数量
```

例如两条 login 记录：

```json
[
  {"name":"alice","password":"a"},
  {"name":"bob","password":"b"}
]
```

字段规则顺序为 `name`、`password` 时：

```text
argv[0] = alice
argv[1] = a
argv[2] = bob
argv[3] = b
```

空顶层数组得到 `argc == 0`。query、form 和单个 JSON 对象都只有一条输入记录。
字段自身仍可声明为 `int[]` 等数组，其 `data` 指向数组、`length` 表示元素数。

`argv` 及其中引用的数组/字符串都由框架持有；handler 只能读取，不能修改或释放。

参数读取接口：

```c
uint64_t pkgtool_http_argument_get_data(
    const struct pkgtool_http_argument *this);
uint64_t pkgtool_http_argument_get_length(
    const struct pkgtool_http_argument *this);
```

参数编码：

| 类型 | `data` | `length` |
|---|---|---|
| 有符号整数 | `int64_t` 位表示 | 存在为 `1`，缺失为 `0` |
| 无符号整数、bool | `uint64_t` 值 | 存在为 `1`，缺失为 `0` |
| `float` | float32 位表示放在低 32 位 | 存在为 `1`，缺失为 `0` |
| `double` | double64 位表示 | 存在为 `1`，缺失为 `0` |
| 数值数组 | 框架持有数组地址 | 元素数量 |
| `char[]` / `char*` | 框架持有 NUL 字符串地址 | NUL 前字节数 |
| `http_file` | 框架持有 `struct http_file *` | 文件逻辑字节数 |
| `http_part` | 框架持有 `struct http_part *` | part 内容长度 |
| `cookie` | 框架持有 `struct http_cookie *` | Cookie 键值对数量 |
| 缺失 optional | `0` | `0` |

标量应使用 `memcpy` 从 `data` 取位表示，避免破坏 strict aliasing：

```c
int64_t value;
memcpy(&value, &argv[0].data, sizeof(value));
```

指针类型通过 `uintptr_t` 转换：

```c
const char *text =
    (const char *)(uintptr_t)pkgtool_http_argument_get_data(&argv[0]);
```

handler 由 server-owned worker pool 调用，不再由网络 reactor 直接执行。不同
handler 可以并发运行；同一 session 的响应写入通过 execution lock 串行化。
业务代码不能依赖 globals 的未同步修改，也不要在 handler 中调用
`http_server_stop/stop_force` 或执行无界阻塞。

### 7.1 默认响应状态

遵循“约定优于配置”，框架在调用 handler 前把 `status` 初始化为 `200`。
普通成功接口不需要设置状态：

```c
*response_count = 1;
return response;
```

业务需要明确表示未认证、拒绝访问或资源不存在的语义时，才覆盖状态：

```c
if (pkgtool_http_status_set_code(status, 401) != 0)
    return NULL;
```

handler 不负责 `status` 的 `init/release`，该对象由框架持有并在调用结束后回收。
可设置范围为 `100..599`；未设置时为 `200`。

### 7.1.1 请求超时与取消传播

route 的 `request_timeout_ms` 到期，或客户端断开、HTTP/2 stream 被 reset、
server `stop_force` 开始时，框架会取消当前请求。handler 可以通过 status 观察：

```c
struct http_request_control *control =
    pkgtool_http_status_get_request_control(status);

if (pkgtool_http_status_is_cancelled(status)) {
    enum http_request_cancel_reason reason =
        pkgtool_http_status_get_cancel_reason(status);
}
if (control != NULL)
    (void)http_request_control_wait(control, 10U);
```

可观察 API：

| 函数 | 用途 |
|---|---|
| `pkgtool_http_status_is_cancelled` | 快速检查当前请求是否已取消 |
| `pkgtool_http_status_get_cancel_reason` | 读取 timeout/disconnect/server-stop/application 原因 |
| `http_request_control_get_timeout_ms` | 读取生效的请求 timeout |
| `http_request_control_get_deadline_ns` | 读取 monotonic deadline |
| `http_request_control_get_remaining_ms` | 读取剩余毫秒数 |
| `http_request_control_wait` | 有界等待取消，返回 1/0/-1 |

cancellation 是协作式的：C 语言框架不能安全抢占正在执行的任意 handler。
handler 应周期性检查 `is_cancelled` 或调用有界 `wait`，尽快返回；返回后框架会
丢弃迟到响应和 handler 返回值，并执行 `end_handler`。deadline 到达时框架尽力
发送 `504 Gateway Timeout`；客户端已断开时不再尝试发送。timeout/cancel 不会
释放 handler 正在读取的 request file，资源会在 worker 完成清理时统一回收。

### 7.1.2 Handler-scoped 临时文件

当 route 的 response schema 包含 `http_file` 时，handler 不必看到 server
指针，也不需要自己构造文件池。框架在 `status` 上挂载当前 server 的 file
factory：

```c
struct http_file *file = pkgtool_http_status_request_file(status);
if (file == NULL)
    return NULL;
http_file_write(file, 0U, data, size, NULL);
http_file_set_read_only(file, 1);
response->file = file;
```

如果宿主没有 request-scoped file pool，函数返回 `NULL` 并设置
`errno=ENOTSUP`。文件所有权在成功写入 response 后进入 response transfer；
`end_handler` 必须通过 `http_file_get_owner(file)` 找到 pool 并调用
`http_file_pool_release_file`，或者在失败路径立即归还。

### 7.2 handler 返回值

`*response_count`：

```text
< 0     无效输出
0       必须返回 NULL，响应正文为 []
1       返回一个按 response_struct_size 描述的结构体；没有字段规则时可为任意非 NULL 指针
> 1     有字段规则时返回连续结构体数组；没有字段规则时按 count 输出 [{},...]
```

只要 handler 返回非 `NULL`，框架就会在响应处理结束后调用一次：

```c
end_handler(original_response_pointer);
```

框架不会直接 `free` handler 返回值。`end_handler` 必须释放顶层返回值以及结构体
拥有的嵌套内存；返回非 `0` 会使本次请求进入 HTTP 500。

普通 JSON 响应在序列化完成后调用 `end_handler`。`http_file` 响应会先把文件内容
流式发送到网络，发送结束或失败后才调用 `end_handler`。因此用户可以在
`end_handler` 中安全地释放、保留或复用响应文件。

## 8. 响应字段规则

响应规则复用 `struct pkgtool_http_field_rule`：

| 字段 | 响应规则语义 |
|---|---|
| `name` | 输出 JSON key |
| `data_type` | 结构体内字段的 C-like 类型 |
| `request_source` | 必须为 `NULL` |
| `offset` | 字段相对结构体起始地址的字节偏移；不要求 8 字节对齐 |
| `length` | 标量为 `0`；数组为元素数；字符串为扫描容量 |
| `flags` | 必须为 `0` |

可手工填写，或使用：

```c
pkgtool_http_field_rule_set_response(
    &rule, name, data_type, offset, length);
```

响应结构约束：

- 字段按照 `offsetof()` 得到的真实 C 布局读取，不要求 8 字节对齐。
- 没有字段规则时，`response_fields == NULL`，可返回 `{}`、`[{...}]`；此时
  `response_struct_size` 可为 `0`，框架不会解引用返回记录。
- 有字段规则时，`response_struct_size` 必须覆盖每个字段范围。
- 每个字段范围必须落在结构体内部。
- 数值数组的 `length` 是元素数量。
- `char[]` 和 `char*` 的 `length` 是包含 NUL 的最大扫描容量。
- `char*` 必须指向在 `length` 范围内可找到 NUL 的字符串，不能为 `NULL`。
- 浮点数必须是有限值。
- 不支持嵌套结构体或嵌套对象字段。

普通字段路由输出 `application/json`；包含 `http_file` 响应字段的路由输出
`application/octet-stream` 文件流。handler 可通过状态对象设置 HTTP status，
并通过 `http_header` 响应字段设置自定义响应头；当前仍不支持嵌套 DTO。

### 8.1 http_file 响应字段

`http_file` 响应 route 必须恰好只有一个响应字段，且结构体字段类型为
`struct http_file *`：

```c
struct download_response {
    struct http_file *file;
};

static const struct pkgtool_http_field_rule response_fields[] = {
    {"file", "http_file", NULL,
     offsetof(struct download_response, file), 0U, 0U},
    {0}
};
```

handler 返回前必须设置 `response_count == 1`。框架：

```text
只读文件内容
使用 Content-Type: application/octet-stream
使用文件逻辑大小作为 Content-Length
按文件块流式发送，不受 JSON response buffer 4 MiB 限制
发送结束或失败后调用 end_handler
```

单段 HTTP Range 由框架自动处理：

```text
Range: bytes=start-end
Range: bytes=start-
Range: bytes=-suffix
```

结果：

```text
有效 Range -> 206 Partial Content
Content-Range: bytes start-end/full-size
Content-Length: selected-size

无效/不可满足 Range -> 416
Content-Range: bytes */full-size
Content-Length: 0
```

所有文件响应都会增加 `Accept-Ranges: bytes`。多段 Range 当前忽略并返回完整文件。

ETag 条件请求：

```c
http_header_set(headers, "ETag", "\"v1\"");
```

当 `GET/HEAD` 请求的 `If-None-Match` 与响应 ETag 弱匹配时，框架返回：

```text
304 Not Modified
Content-Length: 0
无 body
Range 不再生效
```

支持 `*`、逗号分隔多个 ETag 和 `W/` 弱标签。ETag 仍由业务通过响应头设置，
框架不强制参与内容哈希计算。

文件所有权仍属于用户。框架不会自动释放用户主动申请的 `http_file`。
用户可在 `end_handler` 中：

```c
static int file_end(void *pointer) {
    struct download_response *response = pointer;
    int result = 0;
    if (response->file != NULL)
        result = http_server_release_file(server, response->file);
    free(response);
    return result;
}
```

用户也可以不释放文件，保留它在 server 缓存中供后续复用；但 server 释放前必须
归还所有仍由用户持有的文件。

### 8.2 cookie 响应字段

响应结构中的 cookie 字段也是 `struct http_cookie *`：

```c
struct login_response {
    int64_t code;
    struct http_cookie *cookies;
};

static const struct pkgtool_http_field_rule response_fields[] = {
    {"code", "long long", NULL,
     offsetof(struct login_response, code), 0U, 0U},
    {"cookies", "cookie", NULL,
     offsetof(struct login_response, cookies), 0U, 0U},
    {0}
};
```

普通 JSON 字段仍进入响应 body；cookie 字段被排除出 JSON，并按对象内部每个
键值对生成：

```text
Set-Cookie: session=alice
Set-Cookie: theme=dark
```

一条 route 最多一个 cookie 响应字段，但该对象可包含多个键值对。cookie 对象由
用户决定生命周期，通常由 `end_handler` 释放。

### 8.3 http_header 响应字段

普通 JSON 响应可以和响应头集合共存：

```c
struct response {
    int64_t code;
    struct http_header *headers;
};
```

响应头集合内部只保存一条自管理 CRLF 字符串，支持：

```text
http_header_set / get / has / remove
http_header_get_at / count
http_header_get_value / set_value
```

`Content-Length`、`Connection`、`Date`、`Transfer-Encoding`、`X-Request-Id` 由框架
保护，不允许业务设置。
`Content-Type` 可以通过响应头覆盖；exchange 会把它合并为唯一的响应 Content-Type。

常用状态码已经带标准 reason phrase，包括：

```text
202 Accepted
206 Partial Content
301 Moved Permanently
302 Found
303 See Other
304 Not Modified
307 Temporary Redirect
308 Permanent Redirect
409 Conflict
415 Unsupported Media Type
422 Unprocessable Entity
429 Too Many Requests
502 Bad Gateway
503 Service Unavailable
504 Gateway Timeout
```

重定向示例：

```c
pkgtool_http_status_set_code(status, 302);
http_header_set(headers, "Location", "/login");
```

### 8.4 http_trailer 响应字段

`http_trailer` 复用 `struct http_header` 的存储和操作：

```c
struct response {
    int64_t value;
    struct http_header *trailers;
};

{"trailers", "http_trailer", NULL,
 offsetof(struct response, trailers), 0U, 0U}
```

handler 初始化 `trailers`，按普通 `Name: value` 行设置字段。HTTP/2 sink 会在
响应 DATA 完成后发送 trailing HEADERS，并用 END_STREAM 结束 stream。HTTP/1.1
只有在存在 trailer 时改用 `Transfer-Encoding: chunked`，正文后发送零长度块和
trailer section；内存响应与文件流响应都支持。HTTP/1.0、HEAD、204 和 304 不发送
trailer，并使用普通 Content-Length 响应。`http_trailer` 只允许声明在
`response_fields`；把它放入 `request_fields` 会使 registration 失败。

### 8.5 CORS 注入与请求日志

Server 不内建固定 CORS 策略，而是通过专用依赖注入点接入：

```c
int http_server_set_cors_policy(
    struct http_server *this,
    http_cors_policy_callback callback,
    void *context);
```

包内提供可直接使用的策略 provider：

```text
struct http_cors
http_cors_init / release
http_cors_set_enabled / allow_origin / allow_methods
http_cors_set_allow_headers / expose_headers
http_cors_set_max_age / allow_credentials
http_cors_callback
```

当请求包含 `Origin` 时，框架调用注入策略。授权通过后：

```text
normal response -> Access-Control-Allow-Origin / Expose-Headers / Vary
OPTIONS preflight -> 204 + Allow-Methods / Allow-Headers / Max-Age
```

Preflight 不需要注册普通 route。

每个连接自动获得请求 ID：

```text
X-Request-Id: req-<16 hex digits>
```

可以注入完成日志回调：

```c
int http_server_set_log_callback(
    struct http_server *this,
    http_server_log_callback callback,
    void *context);
```

回调接收 request ID、method、path、status 和逻辑响应字节数。

框架为每个最终响应自动生成 `Date` header，业务不能覆盖。

## 9. 状态码与失败行为

高层路由映射：

```text
handler 未设置状态     200
handler set_code      100..599 中指定值
route 不存在           404
请求字段绑定失败       400
handler 返回无效       500
响应序列化失败         500
响应超过容量           500
route/body 超限        413
handler deadline       504（尽力发送）
handler pool 满载      503
```

业务可以直接表达：

```text
401 未认证
403 无权限
404 业务资源不存在
```

HTTP parser 对非法请求返回 400，并强制关闭当前连接。合法请求根据 HTTP 版本、
Connection header、server keep-alive 配置和最大请求数决定是否复用连接。
不支持的 `Expect` 返回 417；声明正文超过限制返回 413。

HTTP/1.1 必须且只能携带一个非空 `Host`。header 名称只接受 RFC token 字符，
header 值拒绝除水平制表符外的控制字符；request-target 只接受可见 ASCII。
这些检查在统一 message parser 中完成，避免代理与源服务器按不同边界解释同一报文。

## 10. 默认限制

可直接映射到 Spring Boot/Tomcat 属性的默认值采用相同约定。当前 transport
使用单 epoll reactor、固定 128 connection capacity 和 16 个 blocking-client/
UDP worker，不假装与 Tomcat 8192 连接模型等价。

```text
默认端口                        8080
默认绑定地址                    通配地址
默认 accept-count/backlog       100
默认连接超时                    20000 ms
默认请求 handler timeout        0（禁用，可由 route 覆盖）
request timeout monitor poll    50 ms
默认 keep-alive                 开启
默认 keep-alive 空闲超时        5000 ms
默认每连接最大请求数            100
最大 listeners                  8
每 server 最大 routes           96
network connection capacity     128
network worker threads          16（blocking TCP client/UDP）
accepted connection transport   单 epoll reactor
HTTP handler workers             4
HTTP handler queue               256
每 server 最大活动 exchanges    128
HTTP/2 max concurrent streams   64
extended CONNECT routes        8
path capacity                   512 bytes
route capture slots             16（含 regex full match）
query capacity                  1024 bytes
header capacity                 8192 bytes
body capacity                   2 MiB
route body limit                0（继承 server body ceiling）
multipart parse buffer          64 KiB
序列化响应容量                  4 MiB
文件块默认大小                  8 KiB
文件内存缓存默认大小            16 MiB
临时文件缓存默认大小            256 MiB
http_file 上传上限默认值        256 MiB，可配置
http_file 下载大小上限           由文件逻辑大小和实际传输时间决定
最大 request headers            100
Expect: 100-continue            支持 HTTP/1.1 有正文请求
```

当前 96 路真实并发 loopback 请求通过。Listener 和 accepted TCP connection 已不再由
worker-per-connection 承载，统一进入网络实例的 epoll reactor；worker 只服务
blocking TCP client 和 UDP。普通 HTTP handler 转入 4-worker 有界 pool，因此一个
慢业务 handler 不再阻塞 reactor 解析其他连接。当前仍是单 reactor、单 server
worker pool，不能据此宣称万级并发；queue 满时返回 503。Accepted `TCP_send`
会把数据复制到每连接 8 MiB 上限的写 FIFO，再由 EPOLLOUT 异步刷新。

这些是当前包配置默认值。修改配置后必须重新构建并重新验证；不要依赖超出上述
上限的输入。

## 11. 协议边界

支持：

```text
HTTP/1.0 request
HTTP/1.1 request
HTTP/1.1 exactly-one Host validation
内容长度 Content-Length body
Transfer-Encoding: chunked request
Expect: 100-continue
GET / HEAD / POST / PUT / PATCH / DELETE / OPTIONS
JSON 和 application/x-www-form-urlencoded 字段绑定
multipart/form-data 文本字段与文件 part
单文件 raw body 上传
http_file 流式文件下载
自定义响应 header
HTTP/1.1 response trailers（chunked）
顺序 HTTP/1.1 keep-alive
HTTP/1.0 显式 keep-alive
HTTP 和最低 TLS 1.2 的 HTTPS
```

不支持：

```text
HTTP pipelining
TRACE / CONNECT
嵌套 DTO 自动绑定
```

HTTP/2 is an opt-in server transport:

```text
TLS ALPN h2
connection preface / SETTINGS / PING / GOAWAY / RST_STREAM
HEADERS / CONTINUATION / DATA
self-owned HPACK request and response coding
shared registration, typed JSON binding and end_handler
response flow control, including WINDOW_UPDATE continuation
receive flow-control replenishment and 2 MiB+ http_file upload
request trailers and two-phase ready-stream FIFO
HTTP/2 response trailers through response_fields=http_trailer
multiple sequential streams on one TLS session
asynchronous handlers execute on 4 workers outside the reactor
extended CONNECT / WebSocket raw DATA tunnel
server push via PUSH_PROMISE and synthetic GET dispatch
h2c prior knowledge on a dedicated plaintext server
```

Current HTTP/2 limits:

```text
ordinary non-file request body uses the shared 2 MiB memory limit
request_fields=http_file streams DATA directly into http_file
handlers execute outside the reactor on a bounded worker pool
one server-push request per parent response
WebSocket extended CONNECT is a raw byte tunnel, not RFC 6455 framing
no HTTP/1.1 Upgrade to h2c
no exhaustive browser compatibility matrix yet
```

The migration plan is recorded in:

```text
PROJECT-NOTES/学习资料/69-HTTP2架构预埋与Session-Stream拆分.md
```

Advanced protocol providers may be registered before `start`:

```c
int http_server_register_protocol_provider(
    struct http_server *this,
    const struct http_protocol_provider *provider);
```

The provider body and injected context must outlive server use. Registration adds
its ALPN name to the TLS protocol list; the latest registered provider is preferred.
Pkgtool ships the `h2` provider behind `http_server_enable_http2`. Custom
providers must still outlive the server and implement the complete feed/session
lifecycle before being registered.

文件上传和下载都已经与普通 JSON buffer 解耦：上传 body 分片直接写入
`http_file`，下载按文件内容流式写出。HTTP/1、HTTPS 和 HTTP/2 都支持
`request_fields=http_file`；带文件 part 的 multipart route 先使用同一流式
`http_file` 接收完整 form body，再由 `http_part` 解析器按块扫描 boundary。
HTTP/2 DATA 同时回补 receive windows。

## 12. 用户 API 清单

生命周期和配置：

```text
http_server_init
http_server_release
http_server_set_bind_address
http_server_set_port
http_server_set_backlog
http_server_set_connection_timeout_ms
http_server_set_request_timeout_ms
http_server_set_keep_alive_enabled
http_server_set_keep_alive_timeout_ms
http_server_set_max_requests_per_connection
http_server_enable_tls
http_server_enable_http2
http_server_enable_http2_cleartext
http_server_register_extended_connect
http_extended_connect_registration_init
http_extended_connect_registration_release
http_server_start
http_server_stop
http_server_stop_force
```

状态查询：

```text
http_server_get_name
http_server_get_bind_address
http_server_get_port
http_server_get_backlog
http_server_get_connection_timeout_ms
http_server_get_request_timeout_ms
http_server_get_keep_alive_enabled
http_server_get_keep_alive_timeout_ms
http_server_get_max_requests_per_connection
http_server_tls_enabled
http_server_http2_enabled
http_server_get_route_count
http_server_get_session_count
http_server_get_exchange_count
http_server_get_started
http_server_get_lifecycle_state
http_server_get_file_count
http_server_get_file_block_size
http_server_get_file_memory_cache_size
http_server_get_file_cache_size
http_server_get_file_table_levels
http_server_set_file_block_size
http_server_set_file_memory_cache_size
http_server_set_file_cache_size
http_server_set_file_table_levels
http_server_set_file_upload_limit
http_server_get_file_upload_limit
http_server_set_cors_policy
http_server_get_cors_policy_callback
http_server_get_cors_policy_context
http_server_set_log_callback
http_server_register_protocol_provider
```

路由：

```text
http_server_register
pkgtool_http_registration_init
pkgtool_http_registration_release
pkgtool_http_registration_set_path_mode
pkgtool_http_registration_set_request_timeout_ms
pkgtool_http_registration_set_request_body_limit
pkgtool_http_field_rule_set_request
pkgtool_http_field_rule_set_response
pkgtool_http_status_get_code
pkgtool_http_status_set_code
pkgtool_http_status_request_file
pkgtool_http_status_can_request_file
pkgtool_http_status_is_cancelled
pkgtool_http_status_get_cancel_reason
pkgtool_http_status_get_request_control
http_request_control_is_cancelled
http_request_control_get_reason
http_request_control_get_timeout_ms
http_request_control_get_deadline_ns
http_request_control_get_remaining_ms
http_request_control_wait
http_server_request_push
http_server_extended_connect_send
```

handler 参数读取：

```text
pkgtool_http_argument_get_data
pkgtool_http_argument_get_length
```

multipart：

```text
http_part_get_name
http_part_get_filename
http_part_get_content_type
http_part_get_content
http_part_get_size
http_part_is_file
```

文件：

```text
http_server_request_file
http_server_release_file
http_file_read
http_file_write
http_file_get_size
http_file_get_allocated_size
http_file_get_read_only
```

Cookie：

```text
http_cookie_init
http_cookie_release
http_cookie_get_value
http_cookie_set_value
http_cookie_get
http_cookie_has
http_cookie_set
http_cookie_remove
http_cookie_count
http_cookie_get_at
http_cookie_clear
```

响应头：

```text
http_header_init
http_header_release
http_header_get_value
http_header_set_value
http_header_get
http_header_has
http_header_set
http_header_remove
http_header_count
http_header_get_at
http_header_clear
```

CORS：

```text
http_cors_init
http_cors_release
http_cors_set_enabled
http_cors_set_allow_origin
http_cors_set_allow_methods
http_cors_set_allow_headers
http_cors_set_expose_headers
http_cors_set_max_age
http_cors_set_allow_credentials
http_cors_callback
```

