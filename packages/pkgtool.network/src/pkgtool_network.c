/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file pkgtool_network.c
 * @brief Owns the sole pkgtool.network instance and exposes the public TCP/UDP port API.
 * @note Object implementation and protocol state belong in the private internal headers.
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#define _POSIX_C_SOURCE 200809L

#include "internal/network_subsystem.h"
#include "pkgtool_network_port_0.1.0.h"

static struct network_subsystem pkgtool_network;

/**
 * @brief 初始化包级网络子系统实例。
 *
 * @return 0 成功；-1 表示实例已初始化。
 *
 * @note 按 config 头初始化资源池。
 */
int pkgtool_network_init(void) {
    return network_subsystem_init(&pkgtool_network);
}

/**
 * @brief 释放包级网络子系统实例。
 *
 * @return 无返回值。
 *
 * @note 析构会停止全部 worker 并回收子系统资源。
 */
void pkgtool_network_release(void) {
    (void)network_subsystem_release(&pkgtool_network);
}

/**
 * @brief 申请一个 TCP 监听句柄。
 *
 * @param bind_address 绑定地址；空字符串表示通配地址。
 * @param port TCP端口；0表示系统分配。
 * @param backlog 监听 backlog；必须大于0。
 * @param name 监听器名称；允许为空。
 * @param handler accepted 连接事件钩子；允许为空。
 * @param handler_context accepted 连接独立上下文；允许为空。
 * @param out_port 输出实际端口；允许为空。
 *
 * @return 0 成功；-1 表示未启动、参数无效或 socket 操作失败。
 *
 * @note 句柄归还使用 pkgtool_network_TCP_release_listener。
 */
struct listener_record *pkgtool_network_TCP_request_listen(const char *bind_address, uint16_t port,
                                                           int backlog, const char *name,
                                                           event_handler_t handler,
                                                           void *handler_context,
                                                           uint16_t *out_port) {
    struct listener_record *listener;

    listener = network_subsystem_listen(&pkgtool_network, bind_address, port, backlog, name,
                                        handler, handler_context, out_port);
    return listener;
}

/**
 * @brief 申请一个客户端 TCP 连接句柄。
 *
 * @param host 目标主机名或地址；不得为空。
 * @param port 目标TCP端口；不得为0。
 * @param name 连接名称；允许为空。
 * @param handler 当前连接事件钩子；允许为空。
 * @param handler_context 当前连接独立上下文；允许为空。
 *
 * @return 0 成功；-1 表示未启动、参数无效或连接失败。
 *
 * @note 句柄归还使用 pkgtool_network_TCP_release_connection。
 */
struct connection_record *pkgtool_network_TCP_request_connect(const char *host, uint16_t port,
                                                              const char *name,
                                                              event_handler_t handler,
                                                              void *handler_context) {
    struct connection_record *connection;

    connection =
        network_subsystem_connect(&pkgtool_network, host, port, name, handler, handler_context);
    return connection;
}

/**
 * @brief 通过连接句柄发送字节缓冲区。
 *
 * @param connection_handle 不透明连接句柄。
 * @param data 发送数据；长度为0时允许为空。
 * @param size 发送长度。
 * @param out_sent 输出已发送字节数；允许为空。
 *
 * @return 0 全部发送成功；-1 表示连接失效或发送失败。
 *
 * @note 失败时 out_sent 报告已发送字节数。
 */
int pkgtool_network_TCP_send(struct connection_record *connection_handle, const void *data,
                             size_t size, size_t *out_sent) {
    return network_subsystem_send(&pkgtool_network, connection_handle, data, size, out_sent);
}

/**
 * @brief 将TCP连接接收worker绑定到指定CPU核心。
 * @param connection_handle 活动连接。
 * @param cpu 从0开始的逻辑CPU编号。
 * @return 0成功；-1失败并设置errno。
 * @note 线程槽回收前会恢复创建时的原始亲和性。
 */
int pkgtool_network_TCP_connection_bind_cpu(struct connection_record *connection_handle,
                                            size_t cpu) {
    return network_subsystem_bind_connection_cpu(&pkgtool_network, connection_handle, cpu);
}

