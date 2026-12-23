/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file pkgtool_network_port_0.1.0.h
 * @brief Defines the public TCP and UDP request, operation and release contract.
 * @note The returned resource pointers are opaque capabilities owned by pkgtool.network.
 */
#ifndef PKGTOOL_NETWORK_PORT_0_1_0_H
#define PKGTOOL_NETWORK_PORT_0_1_0_H

#include <errno.h>
#include <stddef.h>

struct connection_record;
struct datagram_record;
struct listener_record;

/**
 * @brief Stable event values delivered by TCP connection callbacks.
 */
enum pkgtool_network_event {
    PKGTOOL_NETWORK_ACCEPTED = 0,
    PKGTOOL_NETWORK_CONNECTED,
    PKGTOOL_NETWORK_DATA,
    PKGTOOL_NETWORK_DISCONNECTED
};

/**
 * @brief 初始化网络标准子系统。
 *
 * @return 0 表示成功；-1 表示子系统已经初始化或内部状态无效。
 *
 * @note 初始化按 config 头创建线程池、连接槽池和缓冲区配置。
 */
int pkgtool_network_init(void);

/**
 * @brief 释放网络标准子系统及其全部活动句柄。
 *
 * @return 无返回值。
 *
 * @note 析构会停止全部 worker 并回收仍由子系统管理的句柄。
 */
void pkgtool_network_release(void);

/**
 * @brief 申请一个 TCP 监听句柄。
 *
 * @param bind_address 绑定地址；空字符串表示通配地址。
 * @param port TCP端口；0表示由系统分配。
 * @param backlog 监听 backlog；必须大于0。
 * @param name 监听器名称；允许为空。
 * @param handler accepted 连接的事件钩子；允许为空。
 * @param handler_context accepted 连接的独立上下文；允许为空。
 * @param out_port 输出实际绑定端口；允许为空。
 *
 * @return 成功返回监听记录指针；失败返回 NULL 并设置 errno。
 *
 * @note 与 malloc 一样直接返回资源指针；成功返回的监听必须通过
 *       pkgtool_network_TCP_release_listener 归还。listener fd 直接注册到网络
 *       实例的 epoll reactor；accepted socket 在 EVENT_ACCEPTED 后继续由同一
 *       reactor 驱动，不占用 worker。
 */
struct listener_record *pkgtool_network_TCP_request_listen(
    const char *bind_address, uint16_t port, int backlog, const char *name,
    void (*handler)(void *context, int event, struct connection_record *connection,
                    const void *data, size_t data_size, int system_error),
    void *handler_context, uint16_t *out_port);

/**
 * @brief 归还一个 TCP 监听句柄。
 *
 * @param listener_handle request_listen 取得的监听句柄。
 *
 * @return 0 表示成功；-1 表示句柄无效、重复归还或资源回收失败。
 *
 * @note 归还后该句柄立即失效；reactor 移除 listener EPOLLIN，并等待当前 accept
 *       回调退出后关闭 socket。
 */
int pkgtool_network_TCP_release_listener(struct listener_record *listener_handle);

/**
 * @brief 申请一个客户端 TCP 连接句柄。
 *
 * @param host 目标主机名或地址；不得为空。
 * @param port 目标TCP端口；不得为0。
 * @param name 连接名称；允许为空。
 * @param handler 当前连接的事件钩子；允许为空。
 * @param handler_context 当前连接的独立上下文；允许为空。
 * @return 成功返回连接记录指针；失败返回 NULL 并设置 errno。
 *
 * @note 与 malloc 一样直接返回资源指针；成功返回的连接必须通过
 *       pkgtool_network_TCP_release_connection 归还。
 */
struct connection_record *pkgtool_network_TCP_request_connect(
    const char *host, uint16_t port, const char *name,
    void (*handler)(void *context, int event, struct connection_record *connection,
                    const void *data, size_t data_size, int system_error),
    void *handler_context);

