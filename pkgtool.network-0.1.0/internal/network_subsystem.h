/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file network_subsystem.h
 * @brief Defines the package singleton and routing layer behind the public port API.
 * @note This object owns the sole network manager and serializes global init/release.
 */
#ifndef _NETWORK_SUBSYSTEM_H_
#define _NETWORK_SUBSYSTEM_H_

#include <stddef.h>
#include "network.h"

struct network_subsystem {
    int initialized;
    struct network network;
};

/**
 * @brief 读取 network_subsystem 的 initialized 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline int network_subsystem_get_initialized(struct network_subsystem *this) {
    return this->initialized;
}

/**
 * @brief 设置 network_subsystem 的 initialized 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param initialized 输入参数 initialized，有效范围由对象状态决定。
 *
 * @return 固定返回 0。
 *
 * @note 只写字段，不执行业务校验；调用者负责同步和生命周期。
 */
static inline int network_subsystem_set_initialized(struct network_subsystem *this,
                                                    int initialized) {
    this->initialized = initialized;
    return 0;
}

/**
 * @brief 读取 network_subsystem 的 network 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline struct network *network_subsystem_get_network(struct network_subsystem *this) {
    return &this->network;
}

/**
 * @brief 构造网络子系统包装对象。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 成功返回 0；失败返回 -1。
 *
 * @note 失败路径由构造函数回收已经获得的资源。
 */
static inline int network_subsystem_init(struct network_subsystem *this) {
    struct network_config config;

    if (this == NULL || network_subsystem_get_initialized(this)) {
        return -1;
    }
    memset(this, 0, sizeof(*this));
    (void)network_config_init(&config);
    (void)network_config_set_worker_count(&config, CONFIG_PKGTOOL_NETWORK_WORKER_COUNT);
    (void)network_config_set_connection_capacity(&config,
                                                 CONFIG_PKGTOOL_NETWORK_CONNECTION_CAPACITY);
    (void)network_config_set_receive_buffer_size(&config,
                                                 CONFIG_PKGTOOL_NETWORK_RECEIVE_BUFFER_SIZE);
    if (network_init(network_subsystem_get_network(this), &config) != 0) {
        (void)network_config_release(&config);
        return -1;
    }
    (void)network_config_release(&config);
    (void)network_subsystem_set_initialized(this, 1);
    return 0;
}

/**
 * @brief 析构网络子系统包装对象。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 成功返回 0；失败返回 -1。
 *
 * @note 调用者必须满足对象已停止或空闲等前置条件。
 */
static inline int network_subsystem_release(struct network_subsystem *this) {
    int result;

    if (this == NULL) {
        return -1;
    }
    if (!network_subsystem_get_initialized(this)) {
        (void)network_subsystem_set_initialized(this, 0);
        return 0;
    }
    result = network_release(network_subsystem_get_network(this));
    if (result == -1) {
        return -1;
    }
    (void)network_subsystem_set_initialized(this, 0);
    return result;
}

/**
 * @brief 通过内嵌管理器创建监听器。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param bind_address 绑定地址；空字符串表示通配。
 * @param port TCP端口；0表示系统分配。
 * @param backlog 监听 backlog；必须大于0。
 * @param name 以 NUL 结尾的名称；允许为空。
 * @param out_port 输出实际绑定端口。
 *
 * @return 成功返回监听记录指针；失败返回 NULL。
 *
 * @note 失败时不保证外部副作用已回滚，调用者必须检查返回值和对象状态。
 */
static inline struct listener_record *
network_subsystem_listen(struct network_subsystem *this, const char *bind_address, uint16_t port,
                         int backlog, const char *name, event_handler_t handler,
                         void *handler_context, uint16_t *out_port) {
    if (this == NULL || !network_subsystem_get_initialized(this)) {
        errno = EINVAL;
        return NULL;
    }
    return network_listen(network_subsystem_get_network(this), bind_address, port, backlog, name,
                          handler, handler_context, out_port);
}