/**
 * @brief 返回TCP连接worker当前绑定的CPU核心。
 * @param connection_handle TCP连接。
 * @return CPU编号；-1未绑定；-2无效连接。
 * @note 返回受网络锁保护的瞬时状态。
 */
int pkgtool_network_TCP_connection_cpu_affinity(struct connection_record *connection_handle) {
    return network_subsystem_connection_bound_cpu(&pkgtool_network, connection_handle);
}

/**
 * @brief 设置TCP连接的收发超时。
 * @param connection_handle 活动连接。
 * @param timeout_ms 毫秒；0关闭超时。
 * @return 0成功；-1失败并设置errno。
 * @note 阻塞接收超时会转为 disconnected 事件。
 */
int pkgtool_network_TCP_connection_set_timeout(struct connection_record *connection_handle,
                                               uint32_t timeout_ms) {
    return network_subsystem_set_connection_timeout(&pkgtool_network, connection_handle,
                                                    timeout_ms);
}

/**
 * @brief 返回TCP连接当前超时。
 * @param connection_handle TCP连接。
 * @return 毫秒；-1未设置；-2无效句柄。
 * @note 受网络锁保护的瞬时状态。
 */
int pkgtool_network_TCP_connection_timeout(struct connection_record *connection_handle) {
    return network_subsystem_connection_timeout(&pkgtool_network, connection_handle);
}

/**
 * @brief Reads the borrowed protocol-owner context of one TCP connection.
 *
 * @param connection_handle TCP connection; may be NULL.
 * @return Borrowed context or NULL.
 */
void *pkgtool_network_TCP_connection_owner_context(
    struct connection_record *connection_handle) {
    return connection_record_get_owner_context(connection_handle);
}

/**
 * @brief Replaces the borrowed protocol-owner context of one TCP connection.
 *
 * @param connection_handle TCP connection.
 * @param context Borrowed context or NULL.
 * @return 0 on success; -1 for an invalid handle.
 */
int pkgtool_network_TCP_connection_set_owner_context(
    struct connection_record *connection_handle, void *context) {
    return connection_record_set_owner_context(
        connection_handle, context);
}

/**
 * @brief 归还一个 TCP 连接句柄。
 *
 * @param connection_handle 不透明连接句柄。
 *
 * @return 0 成功；-1 表示句柄失效或资源回收失败。
 *
 * @note 不得在网络事件回调内部调用。
 */
int pkgtool_network_TCP_release_connection(struct connection_record *connection_handle) {
    return network_subsystem_close_connection(&pkgtool_network, connection_handle) == 0 ? 0 : -1;
}

/**
 * @brief 申请绑定 UDP 记录。
 *
 * @param bind_address 本地绑定地址。
 * @param port 本地端口；0表示系统分配。
 * @param name 名称；允许为空。
 * @param handler 数据回调；允许为空。
 * @param handler_context 回调上下文；允许为空。
 * @param out_port 输出实际端口；允许为空。
 *
 * @return 成功返回 UDP 记录；失败返回 NULL 并设置 errno。
 *
 * @note 记录的归还使用 pkgtool_network_UDP_release。
 */
struct datagram_record *pkgtool_network_UDP_request_bind(
    const char *bind_address, uint16_t port, const char *name,
    void (*handler)(void *, struct datagram_record *, const char *, uint16_t, const void *, size_t),
    void *handler_context, uint16_t *out_port) {
    struct datagram_record *datagram;

    datagram = network_subsystem_request_datagram_bind(&pkgtool_network, bind_address, port, name,
                                                       handler, handler_context, out_port);
    return datagram;
}

/**
 * @brief 申请具有默认对端的 UDP 记录。
 *
 * @param host 默认对端主机。
 * @param port 默认对端端口。
 * @param name 名称；允许为空。
 * @param handler 数据回调；允许为空。
 * @param handler_context 回调上下文；允许为空。
 *
 * @return 成功返回 UDP 记录；失败返回 NULL 并设置 errno。
 *
 * @note 记录的归还使用 pkgtool_network_UDP_release。
 */