/**
 * @brief 通过 TCP 连接句柄发送字节缓冲区。
 *
 * @param connection_handle request_connect 或 accepted 事件取得的连接句柄。
 * @param data 发送数据；长度为零时允许为空。
 * @param size 发送长度。
 * @param out_sent 输出已接受发送字节数；允许为空。
 *
 * @return 0 表示数据已复制并进入目标连接发送路径；-1 表示句柄失效、
 *         连接关闭、队列已满或发送失败。
 *
 * @note 客户端连接仍走 blocking drain。accepted reactor connection 会把数据
 *       复制到 server-owned FIFO 并返回，后续由 epoll EPOLLOUT 刷新；成功时
 *       out_sent 为 size。默认单连接队列上限为 8 MiB，超过时返回 ENOBUFS。
 */
int pkgtool_network_TCP_send(struct connection_record *connection_handle, const void *data,
                             size_t size, size_t *out_sent);

/**
 * @brief Binds the receive worker of one TCP connection to a CPU core.
 *
 * @param connection_handle Active TCP connection; must not be NULL.
 * @param cpu Zero-based logical CPU index.
 *
 * @return Returns 0 on success; -1 for an invalid handle, closing connection or
 *         operating-system affinity failure.
 *
 * @note Client connections bind their private worker. Accepted connections share
 *       the listener network's epoll reactor, so binding applies to that reactor.
 */
int pkgtool_network_TCP_connection_bind_cpu(struct connection_record *connection_handle,
                                            size_t cpu);

/**
 * @brief Reads the CPU core bound to one TCP connection worker.
 *
 * @param connection_handle TCP connection; must not be NULL.
 *
 * @return Returns the CPU index, -1 when unrestricted, or -2 for an invalid handle.
 *
 * @note This is a protected state snapshot.
 */
int pkgtool_network_TCP_connection_cpu_affinity(struct connection_record *connection_handle);

/**
 * @brief Applies receive and send timeouts to one TCP connection.
 *
 * @param connection_handle Active TCP connection.
 * @param timeout_ms Timeout in milliseconds; 0 disables it.
 *
 * @return Returns 0 on success; -1 on invalid input or socket option failure.
 *
 * @note Blocking client receive timeouts use socket options. Reactor-owned accepted
 *       connections use a monotonic deadline; expiry is reported as a
 *       disconnected event with ETIMEDOUT.
 */
int pkgtool_network_TCP_connection_set_timeout(struct connection_record *connection_handle,
                                               uint32_t timeout_ms);

/**
 * @brief Reads the timeout configured on one TCP connection.
 *
 * @param connection_handle TCP connection; may be NULL.
 *
 * @return Returns milliseconds, -1 when unset, or -2 for an invalid handle.
 *
 * @note This is a protected state snapshot.
 */
int pkgtool_network_TCP_connection_timeout(struct connection_record *connection_handle);

/**
 * @brief Reads the borrowed protocol-owner context of one TCP connection.
 *
 * @param connection_handle TCP connection; may be NULL.
 * @return Borrowed owner context or NULL.
 *
 * @note The protocol owner must clear the context before destroying it.
 */
void *pkgtool_network_TCP_connection_owner_context(
    struct connection_record *connection_handle);

/**
 * @brief Replaces the borrowed protocol-owner context of one TCP connection.
 *
 * @param connection_handle Active TCP connection.
 * @param context Borrowed owner context or NULL.
 * @return 0 on success; -1 for an invalid handle.
 *
 * @note This is a single-pointer association used to avoid per-event scans in
 *       upper protocol servers. Synchronization and lifetime remain with the
 *       owner; the network subsystem never dereferences the pointer.
 */
int pkgtool_network_TCP_connection_set_owner_context(
    struct connection_record *connection_handle, void *context);

/**
 * @brief 归还一个 TCP 连接句柄。
 *
 * @param connection_handle request_connect 或 accepted 事件取得的连接句柄。
 *
 * @return 0 表示成功；-1 表示句柄失效、重复归还或资源回收失败。
 *
 * @note 客户端归还会停止接收 worker。reactor-owned accepted connection 会先从
 *       epoll 脱离、等待当前回调退出、丢弃未发送队列，然后关闭 socket。
 */