/**
 * @brief 通过内嵌管理器建立连接。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param host 目标主机名或地址。
 * @param port TCP端口；0表示系统分配。
 * @param name 以 NUL 结尾的名称；允许为空。
 * @return 成功返回连接记录指针；失败返回 NULL。
 *
 * @note 失败时不保证外部副作用已回滚，调用者必须检查返回值和对象状态。
 */
static inline struct connection_record *
network_subsystem_connect(struct network_subsystem *this, const char *host, uint16_t port,
                          const char *name, event_handler_t handler, void *handler_context) {
    if (this == NULL || !network_subsystem_get_initialized(this)) {
        errno = EINVAL;
        return NULL;
    }
    return network_connect(network_subsystem_get_network(this), host, port, name, handler,
                           handler_context);
}

/**
 * @brief 通过内嵌管理器发送数据。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param connection 连接记录原始指针。
 * @param data 数据指针；长度为零时允许为空。
 * @param size 数据或缓冲区大小。
 * @param out_sent 输出已发送字节数。
 *
 * @return 成功返回 0；失败返回 -1。
 *
 * @note 失败时不保证外部副作用已回滚，调用者必须检查返回值和对象状态。
 */
static inline int network_subsystem_send(struct network_subsystem *this,
                                         struct connection_record *connection, const void *data,
                                         size_t size, size_t *out_sent) {
    if (!network_subsystem_get_initialized(this)) {
        return -1;
    }
    return network_send(network_subsystem_get_network(this), connection, data, size, out_sent);
}

/**
 * @brief Binds the worker of one TCP connection to a CPU core.
 *
 * @param this Subsystem object; must not be NULL.
 * @param connection Connection record; must be owned by this subsystem.
 * @param cpu Zero-based CPU index.
 *
 * @return Returns 0 on success; -1 for invalid state or affinity failure.
 *
 * @note Accepted connections remain unbound until explicitly configured.
 */
static inline int network_subsystem_bind_connection_cpu(struct network_subsystem *this,
                                                        struct connection_record *connection,
                                                        size_t cpu) {
    if (this == NULL || !network_subsystem_get_initialized(this)) {
        errno = EINVAL;
        return -1;
    }
    return network_bind_connection_cpu(network_subsystem_get_network(this), connection, cpu);
}

/**
 * @brief Reads the CPU core bound to one TCP connection worker.
 *
 * @param this Subsystem object; must not be NULL.
 * @param connection Connection record.
 *
 * @return Returns the CPU index, -1 when unrestricted, or -2 for invalid records.
 *
 * @note Read-only state projection.
 */
static inline int network_subsystem_connection_bound_cpu(struct network_subsystem *this,
                                                         struct connection_record *connection) {
    if (this == NULL || !network_subsystem_get_initialized(this)) {
        return -2;
    }
    return network_connection_bound_cpu(network_subsystem_get_network(this), connection);
}

/**
 * @brief Applies receive and send timeouts to one TCP connection.
 *
 * @param this Subsystem object; must not be NULL.
 * @param connection Active connection handle.
 * @param timeout_ms Timeout in milliseconds; 0 disables it.
 *
 * @return Returns 0 on success; -1 on failure.
 *
 * @note A timed-out receive becomes a disconnected event.
 */
static inline int network_subsystem_set_connection_timeout(struct network_subsystem *this,
                                                           struct connection_record *connection,
                                                           uint32_t timeout_ms) {
    if (this == NULL || !network_subsystem_get_initialized(this)) {
        return -1;
    }
    return network_set_connection_timeout(network_subsystem_get_network(this), connection,
                                          timeout_ms);
}

/**
 * @brief Reads the timeout configured on one TCP connection.
 *
 * @param this Subsystem object; must not be NULL.
 * @param connection Connection handle.
 *
 * @return Returns milliseconds, -1 when unset, or -2 for invalid input.
 *
 * @note Read-only state projection.
 */