struct datagram_record *pkgtool_network_UDP_request_connect(
    const char *host, uint16_t port, const char *name,
    void (*handler)(void *, struct datagram_record *, const char *, uint16_t, const void *, size_t),
    void *handler_context) {
    struct datagram_record *datagram;

    datagram = network_subsystem_request_datagram_connect(&pkgtool_network, host, port, name,
                                                          handler, handler_context);
    return datagram;
}

/**
 * @brief 通过 UDP 记录发送数据报。
 *
 * @param datagram UDP 记录。
 * @param host 目标主机；已 connect 记录允许为空。
 * @param port 目标端口；已 connect 记录允许为0。
 * @param data 数据指针。
 * @param size 数据长度。
 * @param out_sent 输出发送长度；允许为空。
 *
 * @return 成功返回0；失败返回-1。
 *
 * @note 一次调用发送一个数据报。
 */
int pkgtool_network_UDP_send(struct datagram_record *datagram, const char *host, uint16_t port,
                             const void *data, size_t size, size_t *out_sent) {
    return network_subsystem_send_datagram(&pkgtool_network, datagram, host, port, data, size,
                                           out_sent);
}

/**
 * @brief 将UDP接收worker绑定到指定CPU核心。
 * @param datagram 活动UDP记录。
 * @param cpu 从0开始的逻辑CPU编号。
 * @return 0成功；-1失败并设置errno。
 * @note 只影响当前UDP记录。
 */
int pkgtool_network_UDP_bind_cpu(struct datagram_record *datagram, size_t cpu) {
    return network_subsystem_bind_datagram_cpu(&pkgtool_network, datagram, cpu);
}

/**
 * @brief 返回UDP接收worker当前绑定的CPU核心。
 * @param datagram UDP记录。
 * @return CPU编号；-1未绑定；-2无效记录。
 * @note 返回受网络锁保护的瞬时状态。
 */
int pkgtool_network_UDP_cpu_affinity(struct datagram_record *datagram) {
    return network_subsystem_datagram_bound_cpu(&pkgtool_network, datagram);
}

/**
 * @brief 归还 UDP 记录。
 *
 * @param datagram UDP 记录。
 *
 * @return 成功返回0；失败返回-1。
 *
 * @note 归还会停止接收 worker 并关闭 UDP socket。
 */
int pkgtool_network_UDP_release(struct datagram_record *datagram) {
    return network_subsystem_close_datagram(&pkgtool_network, datagram) == 0 ? 0 : -1;
}

/**
 * @brief 返回活动 UDP 数量。
 *
 * @return 返回当前数量；未启动时返回0。
 *
 * @note 只读统计。
 */
size_t pkgtool_network_UDP_count(void) {
    return network_subsystem_datagram_count(&pkgtool_network);
}

/**
 * @brief 返回第一条 TCP 连接。
 *
 * @return 返回连接指针；没有连接时返回 NULL。
 *
 * @note 仅用于受控遍历。
 */
struct connection_record *pkgtool_network_TCP_connection_first(void) {
    return network_subsystem_first_connection(&pkgtool_network);
}

/**
 * @brief 返回下一条 TCP 连接。
 *
 * @param connection 当前连接；不得为空。
 *
 * @return 返回下一条连接；末尾时返回 NULL。
 *
 * @note 仅用于受控遍历。
 */
struct connection_record *
pkgtool_network_TCP_connection_next(struct connection_record *connection) {
    return network_subsystem_next_connection(&pkgtool_network, connection);
}

/**
 * @brief 按名称查找 TCP 连接。
 *
 * @param name 名称；不得为空。
 *
 * @return 找到返回连接；否则返回 NULL。
 *
 * @note 名称不要求唯一。
 */
struct connection_record *pkgtool_network_TCP_connection_find(const char *name) {
    return network_subsystem_find_connection(&pkgtool_network, name);
}

/**
 * @brief 读取 TCP 连接名称。
 *
 * @param connection 连接记录；允许为空。
 *
 * @return 返回只读名称。
 *
 * @note 返回字符串不得修改。
 */