int pkgtool_network_TCP_release_connection(struct connection_record *connection_handle);

/**
 * @brief 申请绑定本地端口的 UDP 数据报记录。
 *
 * @param bind_address 本地绑定地址；空字符串表示通配。
 * @param port 本地端口；0表示系统分配。
 * @param name 名称；允许为空。
 * @param handler 数据回调；允许为空。
 * @param handler_context 回调上下文；允许为空。
 * @param out_port 输出实际端口；允许为空。
 *
 * @return 成功返回内部 UDP 记录指针；失败返回 NULL 并设置 errno。
 *
 * @note 回调中的 source_host/source_port 描述本次数据报来源。
 */
struct datagram_record *pkgtool_network_UDP_request_bind(
    const char *bind_address, uint16_t port, const char *name,
    void (*handler)(void *context, struct datagram_record *datagram, const char *source_host,
                    uint16_t source_port, const void *data, size_t data_size),
    void *handler_context, uint16_t *out_port);

/**
 * @brief 申请具有默认对端的 UDP 数据报记录。
 *
 * @param host 默认对端主机；不得为空。
 * @param port 默认对端端口；不得为0。
 * @param name 名称；允许为空。
 * @param handler 数据回调；允许为空。
 * @param handler_context 回调上下文；允许为空。
 *
 * @return 成功返回内部 UDP 记录指针；失败返回 NULL 并设置 errno。
 *
 * @note connect 只建立默认对端，UDP 仍保持数据报语义。
 */
struct datagram_record *pkgtool_network_UDP_request_connect(
    const char *host, uint16_t port, const char *name,
    void (*handler)(void *context, struct datagram_record *datagram, const char *source_host,
                    uint16_t source_port, const void *data, size_t data_size),
    void *handler_context);

/**
 * @brief 通过 UDP 记录发送一个数据报。
 *
 * @param datagram UDP 记录；不得为空。
 * @param host 目标主机；已 connect 的记录允许为空。
 * @param port 目标端口；已 connect 的记录允许为0。
 * @param data 数据指针；size为0时允许为空。
 * @param size 数据长度。
 * @param out_sent 输出发送长度；允许为空。
 *
 * @return 成功返回0；失败返回-1并设置 errno。
 *
 * @note 一次调用对应一个 UDP 数据报。
 */
int pkgtool_network_UDP_send(struct datagram_record *datagram, const char *host, uint16_t port,
                             const void *data, size_t size, size_t *out_sent);

/**
 * @brief Binds the receive worker of one UDP record to a CPU core.
 *
 * @param datagram Active UDP record; must not be NULL.
 * @param cpu Zero-based logical CPU index.
 *
 * @return Returns 0 on success; -1 for an invalid handle, closing record or
 *         operating-system affinity failure.
 *
 * @note The binding is cleared before the worker slot is reused.
 */
int pkgtool_network_UDP_bind_cpu(struct datagram_record *datagram, size_t cpu);

/**
 * @brief Reads the CPU core bound to one UDP receive worker.
 *
 * @param datagram UDP record; must not be NULL.
 *
 * @return Returns the CPU index, -1 when unrestricted, or -2 for an invalid handle.
 *
 * @note This is a protected state snapshot.
 */
int pkgtool_network_UDP_cpu_affinity(struct datagram_record *datagram);

/**
 * @brief 归还 UDP 数据报记录。
 *
 * @param datagram UDP 记录；不得为空。
 *
 * @return 成功返回0；失败返回-1。
 *
 * @note 归还后记录指针立即失效。
 */
int pkgtool_network_UDP_release(struct datagram_record *datagram);

/**
 * @brief 返回当前活动 UDP 记录数量。
 *
 * @return 返回当前数量；未启动时返回0。
 *
 * @note 只读统计。
 */
size_t pkgtool_network_UDP_count(void);

/**
 * @brief 返回第一条 TCP 连接。
 *
 * @return 返回连接链表头；没有连接时返回 NULL。
 *
 * @note 遍历期间调用者不得并发 release 同一批连接。
 */