static inline int network_subsystem_connection_timeout(struct network_subsystem *this,
                                                       struct connection_record *connection) {
    if (this == NULL || !network_subsystem_get_initialized(this)) {
        return -2;
    }
    return network_connection_timeout(network_subsystem_get_network(this), connection);
}

/**
 * @brief 通过内嵌管理器关闭连接。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param connection 连接记录原始指针。
 *
 * @return 成功返回 0；失败返回 -1。
 *
 * @note 失败时不保证外部副作用已回滚，调用者必须检查返回值和对象状态。
 */
static inline int network_subsystem_close_connection(struct network_subsystem *this,
                                                     struct connection_record *connection) {
    if (!network_subsystem_get_initialized(this)) {
        return -1;
    }
    return network_close_connection(network_subsystem_get_network(this), connection);
}

/**
 * @brief 通过内嵌管理器关闭监听器。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param listener 监听记录原始指针。
 *
 * @return 成功返回 0；失败返回 -1。
 *
 * @note 失败时不保证外部副作用已回滚，调用者必须检查返回值和对象状态。
 */
static inline int network_subsystem_close_listener(struct network_subsystem *this,
                                                   struct listener_record *listener) {
    if (!network_subsystem_get_initialized(this)) {
        return -1;
    }
    return network_close_listener(network_subsystem_get_network(this), listener);
}

/**
 * @brief Binds one TCP listener accept worker to a CPU core.
 *
 * @param this Subsystem object; must not be NULL.
 * @param listener Listener record; must be owned by this subsystem.
 * @param cpu Zero-based CPU index.
 *
 * @return Returns 0 on success; -1 for invalid state or affinity failure.
 *
 * @note Accepted connections use separate workers and are not automatically bound.
 */
static inline int network_subsystem_bind_listener_cpu(struct network_subsystem *this,
                                                      struct listener_record *listener,
                                                      size_t cpu) {
    if (this == NULL || !network_subsystem_get_initialized(this)) {
        errno = EINVAL;
        return -1;
    }
    return network_bind_listener_cpu(network_subsystem_get_network(this), listener, cpu);
}

/**
 * @brief Reads the CPU core bound to one TCP listener worker.
 *
 * @param this Subsystem object; must not be NULL.
 * @param listener Listener record.
 *
 * @return Returns the CPU index, -1 when unrestricted, or -2 for invalid records.
 *
 * @note Read-only state projection.
 */
static inline int network_subsystem_listener_bound_cpu(struct network_subsystem *this,
                                                       struct listener_record *listener) {
    if (this == NULL || !network_subsystem_get_initialized(this)) {
        return -2;
    }
    return network_listener_bound_cpu(network_subsystem_get_network(this), listener);
}

/**
 * @brief 通过子系统申请绑定 UDP 记录。
 *
 * @param this 子系统对象；不得为空。
 * @param bind_address 本地绑定地址。
 * @param port 本地端口；0表示系统分配。
 * @param name 名称；允许为空。
 * @param handler 数据回调；允许为空。
 * @param handler_context 回调上下文；允许为空。
 * @param out_port 输出实际端口；允许为空。
 *
 * @return 成功返回 UDP 记录；失败返回 NULL。
 *
 * @note 子系统必须已启动。
 */
static inline struct datagram_record *network_subsystem_request_datagram_bind(
    struct network_subsystem *this, const char *bind_address, uint16_t port, const char *name,
    void (*handler)(void *, struct datagram_record *, const char *, uint16_t, const void *, size_t),
    void *handler_context, uint16_t *out_port) {
    if (this == NULL || !network_subsystem_get_initialized(this)) {
        errno = EINVAL;
        return NULL;
    }
    return network_request_datagram_bind(network_subsystem_get_network(this), bind_address, port,
                                         name, handler, handler_context, out_port);
}

