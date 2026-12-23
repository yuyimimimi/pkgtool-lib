# 网络子系统架构说明

本文件说明 `pkgtool.network` 的配置入口、对象层级、所有权、并发边界与扩展约束。

## 配置入口

`config/pkgtool_network_config.h` 是当前唯一的手写配置入口。宏统一使用
`CONFIG_` 前缀，业务对象只引用宏，不读取配置文件。未来接入 Kconfig 时，
生成器应产生同名头文件和同名宏，对象头无需增加映射层。

| 宏 | 当前值 | 用途 |
|---|---:|---|
| `CONFIG_PKGTOOL_NETWORK_NAME_CAPACITY` | 96 | 线程、连接和监听名称容量 |
| `CONFIG_PKGTOOL_NETWORK_WORKER_COUNT` | 4 | 初始化时常驻 worker 数量 |
| `CONFIG_PKGTOOL_NETWORK_CONNECTION_CAPACITY` | 16 | 初始化时连接槽容量 |
| `CONFIG_PKGTOOL_NETWORK_RECEIVE_BUFFER_SIZE` | 4096 | 初始化时每连接接收缓冲区 |
| `CONFIG_PKGTOOL_NETWORK_ADDRESS_ATTEMPT_LIMIT` | 16 | 地址解析尝试上限 |
| `CONFIG_PKGTOOL_NETWORK_IO_RETRY_LIMIT` | 1024 | EINTR 重试上限 |
| `CONFIG_PKGTOOL_NETWORK_IO_WAIT_TIMEOUT_SECONDS` | 5 | IO 用户退出等待时间 |
| `CONFIG_PKGTOOL_NETWORK_THREAD_WAIT_TIMEOUT_SECONDS` | 5 | 工作线程结束等待时间 |
| `CONFIG_PKGTOOL_NETWORK_ACCEPT_POLL_TIMEOUT_MILLISECONDS` | 200 | accept 轮询间隔 |

## CPU 亲和性

CPU 亲和性属于 worker 线程槽，不属于 socket fd 本身：

```text
TCP connection -> borrowed worker slot
TCP listener   -> borrowed accept worker slot
UDP record     -> borrowed receive worker slot
```

每个线程槽在创建时保存从父线程继承的原始 `cpu_set_t`。绑定 API 只把目标
worker 的亲和性设置为一个零基逻辑 CPU；线程槽回收时恢复原始集合，防止旧连接
的 CPU 绑定泄漏给后续连接。

支持接口：

```text
pkgtool_network_TCP_connection_bind_cpu
pkgtool_network_TCP_connection_cpu_affinity
pkgtool_network_TCP_listener_bind_cpu
pkgtool_network_TCP_listener_cpu_affinity
pkgtool_network_UDP_bind_cpu
pkgtool_network_UDP_cpu_affinity
```

目标 CPU 必须位于进程当前允许的 affinity mask 中，否则 Linux
`pthread_setaffinity_np` 的失败会通过 `errno` 返回。accepted 连接拥有独立 worker，
不会自动继承 listener 的 CPU 绑定。

## 对象层级

```text
network_subsystem
  -> network
     -> thread_pool -> thread_slot
     -> connection_pool -> connection_slot
     -> connection_record list
     -> listener_record list
```

源文件只创建 `network_subsystem` 包级实例并转发公开接口。对象字段、访问器和
业务逻辑均放在对应的单对象私有头文件中。

## 环验证与 Pkgtool 核心目标

当前对象依赖、函数调用环、运行时回调边和生命周期边界需要分别用不同方法验证。
这组问题正是 Pkgtool 后续要统一解决的核心能力：把对象、接口、依赖、调用、
回调、状态机和验证证据投影为可计算模型。

本包现阶段只保留人工 SCC 审计和测试证据，不在网络子系统中引入图分析器。
未来由 Pkgtool 核心实现统一的环检测、层级验证和证据生成。

## 版本化公共接口与资源指针

公共接口直接位于包内 `include/` 根目录：

~~~text
include/pkgtool_network_port_0.1.0.h
~~~

文件名同时是接口名称。接口采用与 slab 对象池相同的资源协议：

~~~text
request -> 内部资源原始指针 -> 操作函数 -> release -> 槽位回收
~~~

TCP API：

~~~text
pkgtool_network_TCP_request_listen
pkgtool_network_TCP_release_listener
pkgtool_network_TCP_request_connect
pkgtool_network_TCP_send
pkgtool_network_TCP_release_connection
~~~