const char *pkgtool_network_TCP_connection_name(struct connection_record *connection) {
    return network_subsystem_connection_name(connection);
}

/**
 * @brief 返回 TCP 连接是否活动。
 *
 * @param connection 连接记录；允许为空。
 *
 * @return 活动返回1；否则返回0。
 *
 * @note 返回瞬时状态。
 */
int pkgtool_network_TCP_connection_active(struct connection_record *connection) {
    return network_subsystem_connection_active(connection);
}

/**
 * @brief 返回 TCP 连接是否正在关闭。
 *
 * @param connection 连接记录；允许为空。
 *
 * @return 正在关闭返回1；否则返回0。
 *
 * @note 返回瞬时状态。
 */
int pkgtool_network_TCP_connection_closing(struct connection_record *connection) {
    return network_subsystem_connection_closing(connection);
}

/**
 * @brief 返回第一条 TCP 监听器。
 *
 * @return 返回监听器；没有监听器时返回 NULL。
 *
 * @note 仅用于受控遍历。
 */
struct listener_record *pkgtool_network_TCP_listener_first(void) {
    return network_subsystem_first_listener(&pkgtool_network);
}

/**
 * @brief 返回下一条 TCP 监听器。
 *
 * @param listener 当前监听器；不得为空。
 *
 * @return 返回下一条监听器；末尾时返回 NULL。
 *
 * @note 仅用于受控遍历。
 */
struct listener_record *pkgtool_network_TCP_listener_next(struct listener_record *listener) {
    return network_subsystem_next_listener(&pkgtool_network, listener);
}

/**
 * @brief 按名称查找 TCP 监听器。
 *
 * @param name 名称；不得为空。
 *
 * @return 找到返回监听器；否则返回 NULL。
 *
 * @note 名称不要求唯一。
 */
struct listener_record *pkgtool_network_TCP_listener_find(const char *name) {
    return network_subsystem_find_listener(&pkgtool_network, name);
}

/**
 * @brief 读取 TCP 监听器名称。
 *
 * @param listener 监听记录；允许为空。
 *
 * @return 返回只读名称。
 *
 * @note 返回字符串不得修改。
 */
const char *pkgtool_network_TCP_listener_name(struct listener_record *listener) {
    return network_subsystem_listener_name(listener);
}

/**
 * @brief 返回 TCP 监听器是否正在关闭。
 *
 * @param listener 监听记录；允许为空。
 *
 * @return 正在关闭返回1；否则返回0。
 *
 * @note 返回瞬时状态。
 */
int pkgtool_network_TCP_listener_closing(struct listener_record *listener) {
    return network_subsystem_listener_closing(listener);
}

/**
 * @brief 将TCP监听worker绑定到指定CPU核心。
 * @param listener 活动监听器。
 * @param cpu 从0开始的逻辑CPU编号。
 * @return 0成功；-1失败并设置errno。
 * @note accepted连接使用独立worker，需要单独绑定。
 */
int pkgtool_network_TCP_listener_bind_cpu(struct listener_record *listener, size_t cpu) {
    return network_subsystem_bind_listener_cpu(&pkgtool_network, listener, cpu);
}

/**
 * @brief 返回TCP监听worker当前绑定的CPU核心。
 * @param listener TCP监听器。
 * @return CPU编号；-1未绑定；-2无效监听器。
 * @note 返回受网络锁保护的瞬时状态。
 */
int pkgtool_network_TCP_listener_cpu_affinity(struct listener_record *listener) {
    return network_subsystem_listener_bound_cpu(&pkgtool_network, listener);
}

/**
 * @brief 返回第一条 UDP 记录。
 *
 * @return 返回 UDP 记录；没有记录时返回 NULL。
 *
 * @note 仅用于受控遍历。
 */
struct datagram_record *pkgtool_network_UDP_first(void) {
    return network_subsystem_first_datagram(&pkgtool_network);
}

/**
 * @brief 返回下一条 UDP 记录。
 *
 * @param datagram 当前 UDP 记录；不得为空。
 *
 * @return 返回下一条记录；末尾时返回 NULL。
 *
 * @note 仅用于受控遍历。
 */