/**
 * @brief 通过子系统申请具有默认对端的 UDP 记录。
 *
 * @param this 子系统对象；不得为空。
 * @param host 默认对端主机。
 * @param port 默认对端端口。
 * @param name 名称；允许为空。
 * @param handler 数据回调；允许为空。
 * @param handler_context 回调上下文；允许为空。
 *
 * @return 成功返回 UDP 记录；失败返回 NULL。
 *
 * @note 子系统必须已启动。
 */
static inline struct datagram_record *network_subsystem_request_datagram_connect(
    struct network_subsystem *this, const char *host, uint16_t port, const char *name,
    void (*handler)(void *, struct datagram_record *, const char *, uint16_t, const void *, size_t),
    void *handler_context) {
    if (this == NULL || !network_subsystem_get_initialized(this)) {
        errno = EINVAL;
        return NULL;
    }
    return network_request_datagram_connect(network_subsystem_get_network(this), host, port, name,
                                            handler, handler_context);
}

/**
 * @brief 通过子系统发送 UDP 数据报。
 *
 * @param this 子系统对象；不得为空。
 * @param datagram UDP 记录；不得为空。
 * @param host 目标主机；已 connect 记录允许为空。
 * @param port 目标端口；已 connect 记录允许为0。
 * @param data 数据指针。
 * @param size 数据长度。
 * @param out_sent 输出发送长度；允许为空。
 *
 * @return 成功返回0；失败返回-1。
 *
 * @note 子系统必须已启动。
 */
static inline int network_subsystem_send_datagram(struct network_subsystem *this,
                                                  struct datagram_record *datagram,
                                                  const char *host, uint16_t port, const void *data,
                                                  size_t size, size_t *out_sent) {
    if (this == NULL || !network_subsystem_get_initialized(this)) {
        return -1;
    }
    return network_send_datagram(network_subsystem_get_network(this), datagram, host, port, data,
                                 size, out_sent);
}

/**
 * @brief Binds the receive worker of one UDP record to a CPU core.
 *
 * @param this Subsystem object; must not be NULL.
 * @param datagram UDP record; must be owned by this subsystem.
 * @param cpu Zero-based CPU index.
 *
 * @return Returns 0 on success; -1 for invalid state or affinity failure.
 *
 * @note Binding affects only the selected datagram record.
 */
static inline int network_subsystem_bind_datagram_cpu(struct network_subsystem *this,
                                                      struct datagram_record *datagram,
                                                      size_t cpu) {
    if (this == NULL || !network_subsystem_get_initialized(this)) {
        errno = EINVAL;
        return -1;
    }
    return network_bind_datagram_cpu(network_subsystem_get_network(this), datagram, cpu);
}

/**
 * @brief Reads the CPU core bound to one UDP receive worker.
 *
 * @param this Subsystem object; must not be NULL.
 * @param datagram UDP record.
 *
 * @return Returns the CPU index, -1 when unrestricted, or -2 for invalid records.
 *
 * @note Read-only state projection.
 */
static inline int network_subsystem_datagram_bound_cpu(struct network_subsystem *this,
                                                       struct datagram_record *datagram) {
    if (this == NULL || !network_subsystem_get_initialized(this)) {
        return -2;
    }
    return network_datagram_bound_cpu(network_subsystem_get_network(this), datagram);
}

/**
 * @brief 通过子系统关闭 UDP 记录。
 *
 * @param this 子系统对象；不得为空。
 * @param datagram UDP 记录；不得为空。
 *
 * @return 成功返回0；失败返回-1。
 *
 * @note 子系统必须已启动。
 */
static inline int network_subsystem_close_datagram(struct network_subsystem *this,
                                                   struct datagram_record *datagram) {
    if (this == NULL || !network_subsystem_get_initialized(this)) {
        return -1;
    }
    return network_close_datagram(network_subsystem_get_network(this), datagram);
}

/**
 * @brief 返回子系统 UDP 记录数量。
 *
 * @param this 子系统对象；允许为空。
 *
 * @return 返回当前数量。
 *
 * @note 未启动时返回0。
 */