struct connection_record *pkgtool_network_TCP_connection_first(void);

/**
 * @brief 返回指定 TCP 连接之后的下一条连接。
 *
 * @param connection 当前连接；不得为空。
 *
 * @return 返回下一条连接；末尾或指针无效时返回 NULL。
 *
 * @note 该接口用于受控调试遍历。
 */
struct connection_record *pkgtool_network_TCP_connection_next(struct connection_record *connection);

/**
 * @brief 按名称查找 TCP 连接。
 *
 * @param name 名称；不得为空。
 *
 * @return 找到返回第一条同名连接；否则返回 NULL。
 *
 * @note 名称不要求全局唯一。
 */
struct connection_record *pkgtool_network_TCP_connection_find(const char *name);

/**
 * @brief 读取 TCP 连接名称。
 *
 * @param connection 连接记录；允许为空。
 *
 * @return 返回只读名称字符串；空指针时返回空字符串。
 *
 * @note 返回值由连接槽持有，不得修改。
 */
const char *pkgtool_network_TCP_connection_name(struct connection_record *connection);

/**
 * @brief 返回 TCP 连接是否活动。
 *
 * @param connection 连接记录；允许为空。
 *
 * @return 活动返回1；否则返回0。
 *
 * @note 返回瞬时只读状态。
 */
int pkgtool_network_TCP_connection_active(struct connection_record *connection);

/**
 * @brief 返回 TCP 连接是否正在关闭。
 *
 * @param connection 连接记录；允许为空。
 *
 * @return 正在关闭返回1；否则返回0。
 *
 * @note 返回瞬时只读状态。
 */
int pkgtool_network_TCP_connection_closing(struct connection_record *connection);

/**
 * @brief 返回第一条 TCP 监听器。
 *
 * @return 返回监听链表头；没有监听器时返回 NULL。
 *
 * @note 遍历期间不得并发 release 同一批监听器。
 */
struct listener_record *pkgtool_network_TCP_listener_first(void);

/**
 * @brief 返回指定监听器之后的下一条监听器。
 *
 * @param listener 当前监听器；不得为空。
 *
 * @return 返回下一条监听器；末尾或指针无效时返回 NULL。
 *
 * @note 该接口用于受控调试遍历。
 */
struct listener_record *pkgtool_network_TCP_listener_next(struct listener_record *listener);

/**
 * @brief 按名称查找 TCP 监听器。
 *
 * @param name 名称；不得为空。
 *
 * @return 找到返回第一条同名监听器；否则返回 NULL。
 *
 * @note 名称不要求全局唯一。
 */
struct listener_record *pkgtool_network_TCP_listener_find(const char *name);

/**
 * @brief 读取 TCP 监听器名称。
 *
 * @param listener 监听记录；允许为空。
 *
 * @return 返回只读名称字符串；空指针时返回空字符串。
 *
 * @note 返回值由监听记录持有，不得修改。
 */
const char *pkgtool_network_TCP_listener_name(struct listener_record *listener);

/**
 * @brief 返回 TCP 监听器是否正在关闭。
 *
 * @param listener 监听记录；允许为空。
 *
 * @return 正在关闭返回1；否则返回0。
 *
 * @note 返回瞬时只读状态。
 */
int pkgtool_network_TCP_listener_closing(struct listener_record *listener);

/**
 * @brief Binds the reactor serving one TCP listener to a CPU core.
 *
 * @param listener Active TCP listener; must not be NULL.
 * @param cpu Zero-based logical CPU index.
 *
 * @return Returns 0 on success; -1 for an invalid handle, closing listener or
 *         operating-system affinity failure.
 *
 * @note Accepted connections share this reactor affinity; a later accepted
 *       connection bind changes the same reactor thread.
 */
int pkgtool_network_TCP_listener_bind_cpu(struct listener_record *listener, size_t cpu);

/**
 * @brief Reads the CPU core bound to one TCP listener reactor.
 *
 * @param listener TCP listener; must not be NULL.
 *
 * @return Returns the CPU index, -1 when unrestricted, or -2 for an invalid handle.
 *
 * @note This is a protected state snapshot.
 */