与 malloc 相同，`request_*` 直接返回内部资源原始指针，失败返回 NULL 并设置
errno。调用者属于受信代码，可以拿到真实记录地址，但只能通过子系统操作函数使用。
管理器持有连接/监听槽位并统计当前未归还数量。客户端连接由 `request_connect`
返回；服务端 accept 创建的新连接以 `accepted` 事件交付。每个成功取得的资源
只能 release 一次。

`pkgtool_network_init` 按 config 头初始化线程池、连接槽池和缓冲区配置；
`pkgtool_network_release` 停止并回收全部资源。公共接口不再暴露独立 start/stop。
每个 TCP request 独立绑定 handler/context；监听器把相同模板复制给 accepted 连接。
多线程、多模块各自持有连接时，不会互相覆盖事件入口。

接口名不再包含 Linux。平台兼容性由 manifest 的 `compatibility.platforms`
声明为 `linux`；未来 Windows 实现复用同一 `pkgtool_network_port@0.1.0`
协议，只替换提供方。

UDP 使用独立 `datagram_record` 原始指针：

~~~text
pkgtool_network_UDP_request_bind
pkgtool_network_UDP_request_connect
pkgtool_network_UDP_send
pkgtool_network_UDP_release
pkgtool_network_UDP_count
~~~

绑定记录接收所有来源的数据报，并通过回调交付来源地址、来源端口和负载；连接记录
只设置默认 UDP 对端并复用 `send` 快速路径。两种记录都与 TCP 连接共享底层
连接池槽位和线程池槽位。

## 遍历、查找与调试

公共协议提供 TCP connection/listener 和 UDP datagram 的 first/next 链式遍历，
以及按 name 查找、读取 name/active/connected/closing 状态。名称是调试标签，
不作为唯一键；同名时返回第一条。

调试接口提供 worker 总数、租借 worker 数、正在执行回调数和
`debug_check`。一致性检查只读验证三类链表长度、管理器计数和连接池活动槽数量，
不会修复或修改状态。

当前门禁：

~~~text
package files: 13
private headers: 11
validation: valid=true, policyValid=true, violations=0, warnings=0
backend tests: 199 / 199 PASS
generated interface path: include/pkgtool_network_port_0.1.0.h
WSL TCP+UDP smoke: 100 / 100 PASS
ASan + UBSan + LSan: 20 / 20 PASS
TSan(setarch x86_64 -R): 20 / 20 PASS
MSVC C11 / clang-format / clang-analyzer: PASS
~~~

验证结果：

~~~text
manifest interface: pkgtool_network_port_0.1.0@0.1.0
generated interface path: include/pkgtool_network_port_0.1.0.h
package validation: valid=true, policyValid=true, violations=0, warnings=0
backend tests: 199 / 199 PASS
generated-layout tests: 20 / 20 PASS
WSL normal smoke: 100 / 100 PASS
ASan+UBSan+LSan: 20 / 20 PASS
TSan(setarch x86_64 -R): 20 / 20 PASS
MSVC C11 / clang-format / clang-analyzer: PASS
~~~
## 安全审计

资源释放责任和共享状态同步的实跑结果见
[`memory-concurrency-audit.md`](memory-concurrency-audit.md)。

## TCP listener/accepted connection epoll reactor

TCP listener fd 与 accepted socket 都由网络实例唯一的 epoll reactor 驱动。
accepted socket 在 `EVENT_ACCEPTED` 回调完成后注册 EPOLLIN；listener 和
connection 都不租借 thread-pool worker。TCP client 和 UDP 仍使用 blocking worker。

新增对象：

```text
network_reactor
  epoll fd / eventfd / reactor pthread / affinity

network_write_block
  copied bytes / size / offset / next
```

`connection_record` 增加 reactor ownership、epoll attachment、monotonic deadline、
write FIFO 和 queued-byte count。Accepted `TCP_send` 成功表示数据已复制进 FIFO，
不代表已经写入内核；FIFO 默认上限 8 MiB，超限返回 `ENOBUFS`。

Event-loop ordering:

```text
accept
-> publish connection
-> run EVENT_ACCEPTED
-> attach EPOLLIN
-> receive data
```

Accepted callback 必须先于 EPOLLIN 注册，否则 HTTP exchange 尚未建立时 reactor
可能投递首批 DATA。Close 先移除 epoll interest、等待 callback users 退出，再丢弃
写队列并关闭 socket。

当前 reactor 是单线程、level-triggered、带 32 次 accept / 16 次 read / 64 次
write budget 的首版。它解决 listener 与 worker-per-connection，但慢 handler 仍会
阻塞同一 network 实例的其他 accepted connection；多 reactor、handler work queue
和大文件续传仍未实现。