static inline size_t network_subsystem_datagram_count(struct network_subsystem *this) {
    return this == NULL || !network_subsystem_get_initialized(this)
               ? 0U
               : network_datagram_count(network_subsystem_get_network(this));
}

/**
 * @brief 返回子系统活动连接数量。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回当前数量。
 *
 * @note 失败时不保证外部副作用已回滚，调用者必须检查返回值和对象状态。
 */
static inline size_t network_subsystem_connection_count(struct network_subsystem *this) {
    return network_subsystem_get_initialized(this)
               ? network_connection_count(network_subsystem_get_network(this))
               : 0U;
}

/**
 * @brief 返回子系统活动监听数量。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回当前数量。
 *
 * @note 失败时不保证外部副作用已回滚，调用者必须检查返回值和对象状态。
 */
static inline size_t network_subsystem_listener_count(struct network_subsystem *this) {
    return network_subsystem_get_initialized(this)
               ? network_listener_count(network_subsystem_get_network(this))
               : 0U;
}

/**
 * @brief 返回第一条 TCP 连接记录。
 *
 * @param this 子系统对象；允许为空。
 *
 * @return 返回链表头；没有连接或未初始化时返回 NULL。
 *
 * @note 遍历期间调用者不得并发 release 同一批连接。
 */
static inline struct connection_record *
network_subsystem_first_connection(struct network_subsystem *this) {
    struct connection_record *result;
    struct network *network;
    if (this == NULL || !network_subsystem_get_initialized(this)) {
        return NULL;
    }
    network = network_subsystem_get_network(this);
    pthread_mutex_lock(network_get_mutex(network));
    result = network_get_connection_head(network);
    pthread_mutex_unlock(network_get_mutex(network));
    return result;
}

/**
 * @brief 返回指定 TCP 连接之后的下一条连接。
 *
 * @param this 子系统对象；不得为空。
 * @param connection 当前连接；不得为空。
 *
 * @return 返回下一条连接；到达末尾或指针不属于当前管理器时返回 NULL。
 *
 * @note 遍历结果只保证在调用者控制释放期间有效。
 */
static inline struct connection_record *
network_subsystem_next_connection(struct network_subsystem *this,
                                  struct connection_record *connection) {
    struct connection_record *result = NULL;
    struct network *network;
    if (this == NULL || connection == NULL || !network_subsystem_get_initialized(this)) {
        return NULL;
    }
    network = network_subsystem_get_network(this);
    pthread_mutex_lock(network_get_mutex(network));
    if (network_find_connection_locked(network, connection) != NULL) {
        result = connection_record_get_next(connection);
    }
    pthread_mutex_unlock(network_get_mutex(network));
    return result;
}

/**
 * @brief 按名称查找第一条 TCP 连接。
 *
 * @param this 子系统对象；不得为空。
 * @param name 名称；不得为空。
 *
 * @return 找到返回连接；否则返回 NULL。
 *
 * @note 名称为空字符串时也可匹配未命名连接。
 */
static inline struct connection_record *
network_subsystem_find_connection(struct network_subsystem *this, const char *name) {
    struct connection_record *connection;
    struct connection_record *result = NULL;
    struct network *network;
    if (this == NULL || name == NULL || !network_subsystem_get_initialized(this)) {
        return NULL;
    }
    network = network_subsystem_get_network(this);
    pthread_mutex_lock(network_get_mutex(network));
    for (connection = network_get_connection_head(network); connection != NULL;
         connection = connection_record_get_next(connection)) {
        if (strcmp(connection_slot_get_name(connection_record_get_connection_slot(connection)),
                   name) == 0) {
            result = connection;
            break;
        }
    }
    pthread_mutex_unlock(network_get_mutex(network));
    return result;
}

/**
 * @brief 返回第一条 TCP 监听记录。
 *
 * @param this 子系统对象；允许为空。
 *
 * @return 返回链表头；无监听或未初始化时返回 NULL。
 *
 * @note 遍历期间不得并发 release 同一批监听器。
 */