int pkgtool_network_TCP_listener_cpu_affinity(struct listener_record *listener);

/**
 * @brief 返回第一条 UDP 记录。
 *
 * @return 返回 UDP 链表头；没有记录时返回 NULL。
 *
 * @note 遍历期间不得并发 release 同一批 UDP 记录。
 */
struct datagram_record *pkgtool_network_UDP_first(void);

/**
 * @brief 返回指定 UDP 记录之后的下一条记录。
 *
 * @param datagram 当前 UDP 记录；不得为空。
 *
 * @return 返回下一条记录；末尾或指针无效时返回 NULL。
 *
 * @note 该接口用于受控调试遍历。
 */
struct datagram_record *pkgtool_network_UDP_next(struct datagram_record *datagram);

/**
 * @brief 按名称查找 UDP 记录。
 *
 * @param name 名称；不得为空。
 *
 * @return 找到返回第一条同名记录；否则返回 NULL。
 *
 * @note 名称不要求全局唯一。
 */
struct datagram_record *pkgtool_network_UDP_find(const char *name);

/**
 * @brief 读取 UDP 记录名称。
 *
 * @param datagram UDP 记录；允许为空。
 *
 * @return 返回只读名称字符串；空指针时返回空字符串。
 *
 * @note 返回值由 UDP 记录持有，不得修改。
 */
const char *pkgtool_network_UDP_name(struct datagram_record *datagram);

/**
 * @brief 返回 UDP 记录是否活动。
 *
 * @param datagram UDP 记录；允许为空。
 *
 * @return 活动返回1；否则返回0。
 *
 * @note 返回瞬时只读状态。
 */
int pkgtool_network_UDP_active(struct datagram_record *datagram);

/**
 * @brief 返回 UDP 记录是否具有默认对端。
 *
 * @param datagram UDP 记录；允许为空。
 *
 * @return 已 connect 返回1；否则返回0。
 *
 * @note 返回瞬时只读状态。
 */
int pkgtool_network_UDP_connected(struct datagram_record *datagram);

/**
 * @brief 返回 UDP 记录是否正在关闭。
 *
 * @param datagram UDP 记录；允许为空。
 *
 * @return 正在关闭返回1；否则返回0。
 *
 * @note 返回瞬时只读状态。
 */
int pkgtool_network_UDP_closing(struct datagram_record *datagram);

/**
 * @brief 返回线程池配置槽位总数。
 *
 * @return 返回 worker 槽总数。
 *
 * @note 调试统计接口。
 */
size_t pkgtool_network_debug_worker_count(void);

/**
 * @brief 返回线程池当前租借槽数量。
 *
 * @return 返回已经发放的 worker 槽数量。
 *
 * @note 调试统计接口。TCP client 和 UDP 会租借 worker；listener 与 accepted
 *       TCP connection 均由 epoll reactor 驱动，不租借 worker。
 */
size_t pkgtool_network_debug_leased_worker_count(void);

/**
 * @brief 返回当前活动事件回调数量。
 *
 * @return 返回正在执行的回调数量。
 *
 * @note 调试统计接口。
 */
size_t pkgtool_network_debug_callback_count(void);

/**
 * @brief 检查子系统内部计数与链表一致性。
 *
 * @return 一致返回0；未初始化或不一致返回-1。
 *
 * @note 该接口只读，不修复状态。
 */
int pkgtool_network_debug_check(void);

/**
 * @brief 返回当前活动连接句柄数量。
 *
 * @return 返回当前连接数量；网络未启动时返回0。
 *
 * @note 该值不保证与内核瞬时连接状态逐一同步。
 */
size_t pkgtool_network_TCP_connection_count(void);

/**
 * @brief 返回当前活动监听句柄数量。
 *
 * @return 返回当前监听器数量；网络未启动时返回0。
 *
 * @note 该值只统计已经申请且尚未归还的监听句柄。
 */
size_t pkgtool_network_TCP_listener_count(void);

#endif
