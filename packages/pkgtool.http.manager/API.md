# pkgtool.http.manager 用户 API 手册

## 生命周期

```c
int pkgtool_http_manager_init(void);
void pkgtool_http_manager_release(void);
```

## 服务器

创建接口：

```c
int pkgtool_http_server_config_init(
    struct pkgtool_http_server_config *config);
int pkgtool_http_server_create(
    const struct pkgtool_http_server_config *config);
```

`create` 不转移 server 所有权，也不返回 server 指针。manager 根据完整配置
自行分配、初始化和登记服务器。`config` 中的字符串只在调用期间借用并被复制。

`pkgtool_http_server_config_init` 填入当前默认 bind/port/backlog、timeout、
keep-alive、请求上限和文件上传上限。调用者至少设置 `name`，再按需覆盖 TLS、
HTTP/2、文件缓存和连接参数。

TLS 证书与私钥必须同时存在；HTTP/2 要求 TLS。config ABI 当前为 1。

控制面：

```c
int pkgtool_http_server_start(const char *name);
int pkgtool_http_server_stop(const char *name);
int pkgtool_http_server_stop_force(const char *name);
int pkgtool_http_server_remove(const char *name);
```

名称容量为 96 字节（含 NUL），最多 64 个命名服务器。重复名称返回
`EEXIST`，容量耗尽返回 `ENOSPC`，缺失名称返回 `ESRCH`。

## 路由和查询

```c
int pkgtool_http_server_register(
    const char *name,
    const struct pkgtool_http_registration *registration);
int pkgtool_http_server_exists(const char *name);
int pkgtool_http_server_status(
    const char *name, struct pkgtool_http_server_status *status);
size_t pkgtool_http_server_count(void);
```

`status` 返回生命周期、实际端口、超时、route/session/exchange/file 计数。
不存在名称返回 `ESRCH`。公开状态不含 server 指针或内部结构。
`connection_slot_count` 包含该 server 下所有指针稳定的槽位，
`active_connection_count` 只统计 STARTING/RUNNING/CLOSING 槽位。

没有按名称逐步修改配置的接口。配置在设计上只在 `create` 时一次提交，避免
server 长时间停留在部分配置状态。

## 出站 HTTP 传输槽位

```c
struct pkgtool_http_connection;

int pkgtool_http_connection_config_init(
    struct pkgtool_http_connection_config *config);
struct pkgtool_http_connection *pkgtool_http_connection_request(
    const char *server_name,
    const struct pkgtool_http_connection_config *config);
int pkgtool_http_connection_set_callbacks(
    struct pkgtool_http_connection *connection,
    const struct pkgtool_http_connection_callbacks *callbacks);
int pkgtool_http_connection_start(
    struct pkgtool_http_connection *connection);
int pkgtool_http_connection_send(
    struct pkgtool_http_connection *connection,
    const void *data, size_t size);
int pkgtool_http_connection_status(
    struct pkgtool_http_connection *connection,
    struct pkgtool_http_connection_status *status);
int pkgtool_http_connection_release(
    struct pkgtool_http_connection *connection);
```

ABI v1 明确定义为**出站 HTTP/1.1 明文传输槽位**，不是入站 accepted socket，
也不是完整 HTTP 客户端协议栈。它负责：

```text
named-server capability root association
outbound TCP connect
raw request/response byte transport
borrowed DATA callbacks
one terminal CLOSED/ERROR callback
read timeout and byte counters
pointer-stable slot recycling
```

它不负责：

```text
URL parsing
request-line/header/body serialization
response parser or decompression
TLS termination
HTTP/2 client multiplexing
```

状态：

```text
RECYCLED -> CONFIGURED -> STARTING -> RUNNING
RUNNING -> STOPPED | FAILED
any owned state -> CLOSING -> RECYCLED
```

事件：

```text
CONNECTED   start 建立 TCP 连接后交付，允许从该回调开始 send
DATA        response/request 原始字节，data 只在回调期间借用
CLOSED      远端正常关闭，每次 start 最多一次
ERROR       带 system_error 的断开，每次 start 最多一次
```

调用约束：

```text
one server: at most 128 pointer-stable slots
slot name: 1..95 bytes, unique among non-recycled slots on the server
host: 1..255 bytes
port: 1..65535; config_init defaults to 80
set_callbacks: CONFIGURED only; otherwise EBUSY
start: CONFIGURED only; otherwise EBUSY
send: RUNNING only; otherwise ENOTCONN
release: idempotent, but must not run inside the slot callback
missing server: ESRCH
duplicate active slot name: EEXIST
slot capacity exhausted: ENOSPC
```

slot pointer 在所属 server 移除或 manager release 前保持稳定；release 只回收
连接资源并允许后续 request 复用同一指针，不会立即 free。server remove 会先
关闭并 free 该 server 下所有 slot，因此调用者不得继续持有这些指针。
`pkgtool_http_server_stop` 只停止入站 listener，不隐式关闭独立持有的出站 slot；
调用者必须对每个 slot 调用 release。server remove 和 manager release 会负责
关闭该 server 的全部 slot。

## 公共边界

应用侧只包含 `http_server_manager.h`。`pkgtool.http` 的完整
`http_server.h` 是 provider 接口，用于 manager 私有实现和 HTTP provider
测试，不是应用 server 句柄 API。

manager manifest 显式依赖 `pkgtool.http` 的一个 provider server root、
`pkgtool.network` 的 TCP capability 和 13 个 `kind=support` header-only
contracts：

```text
argument / field-rule / registration / status
cookie / cors / file / file-pool / header
multipart-form / part / request-control
extended-connect-registration
```

这些 support objects 是 caller-owned/handle ABI；它们没有 `global_instance`、
`entryFunction` 或独立 manager 生命周期。session、exchange、handler pool、TLS
context、HTTP/2 frame/HPACK、storage page table 和 cleanup job 仍是
implementation-private provider headers，不进入应用能力面。

Handler 需要生成文件响应时，通过
`pkgtool_http_status_request_file(status)` 使用当前 request 的 server file
pool；不需要访问 server 指针。文件在 response transfer 后由 `end_handler`
归还对应 `http_file_pool`。

## 验证

```text
pkgtool_http_manager_smoke: PASS
manager create duplicate/status/start/register/HTTP GET/stop/remove: PASS
outbound slot configure/start/send/receive/close/release/recycle: PASS
double release and post-release send rejection: PASS
manager status slot/active counts: PASS
manager public header excludes http_server.h: PASS
manager approved symbol surface: PASS
network + 13 support contracts and provider root declared in requires: PASS
analyzer object edges manager -> support/server providers: PASS
```