static inline struct listener_record *
network_subsystem_first_listener(struct network_subsystem *this) {
    struct listener_record *result;
    struct network *network;
    if (this == NULL || !network_subsystem_get_initialized(this)) {
        return NULL;
    }
    network = network_subsystem_get_network(this);
    pthread_mutex_lock(network_get_mutex(network));
    result = network_get_listener_head(network);
    pthread_mutex_unlock(network_get_mutex(network));
    return result;
}

/**
 * @brief 返回指定监听器之后的下一条监听器。
 *
 * @param this 子系统对象；不得为空。
 * @param listener 当前监听器；不得为空。
 *
 * @return 返回下一条监听器；到达末尾或指针无效时返回 NULL。
 *
 * @note 遍历结果只保证在调用者控制释放期间有效。
 */
static inline struct listener_record *
network_subsystem_next_listener(struct network_subsystem *this, struct listener_record *listener) {
    struct listener_record *result = NULL;
    struct network *network;
    if (this == NULL || listener == NULL || !network_subsystem_get_initialized(this)) {
        return NULL;
    }
    network = network_subsystem_get_network(this);
    pthread_mutex_lock(network_get_mutex(network));
    if (network_find_listener_locked(network, listener) != NULL) {
        result = listener_record_get_next(listener);
    }
    pthread_mutex_unlock(network_get_mutex(network));
    return result;
}

/**
 * @brief 按名称查找 TCP 监听器。
 *
 * @param this 子系统对象；不得为空。
 * @param name 名称；不得为空。
 *
 * @return 找到返回监听器；否则返回 NULL。
 *
 * @note 返回第一条同名监听器。
 */
static inline struct listener_record *
network_subsystem_find_listener(struct network_subsystem *this, const char *name) {
    struct listener_record *listener;
    struct listener_record *result = NULL;
    struct network *network;
    if (this == NULL || name == NULL || !network_subsystem_get_initialized(this)) {
        return NULL;
    }
    network = network_subsystem_get_network(this);
    pthread_mutex_lock(network_get_mutex(network));
    for (listener = network_get_listener_head(network); listener != NULL;
         listener = listener_record_get_next(listener)) {
        if (strcmp(listener_record_get_name(listener), name) == 0) {
            result = listener;
            break;
        }
    }
    pthread_mutex_unlock(network_get_mutex(network));
    return result;
}

/**
 * @brief 返回第一条 UDP 记录。
 *
 * @param this 子系统对象；允许为空。
 *
 * @return 返回链表头；无 UDP 或未初始化时返回 NULL。
 *
 * @note 遍历期间不得并发 release 同一批 UDP 记录。
 */
static inline struct datagram_record *
network_subsystem_first_datagram(struct network_subsystem *this) {
    struct datagram_record *result;
    struct network *network;
    if (this == NULL || !network_subsystem_get_initialized(this)) {
        return NULL;
    }
    network = network_subsystem_get_network(this);
    pthread_mutex_lock(network_get_mutex(network));
    result = network_get_datagram_head(network);
    pthread_mutex_unlock(network_get_mutex(network));
    return result;
}

/**
 * @brief 返回指定 UDP 记录之后的下一条记录。
 *
 * @param this 子系统对象；不得为空。
 * @param datagram 当前 UDP 记录；不得为空。
 *
 * @return 返回下一条记录；到达末尾或指针无效时返回 NULL。
 *
 * @note 遍历结果只保证在调用者控制释放期间有效。
 */
static inline struct datagram_record *
network_subsystem_next_datagram(struct network_subsystem *this, struct datagram_record *datagram) {
    struct datagram_record *current;
    struct datagram_record *result = NULL;
    struct network *network;
    if (this == NULL || datagram == NULL || !network_subsystem_get_initialized(this)) {
        return NULL;
    }
    network = network_subsystem_get_network(this);
    pthread_mutex_lock(network_get_mutex(network));
    for (current = network_get_datagram_head(network); current != NULL;
         current = datagram_record_get_next(current)) {
        if (current == datagram) {
            result = datagram_record_get_next(current);
            break;
        }
    }
    pthread_mutex_unlock(network_get_mutex(network));
    return result;
}