struct datagram_record *pkgtool_network_UDP_next(struct datagram_record *datagram) {
    return network_subsystem_next_datagram(&pkgtool_network, datagram);
}

/**
 * @brief 按名称查找 UDP 记录。
 *
 * @param name 名称；不得为空。
 *
 * @return 找到返回 UDP 记录；否则返回 NULL。
 *
 * @note 名称不要求唯一。
 */
struct datagram_record *pkgtool_network_UDP_find(const char *name) {
    return network_subsystem_find_datagram(&pkgtool_network, name);
}

/**
 * @brief 读取 UDP 记录名称。
 *
 * @param datagram UDP 记录；允许为空。
 *
 * @return 返回只读名称。
 *
 * @note 返回字符串不得修改。
 */
const char *pkgtool_network_UDP_name(struct datagram_record *datagram) {
    return network_subsystem_datagram_name(datagram);
}

/**
 * @brief 返回 UDP 记录是否活动。
 *
 * @param datagram UDP 记录；允许为空。
 *
 * @return 活动返回1；否则返回0。
 *
 * @note 返回瞬时状态。
 */
int pkgtool_network_UDP_active(struct datagram_record *datagram) {
    return network_subsystem_datagram_active(datagram);
}

/**
 * @brief 返回 UDP 记录是否具有默认对端。
 *
 * @param datagram UDP 记录；允许为空。
 *
 * @return 已 connect 返回1；否则返回0。
 *
 * @note 返回瞬时状态。
 */
int pkgtool_network_UDP_connected(struct datagram_record *datagram) {
    return network_subsystem_datagram_connected(datagram);
}

/**
 * @brief 返回 UDP 记录是否正在关闭。
 *
 * @param datagram UDP 记录；允许为空。
 *
 * @return 正在关闭返回1；否则返回0。
 *
 * @note 返回瞬时状态。
 */
int pkgtool_network_UDP_closing(struct datagram_record *datagram) {
    return network_subsystem_datagram_closing(datagram);
}

/**
 * @brief 返回 worker 槽总数。
 *
 * @return 返回配置总数。
 *
 * @note 调试统计。
 */
size_t pkgtool_network_debug_worker_count(void) {
    return network_subsystem_worker_count(&pkgtool_network);
}

/**
 * @brief 返回已租借 worker 数。
 *
 * @return 返回当前租借数。
 *
 * @note 调试统计。
 */
size_t pkgtool_network_debug_leased_worker_count(void) {
    return network_subsystem_leased_worker_count(&pkgtool_network);
}

/**
 * @brief 返回活动回调数量。
 *
 * @return 返回当前数量。
 *
 * @note 调试统计。
 */
size_t pkgtool_network_debug_callback_count(void) {
    return network_subsystem_callback_count(&pkgtool_network);
}

/**
 * @brief 检查内部一致性。
 *
 * @return 一致返回0；否则返回-1。
 *
 * @note 只读检查。
 */
int pkgtool_network_debug_check(void) {
    return network_subsystem_debug_check(&pkgtool_network);
}

/**
 * @brief 归还一个 TCP 监听句柄。
 *
 * @param listener_handle 不透明监听句柄。
 *
 * @return 0 成功；-1 表示句柄失效或资源回收失败。
 *
 * @note 归还后监听任务停止，监听句柄立即失效。
 */
int pkgtool_network_TCP_release_listener(struct listener_record *listener_handle) {
    return network_subsystem_close_listener(&pkgtool_network, listener_handle) == 0 ? 0 : -1;
}

/**
 * @brief 返回当前活动连接数量。
 *
 * @return 返回连接数量；未启动时返回0。
 *
 * @note 该值来自连接池计数。
 */
size_t pkgtool_network_TCP_connection_count(void) {
    return network_subsystem_connection_count(&pkgtool_network);
}

/**
 * @brief 返回当前活动监听器数量。
 *
 * @return 返回监听器数量；未启动时返回0。
 *
 * @note 该值来自监听记录计数。
 */
size_t pkgtool_network_TCP_listener_count(void) {
    return network_subsystem_listener_count(&pkgtool_network);
}