/**
 * @brief 按名称查找 UDP 记录。
 *
 * @param this 子系统对象；不得为空。
 * @param name 名称；不得为空。
 *
 * @return 找到返回 UDP 记录；否则返回 NULL。
 *
 * @note 返回第一条同名记录。
 */
static inline struct datagram_record *
network_subsystem_find_datagram(struct network_subsystem *this, const char *name) {
    struct datagram_record *datagram;
    struct datagram_record *result = NULL;
    struct network *network;
    if (this == NULL || name == NULL || !network_subsystem_get_initialized(this)) {
        return NULL;
    }
    network = network_subsystem_get_network(this);
    pthread_mutex_lock(network_get_mutex(network));
    for (datagram = network_get_datagram_head(network); datagram != NULL;
         datagram = datagram_record_get_next(datagram)) {
        if (strcmp(datagram_record_get_name(datagram), name) == 0) {
            result = datagram;
            break;
        }
    }
    pthread_mutex_unlock(network_get_mutex(network));
    return result;
}

/**
 * @brief 读取 TCP 连接名称。
 *
 * @param connection 连接记录；允许为空。
 *
 * @return 返回名称；空指针时返回空字符串。
 *
 * @note 返回字符串由连接槽持有，不得修改。
 */
static inline const char *network_subsystem_connection_name(struct connection_record *connection) {
    return connection == NULL
               ? ""
               : connection_slot_get_name(connection_record_get_connection_slot(connection));
}

/**
 * @brief 读取 TCP 监听器名称。
 *
 * @param listener 监听记录；允许为空。
 *
 * @return 返回名称；空指针时返回空字符串。
 *
 * @note 返回字符串由监听记录持有，不得修改。
 */
static inline const char *network_subsystem_listener_name(struct listener_record *listener) {
    return listener == NULL ? "" : listener_record_get_name(listener);
}

/**
 * @brief 读取 UDP 记录名称。
 *
 * @param datagram UDP 记录；允许为空。
 *
 * @return 返回名称；空指针时返回空字符串。
 *
 * @note 返回字符串由 UDP 记录持有，不得修改。
 */
static inline const char *network_subsystem_datagram_name(struct datagram_record *datagram) {
    return datagram == NULL ? "" : datagram_record_get_name(datagram);
}

/**
 * @brief 返回 TCP 连接是否活动。
 *
 * @param connection 连接记录；允许为空。
 *
 * @return 活动返回1；否则返回0。
 *
 * @note 该状态是瞬时只读投影。
 */
static inline int network_subsystem_connection_active(struct connection_record *connection) {
    return connection != NULL && connection_record_get_active(connection) ? 1 : 0;
}

/**
 * @brief 返回 TCP 连接是否正在关闭。
 *
 * @param connection 连接记录；允许为空。
 *
 * @return 正在关闭返回1；否则返回0。
 *
 * @note 该状态是瞬时只读投影。
 */
static inline int network_subsystem_connection_closing(struct connection_record *connection) {
    return connection != NULL && connection_record_get_closing(connection) ? 1 : 0;
}

/**
 * @brief 返回 TCP 监听器是否正在关闭。
 *
 * @param listener 监听记录；允许为空。
 *
 * @return 正在关闭返回1；否则返回0。
 *
 * @note 该状态是瞬时只读投影。
 */
static inline int network_subsystem_listener_closing(struct listener_record *listener) {
    return listener != NULL && listener_record_get_closing(listener) ? 1 : 0;
}

/**
 * @brief 返回 UDP 记录是否活动。
 *
 * @param datagram UDP 记录；允许为空。
 *
 * @return 活动返回1；否则返回0。
 *
 * @note 该状态是瞬时只读投影。
 */
static inline int network_subsystem_datagram_active(struct datagram_record *datagram) {
    return datagram != NULL && datagram_record_get_active(datagram) ? 1 : 0;
}

/**
 * @brief 返回 UDP 记录是否具有默认对端。
 *
 * @param datagram UDP 记录；允许为空。
 *
 * @return 已 connect 返回1；否则返回0。
 *
 * @note 该状态是瞬时只读投影。
 */
static inline int network_subsystem_datagram_connected(struct datagram_record *datagram) {
    return datagram != NULL && datagram_record_get_connected(datagram) ? 1 : 0;
}

/**
 * @brief 返回 UDP 记录是否正在关闭。
 *
 * @param datagram UDP 记录；允许为空。
 *
 * @return 正在关闭返回1；否则返回0。
 *
 * @note 该状态是瞬时只读投影。
 */
static inline int network_subsystem_datagram_closing(struct datagram_record *datagram) {
    return datagram != NULL && datagram_record_get_closing(datagram) ? 1 : 0;
}

/**
 * @brief 返回线程池配置槽位总数。
 *
 * @param this 子系统对象；允许为空。
 *
 * @return 返回总数；未初始化时返回0。
 *
 * @note 调试统计，不改变资源状态。
 */
static inline size_t network_subsystem_worker_count(struct network_subsystem *this) {
    return this == NULL || !network_subsystem_get_initialized(this)
               ? 0U
               : thread_pool_get_slot_count(
                     network_get_workers(network_subsystem_get_network(this)));
}

/**
 * @brief 返回线程池当前租借数量。
 *
 * @param this 子系统对象；允许为空。
 *
 * @return 返回租借数；未初始化时返回0。
 *
 * @note 调试统计，不改变资源状态。
 */
static inline size_t network_subsystem_leased_worker_count(struct network_subsystem *this) {
    return this == NULL || !network_subsystem_get_initialized(this)
               ? 0U
               : thread_pool_get_leased_count(
                     network_get_workers(network_subsystem_get_network(this)));
}

/**
 * @brief 返回当前活动事件回调数量。
 *
 * @param this 子系统对象；允许为空。
 *
 * @return 返回活动回调数；未初始化时返回0。
 *
 * @note 调试统计，不改变资源状态。
 */
static inline size_t network_subsystem_callback_count(struct network_subsystem *this) {
    return this == NULL || !network_subsystem_get_initialized(this)
               ? 0U
               : network_get_callbacks_active(network_subsystem_get_network(this));
}

/**
 * @brief 执行管理器内部一致性检查。
 *
 * @param this 子系统对象；允许为空。
 *
 * @return 一致返回0；未初始化或计数/链表不一致返回-1。
 *
 * @note 检查当前列表长度、管理器计数和连接池活动槽计数。
 */
static inline int network_subsystem_debug_check(struct network_subsystem *this) {
    struct network *network;
    struct connection_record *connection;
    struct listener_record *listener;
    struct datagram_record *datagram;
    size_t connections = 0U;
    size_t listeners = 0U;
    size_t datagrams = 0U;
    int result = 0;
    if (this == NULL || !network_subsystem_get_initialized(this)) {
        return -1;
    }
    network = network_subsystem_get_network(this);
    pthread_mutex_lock(network_get_mutex(network));
    for (connection = network_get_connection_head(network); connection != NULL;
         connection = connection_record_get_next(connection)) {
        connections += 1U;
    }
    for (listener = network_get_listener_head(network); listener != NULL;
         listener = listener_record_get_next(listener)) {
        listeners += 1U;
    }
    for (datagram = network_get_datagram_head(network); datagram != NULL;
         datagram = datagram_record_get_next(datagram)) {
        datagrams += 1U;
    }
    if (connections != network_get_connection_count(network) ||
        listeners != network_get_listener_count(network) ||
        datagrams != network_get_datagram_count(network) ||
        connection_pool_count(network_get_connections(network)) != connections + datagrams) {
        result = -1;
    }
    pthread_mutex_unlock(network_get_mutex(network));
    return result;
}

#endif
