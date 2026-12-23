/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file network.h
 * @brief Defines the network manager that combines workers, socket slots, TCP and UDP records.
 * @note Slow I/O and user callbacks execute outside the manager mutex.
 */
#ifndef _NETWORK_H_
#define _NETWORK_H_

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <pthread.h>
#include <sched.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/epoll.h>
#include <sys/eventfd.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#include "../config/pkgtool_network_config.h"
#include "connection_pool.h"
#include "connection_record.h"
#include "datagram_record.h"
#include "listener_record.h"
#include "network_config.h"
#include "network_reactor.h"

struct network {
    pthread_mutex_t mutex;
    pthread_cond_t changed;
    struct thread_pool workers;
    struct connection_pool connections;
    struct network_reactor reactor;
    size_t receive_buffer_size;
    struct connection_record *connection_head;
    struct listener_record *listener_head;
    struct datagram_record *datagram_head;
    size_t connection_count;
    size_t listener_count;
    size_t datagram_count;
    size_t callbacks_active;
    bool running;
};

static inline uint64_t network_reactor_now_ms(void);

static inline int network_reactor_wake(struct network *this);

static inline struct connection_record *network_add_reactor_connection(
    struct network *this, int socket_handle, enum connection_role role,
    const char *name, event_handler_t handler, void *handler_context);

/**
 * @brief 读取 network 的 mutex 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline pthread_mutex_t *network_get_mutex(struct network *this) {
    return &this->mutex;
}

/**
 * @brief 读取 network 的 changed 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline pthread_cond_t *network_get_changed(struct network *this) {
    return &this->changed;
}

/**
 * @brief 读取 network 的 workers 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline struct thread_pool *network_get_workers(struct network *this) {
    return &this->workers;
}

/**
 * @brief 读取 network 的 connections 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline struct connection_pool *network_get_connections(struct network *this) {
    return &this->connections;
}

/**
 * @brief Reads the TCP listener/accepted-connection reactor.
 *
 * @param this Network manager; must not be NULL.
 * @return Embedded reactor.
 */
static inline struct network_reactor *network_get_reactor(
    struct network *this) {
    return &this->reactor;
}

/**
 * @brief 读取 network 的 receive buffer size 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline size_t network_get_receive_buffer_size(struct network *this) {
    return this->receive_buffer_size;
}

/**
 * @brief 设置 network 的 receive buffer size 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param size 数据或缓冲区大小。
 *
 * @return 固定返回 0。
 *
 * @note 只写字段，不执行业务校验；调用者负责同步和生命周期。
 */
static inline int network_set_receive_buffer_size(struct network *this, size_t size) {
    this->receive_buffer_size = size;
    return 0;
}

/**
 * @brief 读取 network 的 connection head 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline struct connection_record *network_get_connection_head(struct network *this) {
    return this->connection_head;
}

/**
 * @brief 设置 network 的 connection head 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param head 链表头指针。
 *
 * @return 固定返回 0。
 *
 * @note 只写字段，不执行业务校验；调用者负责同步和生命周期。
 */
static inline int network_set_connection_head(struct network *this,
                                              struct connection_record *head) {
    this->connection_head = head;
    return 0;
}

/**
 * @brief 读取 network 的 listener head 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline struct listener_record *network_get_listener_head(struct network *this) {
    return this->listener_head;
}

/**
 * @brief 设置 network 的 listener head 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param head 链表头指针。
 *
 * @return 固定返回 0。
 *
 * @note 只写字段，不执行业务校验；调用者负责同步和生命周期。
 */
static inline int network_set_listener_head(struct network *this, struct listener_record *head) {
    this->listener_head = head;
    return 0;
}

/**
 * @brief 读取 network 的 datagram head 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回 UDP 记录链表头。
 *
 * @note 只读访问。
 */
static inline struct datagram_record *network_get_datagram_head(struct network *this) {
    return this->datagram_head;
}

/**
 * @brief 设置 network 的 datagram head 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param head UDP 记录链表头。
 *
 * @return 固定返回 0。
 *
 * @note 只写字段，调用者负责同步。
 */
static inline int network_set_datagram_head(struct network *this, struct datagram_record *head) {
    this->datagram_head = head;
    return 0;
}

/**
 * @brief 读取 network 的 connection count 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline size_t network_get_connection_count(struct network *this) {
    return this->connection_count;
}

/**
 * @brief 设置 network 的 connection count 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param count 数量值。
 *
 * @return 固定返回 0。
 *
 * @note 只写字段，不执行业务校验；调用者负责同步和生命周期。
 */
static inline int network_set_connection_count(struct network *this, size_t count) {
    this->connection_count = count;
    return 0;
}

/**
 * @brief 读取 network 的 listener count 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline size_t network_get_listener_count(struct network *this) {
    return this->listener_count;
}

/**
 * @brief 设置 network 的 listener count 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param count 数量值。
 *
 * @return 固定返回 0。
 *
 * @note 只写字段，不执行业务校验；调用者负责同步和生命周期。
 */
static inline int network_set_listener_count(struct network *this, size_t count) {
    this->listener_count = count;
    return 0;
}

/**
 * @brief 读取 network 的 datagram count 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回当前 UDP 记录数量。
 *
 * @note 只读访问。
 */
static inline size_t network_get_datagram_count(struct network *this) {
    return this->datagram_count;
}

/**
 * @brief 设置 network 的 datagram count 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param count 数量值。
 *
 * @return 固定返回 0。
 *
 * @note 只写字段，调用者负责同步。
 */
static inline int network_set_datagram_count(struct network *this, size_t count) {
    this->datagram_count = count;
    return 0;
}

/**
 * @brief 读取 network 的 callbacks active 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline size_t network_get_callbacks_active(struct network *this) {
    return this->callbacks_active;
}

/**
 * @brief 设置 network 的 callbacks active 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param count 数量值。
 *
 * @return 固定返回 0。
 *
 * @note 只写字段，不执行业务校验；调用者负责同步和生命周期。
 */
static inline int network_set_callbacks_active(struct network *this, size_t count) {
    this->callbacks_active = count;
    return 0;
}

/**
 * @brief 读取 network 的 running 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline bool network_get_running(struct network *this) {
    return this->running;
}

/**
 * @brief 设置 network 的 running 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param running 对象是否运行。
 *
 * @return 固定返回 0。
 *
 * @note 只写字段，不执行业务校验；调用者负责同步和生命周期。
 */
static inline int network_set_running(struct network *this, bool running) {
    this->running = running;
    return 0;
}

/**
 * @brief 在持有网络管理器锁时确认连接记录属于当前管理器。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param target 待确认的连接记录指针；允许为空。
 *
 * @return 成功返回 0；失败返回 -1。
 *
 * @note 调用者必须已经持有对应锁；未找到时返回 NULL。
 */
static inline struct connection_record *
network_find_connection_locked(struct network *this, struct connection_record *target) {
    struct connection_record *connection;

    if (this == NULL || target == NULL) {
        return NULL;
    }
    for (connection = network_get_connection_head(this); connection != NULL;
         connection = connection_record_get_next(connection)) {
        if (connection == target) {
            return target;
        }
    }
    return NULL;
}

/**
 * @brief 在持有网络管理器锁时确认监听记录属于当前管理器。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param target 待确认的监听记录指针；允许为空。
 *
 * @return 成功返回 0；失败返回 -1。
 *
 * @note 调用者必须已经持有对应锁；未找到时返回 NULL。
 */
static inline struct listener_record *network_find_listener_locked(struct network *this,
                                                                   struct listener_record *target) {
    struct listener_record *listener;

    if (this == NULL || target == NULL) {
        return NULL;
    }
    for (listener = network_get_listener_head(this); listener != NULL;
         listener = listener_record_get_next(listener)) {
        if (listener == target) {
            return target;
        }
    }
    return NULL;
}

/**
 * @brief Confirms that one UDP record belongs to the network manager while locked.
 *
 * @param this Network manager; must not be NULL.
 * @param target Datagram record; may be NULL.
 *
 * @return Returns target when found; otherwise NULL.
 *
 * @note The caller must hold the network mutex.
 */
static inline struct datagram_record *network_find_datagram_locked(struct network *this,
                                                                   struct datagram_record *target) {
    struct datagram_record *datagram;

    if (this == NULL || target == NULL) {
        return NULL;
    }
    for (datagram = network_get_datagram_head(this); datagram != NULL;
         datagram = datagram_record_get_next(datagram)) {
        if (datagram == target) {
            return target;
        }
    }
    return NULL;
}

/**
 * @brief Applies process-allowed CPU affinity to the reactor thread.
 *
 * @param this Network manager.
 * @param cpu Zero-based logical CPU.
 * @return 0 on success; -1 for invalid CPU or affinity failure.
 */
static inline int network_reactor_bind_thread_cpu(
    struct network *this, size_t cpu) {
    struct network_reactor *reactor;
    cpu_set_t allowed;
    cpu_set_t selected;
    if (this == NULL || cpu >= CPU_SETSIZE)
        return -1;
    reactor = network_get_reactor(this);
    if (!network_reactor_get_thread_started(reactor))
        return -1;
    CPU_ZERO(&allowed);
    if (sched_getaffinity(0, sizeof(allowed), &allowed) != 0 ||
        !CPU_ISSET((int)cpu, &allowed))
        return -1;
    CPU_ZERO(&selected);
    CPU_SET((int)cpu, &selected);
    if (pthread_setaffinity_np(
            reactor->thread, sizeof(selected), &selected) != 0)
        return -1;
    (void)network_reactor_set_bound_cpu(reactor, (int)cpu);
    return 0;
}

/**
 * @brief Binds the receive worker of one TCP connection to a CPU core.
 *
 * @param this Network manager; must not be NULL.
 * @param connection Connection record; must be active and owned by this manager.
 * @param cpu Zero-based CPU index.
 *
 * @return Returns 0 on success; -1 for invalid or closing records or affinity failure.
 *
 * @note The network and thread-pool locks remain ordered during the OS call.
 */
static inline int network_bind_connection_cpu(struct network *this,
                                              struct connection_record *connection, size_t cpu) {
    int result;

    if (this == NULL || connection == NULL) {
        errno = EINVAL;
        return -1;
    }
    pthread_mutex_lock(network_get_mutex(this));
    connection = network_find_connection_locked(this, connection);
    if (connection == NULL || connection_record_get_closing(connection)) {
        pthread_mutex_unlock(network_get_mutex(this));
        errno = EINVAL;
        return -1;
    }
    if (connection_record_get_reactor_owned(connection)) {
        pthread_mutex_unlock(network_get_mutex(this));
        result = network_reactor_bind_thread_cpu(this, cpu);
        return result;
    }
    if (connection_record_get_worker_slot(connection) == NULL) {
        pthread_mutex_unlock(network_get_mutex(this));
        errno = EINVAL;
        return -1;
    }
    result = thread_pool_bind_cpu(network_get_workers(this),
                                  connection_record_get_worker_slot(connection), cpu);
    pthread_mutex_unlock(network_get_mutex(this));
    return result;
}

/**
 * @brief Reads the CPU core bound to one TCP connection worker.
 *
 * @param this Network manager; must not be NULL.
 * @param connection Connection record; must be owned by this manager.
 *
 * @return Returns the CPU index, -1 when unrestricted, or -2 for invalid records.
 *
 * @note This is a state snapshot, not a permanent ownership guarantee.
 */
static inline int network_connection_bound_cpu(struct network *this,
                                               struct connection_record *connection) {
    int cpu;

    if (this == NULL || connection == NULL) {
        return -2;
    }
    pthread_mutex_lock(network_get_mutex(this));
    connection = network_find_connection_locked(this, connection);
    if (connection == NULL) {
        pthread_mutex_unlock(network_get_mutex(this));
        return -2;
    }
    if (connection_record_get_reactor_owned(connection)) {
        cpu = network_reactor_get_bound_cpu(network_get_reactor(this));
        pthread_mutex_unlock(network_get_mutex(this));
        return cpu;
    }
    if (connection_record_get_worker_slot(connection) == NULL) {
        pthread_mutex_unlock(network_get_mutex(this));
        return -2;
    }
    cpu = thread_pool_bound_cpu(network_get_workers(this),
                                connection_record_get_worker_slot(connection));
    pthread_mutex_unlock(network_get_mutex(this));
    return cpu;
}

/**
 * @brief Applies receive and send timeouts to one TCP connection.
 *
 * @param this Network manager; must not be NULL.
 * @param connection Connection record; must be active.
 * @param timeout_ms Timeout in milliseconds; 0 disables the timeout.
 *
 * @return Returns 0 on success; -1 for invalid records or setsockopt failure.
 *
 * @note A timed-out blocking receive is delivered as a disconnected event.
 */
static inline int network_set_connection_timeout(struct network *this,
                                                 struct connection_record *connection,
                                                 uint32_t timeout_ms) {
    struct timeval timeout;
    int socket_handle;

    if (this == NULL || connection == NULL) {
        errno = EINVAL;
        return -1;
    }
    pthread_mutex_lock(network_get_mutex(this));
    connection = network_find_connection_locked(this, connection);
    if (connection == NULL || connection_record_get_closing(connection)) {
        pthread_mutex_unlock(network_get_mutex(this));
        errno = EINVAL;
        return -1;
    }
    if (connection_record_get_reactor_owned(connection)) {
        (void)connection_record_set_timeout_ms(connection, timeout_ms);
        (void)connection_record_set_deadline_ms(
            connection,
            timeout_ms == 0U ? 0U :
                network_reactor_now_ms() + timeout_ms);
        pthread_mutex_unlock(network_get_mutex(this));
        (void)network_reactor_wake(this);
        return 0;
    }
    socket_handle = connection_record_get_socket(connection);
    timeout.tv_sec = (time_t)(timeout_ms / 1000U);
    timeout.tv_usec = (suseconds_t)((timeout_ms % 1000U) * 1000U);
    if (setsockopt(socket_handle, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) != 0 ||
        setsockopt(socket_handle, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout)) != 0) {
        pthread_mutex_unlock(network_get_mutex(this));
        return -1;
    }
    (void)connection_record_set_timeout_ms(connection, timeout_ms);
    pthread_mutex_unlock(network_get_mutex(this));
    return 0;
}

/**
 * @brief Enables TCP_NODELAY for one connected stream socket.
 *
 * @param this Network manager used for object-style dispatch.
 * @param socket_handle Connected TCP socket.
 * @return 0 on success; -1 for invalid input or setsockopt failure.
 *
 * @note Request/response protocols frequently enqueue several small frames.
 *       Disabling Nagle prevents delayed-ACK interactions from adding tens of
 *       milliseconds to otherwise complete loopback responses.
 */
static inline int network_set_tcp_nodelay(
    struct network *this, int socket_handle) {
    int enabled = 1;
    (void)this;
    if (socket_handle < 0)
        return -1;
    return setsockopt(
        socket_handle, IPPROTO_TCP, TCP_NODELAY,
        &enabled, (socklen_t)sizeof(enabled));
}

/**
 * @brief Reads the timeout configured on one TCP connection.
 *
 * @param this Network manager; must not be NULL.
 * @param connection Connection record owned by this manager.
 *
 * @return Returns the timeout in milliseconds, -1 when unset, or -2 for invalid input.
 *
 * @note This is a protected state snapshot.
 */
static inline int network_connection_timeout(struct network *this,
                                             struct connection_record *connection) {
    uint32_t timeout_ms;

    if (this == NULL || connection == NULL) {
        return -2;
    }
    pthread_mutex_lock(network_get_mutex(this));
    connection = network_find_connection_locked(this, connection);
    if (connection == NULL) {
        pthread_mutex_unlock(network_get_mutex(this));
        return -2;
    }
    timeout_ms = connection_record_get_timeout_ms(connection);
    pthread_mutex_unlock(network_get_mutex(this));
    return timeout_ms == 0U ? -1 : (int)timeout_ms;
}

/**
 * @brief Binds the reactor serving one TCP listener to a CPU core.
 *
 * @param this Network manager; must not be NULL.
 * @param listener Listener record; must be active and owned by this manager.
 * @param cpu Zero-based CPU index.
 *
 * @return Returns 0 on success; -1 for invalid or closing records or affinity failure.
 *
 * @note Listener and its accepted connections share the same reactor affinity.
 */
static inline int network_bind_listener_cpu(struct network *this, struct listener_record *listener,
                                            size_t cpu) {
    int result;

    if (this == NULL || listener == NULL) {
        errno = EINVAL;
        return -1;
    }
    pthread_mutex_lock(network_get_mutex(this));
    listener = network_find_listener_locked(this, listener);
    if (listener == NULL || listener_record_get_closing(listener)) {
        pthread_mutex_unlock(network_get_mutex(this));
        errno = EINVAL;
        return -1;
    }
    if (listener_record_get_worker_slot(listener) == NULL) {
        pthread_mutex_unlock(network_get_mutex(this));
        return network_reactor_bind_thread_cpu(this, cpu);
    }
    result = thread_pool_bind_cpu(network_get_workers(this),
                                  listener_record_get_worker_slot(listener), cpu);
    pthread_mutex_unlock(network_get_mutex(this));
    return result;
}

/**
 * @brief Reads the CPU core bound to one TCP listener reactor.
 *
 * @param this Network manager; must not be NULL.
 * @param listener Listener record; must be owned by this manager.
 *
 * @return Returns the CPU index, -1 when unrestricted, or -2 for invalid records.
 *
 * @note This is a state snapshot.
 */
static inline int network_listener_bound_cpu(struct network *this,
                                             struct listener_record *listener) {
    int cpu;

    if (this == NULL || listener == NULL) {
        return -2;
    }
    pthread_mutex_lock(network_get_mutex(this));
    listener = network_find_listener_locked(this, listener);
    if (listener == NULL) {
        pthread_mutex_unlock(network_get_mutex(this));
        return -2;
    }
    if (listener_record_get_worker_slot(listener) == NULL) {
        cpu = network_reactor_get_bound_cpu(network_get_reactor(this));
        pthread_mutex_unlock(network_get_mutex(this));
        return cpu;
    }
    cpu =
        thread_pool_bound_cpu(network_get_workers(this), listener_record_get_worker_slot(listener));
    pthread_mutex_unlock(network_get_mutex(this));
    return cpu;
}

/**
 * @brief Binds the receive worker of one UDP record to a CPU core.
 *
 * @param this Network manager; must not be NULL.
 * @param datagram Datagram record; must be active and owned by this manager.
 * @param cpu Zero-based CPU index.
 *
 * @return Returns 0 on success; -1 for invalid or closing records or affinity failure.
 *
 * @note Binding changes only this record's worker.
 */
static inline int network_bind_datagram_cpu(struct network *this, struct datagram_record *datagram,
                                            size_t cpu) {
    int result;

    if (this == NULL || datagram == NULL) {
        errno = EINVAL;
        return -1;
    }
    pthread_mutex_lock(network_get_mutex(this));
    datagram = network_find_datagram_locked(this, datagram);
    if (datagram == NULL || datagram_record_get_closing(datagram) ||
        datagram_record_get_worker_slot(datagram) == NULL) {
        pthread_mutex_unlock(network_get_mutex(this));
        errno = EINVAL;
        return -1;
    }
    result = thread_pool_bind_cpu(network_get_workers(this),
                                  datagram_record_get_worker_slot(datagram), cpu);
    pthread_mutex_unlock(network_get_mutex(this));
    return result;
}

/**
 * @brief Reads the CPU core bound to one UDP receive worker.
 *
 * @param this Network manager; must not be NULL.
 * @param datagram Datagram record; must be owned by this manager.
 *
 * @return Returns the CPU index, -1 when unrestricted, or -2 for invalid records.
 *
 * @note This is a state snapshot.
 */
static inline int network_datagram_bound_cpu(struct network *this,
                                             struct datagram_record *datagram) {
    int cpu;

    if (this == NULL || datagram == NULL) {
        return -2;
    }
    pthread_mutex_lock(network_get_mutex(this));
    datagram = network_find_datagram_locked(this, datagram);
    if (datagram == NULL || datagram_record_get_worker_slot(datagram) == NULL) {
        pthread_mutex_unlock(network_get_mutex(this));
        return -2;
    }
    cpu =
        thread_pool_bound_cpu(network_get_workers(this), datagram_record_get_worker_slot(datagram));
    pthread_mutex_unlock(network_get_mutex(this));
    return cpu;
}

/**
 * @brief 在不持有管理器锁时派发网络事件。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param event 事件编号或类型。
 * @param connection 连接记录原始指针。
 * @param data 数据指针；长度为零时允许为空。
 * @param data_size 数据长度。
 * @param system_error 系统错误码；0表示正常。
 *
 * @return 成功返回 0；失败返回 -1。
 *
 * @note 失败时不保证外部副作用已回滚，调用者必须检查返回值和对象状态。
 */
static inline int network_dispatch(struct network *this, enum event event,
                                   struct connection_record *connection, const void *data,
                                   size_t data_size, int system_error) {
    event_handler_t handler;
    void *context;

    pthread_mutex_lock(network_get_mutex(this));
    handler = connection_record_get_event_handler(connection);
    context = connection_record_get_event_context(connection);
    if (!network_get_running(this) || handler == NULL) {
        pthread_mutex_unlock(network_get_mutex(this));
        return 0;
    }
    (void)network_set_callbacks_active(this, network_get_callbacks_active(this) + 1U);
    pthread_mutex_unlock(network_get_mutex(this));

    handler(context, event, connection, data, data_size, system_error);

    pthread_mutex_lock(network_get_mutex(this));
    (void)network_set_callbacks_active(this, network_get_callbacks_active(this) - 1U);
    pthread_cond_broadcast(network_get_changed(this));
    pthread_mutex_unlock(network_get_mutex(this));
    return 0;
}

/**
 * @brief Reads a monotonic millisecond clock.
 *
 * @return Milliseconds, or 0 when the clock is unavailable.
 */
static inline uint64_t network_reactor_now_ms(void) {
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0)
        return 0U;
    return (uint64_t)now.tv_sec * 1000U +
        (uint64_t)now.tv_nsec / 1000000U;
}

/**
 * @brief Enables nonblocking mode on one socket.
 *
 * @param socket_handle Socket descriptor.
 * @return 0 on success; -1 on fcntl failure.
 */
static inline int network_reactor_set_nonblocking(int socket_handle) {
    int flags;
    if (socket_handle < 0)
        return -1;
    flags = fcntl(socket_handle, F_GETFL, 0);
    if (flags < 0)
        return -1;
    return fcntl(socket_handle, F_SETFL, flags | O_NONBLOCK) == 0 ? 0 : -1;
}

/**
 * @brief Wakes the reactor thread.
 *
 * @param this Network manager.
 * @return 0 on success; -1 when the wake descriptor is unavailable.
 */
static inline int network_reactor_wake(struct network *this) {
    uint64_t value = 1U;
    int wake_fd;
    ssize_t written;
    if (this == NULL)
        return -1;
    wake_fd = network_reactor_get_wake_fd(network_get_reactor(this));
    if (wake_fd < 0)
        return -1;
    do {
        written = write(wake_fd, &value, sizeof(value));
    } while (written < 0 && errno == EINTR);
    return written == (ssize_t)sizeof(value) ||
        (written < 0 && errno == EAGAIN) ? 0 : -1;
}

/**
 * @brief Updates one reactor connection's epoll interest.
 *
 * @param this Network manager.
 * @param connection Reactor-owned connection.
 * @return 0 on success; -1 on epoll failure.
 *
 * @note The caller must hold the network mutex.
 */
static inline int network_reactor_update_interest_locked(
    struct network *this, struct connection_record *connection) {
    struct epoll_event event;
    if (this == NULL || connection == NULL ||
        !connection_record_get_reactor_owned(connection))
        return -1;
    if (!connection_record_get_reactor_attached(connection))
        return 0;
    memset(&event, 0, sizeof(event));
    event.events = EPOLLIN | EPOLLRDHUP;
    if (connection_record_get_write_head(connection) != NULL)
        event.events |= EPOLLOUT;
    if (connection_record_get_write_head(connection) != NULL)
        event.events |= EPOLLOUT;
    event.data.fd = connection_record_get_socket(connection);
    return epoll_ctl(
        network_reactor_get_epoll_fd(network_get_reactor(this)),
        EPOLL_CTL_MOD, event.data.fd, &event);
}

/**
 * @brief Attaches one reactor-owned connection.
 *
 * @param this Network manager.
 * @param connection Reactor connection.
 * @return 0 on success; -1 on nonblocking or epoll failure.
 *
 * @note The caller must hold the network mutex.
 */
static inline int network_reactor_attach_connection_locked(
    struct network *this, struct connection_record *connection) {
    struct epoll_event event;
    int socket_handle;
    if (this == NULL || connection == NULL ||
        !network_reactor_get_running(network_get_reactor(this)))
        return -1;
    socket_handle = connection_record_get_socket(connection);
    if (network_reactor_set_nonblocking(socket_handle) != 0)
        return -1;
    memset(&event, 0, sizeof(event));
    event.events = EPOLLIN | EPOLLRDHUP;
    event.data.fd = socket_handle;
    if (epoll_ctl(
            network_reactor_get_epoll_fd(network_get_reactor(this)),
            EPOLL_CTL_ADD, socket_handle, &event) != 0)
        return -1;
    (void)connection_record_set_reactor_attached(connection, true);
    (void)network_reactor_wake(this);
    return 0;
}

/**
 * @brief Detaches one reactor-owned connection.
 *
 * @param this Network manager.
 * @param connection Reactor connection.
 * @return 0 on success; -1 for invalid input.
 *
 * @note The caller must hold the network mutex.
 */
static inline int network_reactor_detach_connection_locked(
    struct network *this, struct connection_record *connection) {
    struct network_reactor *reactor;
    int epoll_fd;
    int socket_handle;
    if (this == NULL || connection == NULL)
        return -1;
    reactor = network_get_reactor(this);
    epoll_fd = network_reactor_get_epoll_fd(reactor);
    socket_handle = connection_record_get_socket(connection);
    if (epoll_fd >= 0 && socket_handle >= 0 &&
        connection_record_get_reactor_attached(connection))
        (void)epoll_ctl(epoll_fd, EPOLL_CTL_DEL, socket_handle, NULL);
    (void)connection_record_set_reactor_attached(connection, false);
    (void)network_reactor_wake(this);
    return 0;
}

/**
 * @brief Attaches one listener socket to the reactor.
 *
 * @param this Network manager.
 * @param listener Listener record.
 * @return 0 on success; -1 on nonblocking or epoll failure.
 *
 * @note The caller must hold the network mutex.
 */
static inline int network_reactor_attach_listener_locked(
    struct network *this, struct listener_record *listener) {
    struct epoll_event event;
    int socket_handle;
    if (this == NULL || listener == NULL ||
        !network_reactor_get_running(network_get_reactor(this)))
        return -1;
    socket_handle = listener_record_get_socket(listener);
    if (network_reactor_set_nonblocking(socket_handle) != 0)
        return -1;
    memset(&event, 0, sizeof(event));
    event.events = EPOLLIN;
    event.data.fd = socket_handle;
    if (epoll_ctl(
            network_reactor_get_epoll_fd(network_get_reactor(this)),
            EPOLL_CTL_ADD, socket_handle, &event) != 0)
        return -1;
    (void)network_reactor_wake(this);
    return 0;
}

/**
 * @brief Removes one listener from the reactor.
 *
 * @param this Network manager.
 * @param listener Listener record.
 * @return 0 on success; -1 for invalid input.
 *
 * @note The caller must hold the network mutex.
 */
static inline int network_reactor_detach_listener_locked(
    struct network *this, struct listener_record *listener) {
    int epoll_fd;
    int socket_handle;
    if (this == NULL || listener == NULL)
        return -1;
    epoll_fd = network_reactor_get_epoll_fd(network_get_reactor(this));
    socket_handle = listener_record_get_socket(listener);
    if (epoll_fd >= 0 && socket_handle >= 0)
        (void)epoll_ctl(epoll_fd, EPOLL_CTL_DEL, socket_handle, NULL);
    (void)network_reactor_wake(this);
    return 0;
}

/**
 * @brief Finds one connection by socket descriptor.
 *
 * @param this Network manager.
 * @param socket_handle Socket descriptor.
 * @return Connection or NULL.
 *
 * @note The caller must hold the network mutex.
 */
static inline struct connection_record *network_find_connection_socket_locked(
    struct network *this, int socket_handle) {
    struct connection_record *connection;
    if (this == NULL || socket_handle < 0)
        return NULL;
    for (connection = network_get_connection_head(this);
         connection != NULL;
         connection = connection_record_get_next(connection)) {
        if (connection_record_get_socket(connection) == socket_handle)
            return connection;
    }
    return NULL;
}

/**
 * @brief Finds one listener by socket descriptor.
 *
 * @param this Network manager.
 * @param socket_handle Socket descriptor.
 * @return Listener or NULL.
 *
 * @note The caller must hold the network mutex.
 */
static inline struct listener_record *network_find_listener_socket_locked(
    struct network *this, int socket_handle) {
    struct listener_record *listener;
    if (this == NULL || socket_handle < 0)
        return NULL;
    for (listener = network_get_listener_head(this);
         listener != NULL;
         listener = listener_record_get_next(listener)) {
        if (listener_record_get_socket(listener) == socket_handle)
            return listener;
    }
    return NULL;
}

/**
 * @brief Drops all queued writes and releases their I/O references.
 *
 * @param this Network manager.
 * @param connection Connection.
 * @return 0 on success; -1 for invalid input.
 *
 * @note The caller must hold the network mutex.
 */
static inline int network_reactor_drop_writes_locked(
    struct network *this, struct connection_record *connection) {
    struct network_write_block *block;
    if (this == NULL || connection == NULL)
        return -1;
    block = connection_record_get_write_head(connection);
    (void)connection_record_set_write_head(connection, NULL);
    (void)connection_record_set_write_tail(connection, NULL);
    (void)connection_record_set_queued_bytes(connection, 0U);
    while (block != NULL) {
        struct network_write_block *next =
            network_write_block_get_next(block);
        (void)network_write_block_release(block);
        free(block);
        block = next;
    }
    pthread_cond_broadcast(network_get_changed(this));
    return 0;
}

/**
 * @brief Publishes one disconnected event for a reactor connection.
 *
 * @param this Network manager.
 * @param connection Reactor connection.
 * @param system_error Socket error or 0 for orderly EOF.
 * @return 0 on success; -1 for invalid input.
 */
static inline int network_reactor_disconnect(
    struct network *this, struct connection_record *connection,
    int system_error) {
    bool was_active;
    if (this == NULL || connection == NULL)
        return -1;
    pthread_mutex_lock(network_get_mutex(this));
    was_active = connection_record_get_active(connection) &&
        !connection_record_get_closing(connection);
    (void)connection_record_set_active(connection, false);
    (void)network_reactor_detach_connection_locked(this, connection);
    (void)network_reactor_drop_writes_locked(this, connection);
    (void)connection_record_set_deadline_ms(connection, 0U);
    (void)connection_record_set_abort_requested(connection, false);
    pthread_mutex_unlock(network_get_mutex(this));
    if (was_active)
        (void)network_dispatch(
            this, EVENT_DISCONNECTED, connection, NULL, 0U, system_error);
    return 0;
}

/**
 * @brief Reads and dispatches nonblocking socket data.
 *
 * @param this Network manager.
 * @param connection Reactor connection.
 * @return 0 on success; -1 for invalid input.
 */
static inline int network_reactor_read(
    struct network *this, struct connection_record *connection) {
    unsigned int retry_count = 0U;
    size_t reads = 0U;
    for (;;) {
        ssize_t received = recv(
            connection_record_get_socket(connection),
            connection_record_get_buffer(connection),
            network_get_receive_buffer_size(this), 0);
        if (received > 0) {
            pthread_mutex_lock(network_get_mutex(this));
            if (connection_record_get_closing(connection) ||
                !connection_record_get_active(connection)) {
                pthread_mutex_unlock(network_get_mutex(this));
                return 0;
            }
            if (connection_record_get_timeout_ms(connection) != 0U)
                (void)connection_record_set_deadline_ms(
                    connection,
                    network_reactor_now_ms() +
                        connection_record_get_timeout_ms(connection));
            pthread_mutex_unlock(network_get_mutex(this));
            (void)network_dispatch(
                this, EVENT_DATA, connection,
                connection_record_get_buffer(connection),
                (size_t)received, 0);
            pthread_mutex_lock(network_get_mutex(this));
            if (connection_record_get_abort_requested(connection) ||
                connection_record_get_closing(connection) ||
                !connection_record_get_active(connection)) {
                pthread_mutex_unlock(network_get_mutex(this));
                return 0;
            }
            pthread_mutex_unlock(network_get_mutex(this));
            reads += 1U;
            if (reads >= CONFIG_PKGTOOL_NETWORK_REACTOR_READ_BUDGET)
                return 0;
            continue;
        }
        if (received == 0) {
            (void)network_reactor_disconnect(this, connection, 0);
            return 0;
        }
        if (errno == EINTR &&
            retry_count < CONFIG_PKGTOOL_NETWORK_IO_RETRY_LIMIT) {
            retry_count += 1U;
            continue;
        }
        if (errno == EAGAIN || errno == EWOULDBLOCK)
            return 0;
        (void)network_reactor_disconnect(this, connection, errno);
        return 0;
    }
}

/**
 * @brief Flushes queued nonblocking writes.
 *
 * @param this Network manager.
 * @param connection Reactor connection.
 * @param allow_disconnect Non-zero when this call may dispatch disconnected.
 * @return 0 on success or EAGAIN; -1 for invalid input.
 */
static inline int network_reactor_flush_writes(
    struct network *this, struct connection_record *connection,
    int allow_disconnect) {
    unsigned int retry_count = 0U;
    size_t writes = 0U;
    for (;;) {
        struct network_write_block *block;
        ssize_t sent;
        if (this == NULL || connection == NULL)
            return -1;
        pthread_mutex_lock(network_get_mutex(this));
        block = connection_record_get_write_head(connection);
        if (block == NULL || connection_record_get_closing(connection) ||
            !connection_record_get_active(connection)) {
            (void)network_reactor_update_interest_locked(this, connection);
            pthread_mutex_unlock(network_get_mutex(this));
            return 0;
        }
        pthread_mutex_unlock(network_get_mutex(this));
        sent = send(
            connection_record_get_socket(connection),
            network_write_block_get_data(block) +
                network_write_block_get_offset(block),
            network_write_block_get_size(block) -
                network_write_block_get_offset(block),
            MSG_NOSIGNAL);
        if (sent > 0) {
            pthread_mutex_lock(network_get_mutex(this));
            if (connection_record_get_write_head(connection) == block) {
                size_t offset =
                    network_write_block_get_offset(block) + (size_t)sent;
                if (offset == network_write_block_get_size(block)) {
                    size_t block_size =
                        network_write_block_get_size(block);
                    struct network_write_block *next =
                        network_write_block_get_next(block);
                    (void)connection_record_set_write_head(connection, next);
                    if (next == NULL)
                        (void)connection_record_set_write_tail(
                            connection, NULL);
                    (void)network_write_block_release(block);
                    free(block);
                    if (connection_record_get_queued_bytes(connection) >=
                        block_size)
                        (void)connection_record_set_queued_bytes(
                            connection,
                            connection_record_get_queued_bytes(connection) -
                                block_size);
                    else
                        (void)connection_record_set_queued_bytes(
                            connection, 0U);
                } else {
                    (void)network_write_block_set_offset(block, offset);
                }
            }
            (void)network_reactor_update_interest_locked(this, connection);
            pthread_mutex_unlock(network_get_mutex(this));
            writes += 1U;
            if (writes >= CONFIG_PKGTOOL_NETWORK_REACTOR_WRITE_BUDGET)
                return 0;
            continue;
        }
        if (sent < 0 && errno == EINTR &&
            retry_count < CONFIG_PKGTOOL_NETWORK_IO_RETRY_LIMIT) {
            retry_count += 1U;
            continue;
        }
        if (sent < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
            return 0;
        if (allow_disconnect) {
            (void)network_reactor_disconnect(
                this, connection,
                sent == 0 ? EPIPE : (sent < 0 ? errno : EPIPE));
        } else {
            pthread_mutex_lock(network_get_mutex(this));
            (void)connection_record_set_abort_requested(connection, true);
            (void)network_reactor_wake(this);
            pthread_mutex_unlock(network_get_mutex(this));
        }
        return 0;
    }
}

/**
 * @brief Accepts pending sockets from one reactor listener.
 *
 * @param this Network manager.
 * @param listener Listener record.
 * @return Number of accepted sockets.
 */
static inline size_t network_reactor_accept(
    struct network *this, struct listener_record *listener) {
    size_t accepted = 0U;
    unsigned int retry_count = 0U;
    if (this == NULL || listener == NULL)
        return 0U;
    while (accepted < CONFIG_PKGTOOL_NETWORK_REACTOR_ACCEPT_BUDGET) {
        struct sockaddr_storage address;
        socklen_t address_size = (socklen_t)sizeof(address);
        int socket_handle;
        int closing;
        pthread_mutex_lock(network_get_mutex(this));
        closing = listener_record_get_closing(listener) ||
            !network_get_running(this);
        pthread_mutex_unlock(network_get_mutex(this));
        if (closing)
            break;
        socket_handle = accept(
            listener_record_get_socket(listener),
            (struct sockaddr *)&address, &address_size);
        if (socket_handle >= 0) {
            retry_count = 0U;
            (void)network_set_tcp_nodelay(this, socket_handle);
            (void)network_add_reactor_connection(
                this, socket_handle, CONNECTION_SERVER, "",
                listener_record_get_event_handler(listener),
                listener_record_get_event_context(listener));
            accepted += 1U;
            continue;
        }
        if (errno == EINTR &&
            retry_count < CONFIG_PKGTOOL_NETWORK_IO_RETRY_LIMIT) {
            retry_count += 1U;
            continue;
        }
        if (errno == EAGAIN || errno == EWOULDBLOCK)
            break;
        if (errno == ECONNABORTED || errno == EPROTO)
            continue;
        break;
    }
    return accepted;
}

/**
 * @brief Reaps abort-requested and deadline-expired reactor connections.
 *
 * @param this Network manager.
 * @return Number of disconnected connections.
 */
static inline size_t network_reactor_reap_control_state(
    struct network *this) {
    size_t expired = 0U;
    if (this == NULL)
        return 0U;
    for (;;) {
        struct connection_record *connection = NULL;
        struct connection_record *cursor;
        int disconnect_error = 0;
        uint64_t now = network_reactor_now_ms();
        pthread_mutex_lock(network_get_mutex(this));
        for (cursor = network_get_connection_head(this);
             cursor != NULL;
             cursor = connection_record_get_next(cursor)) {
            uint64_t deadline = connection_record_get_deadline_ms(cursor);
            if (!connection_record_get_reactor_owned(cursor) ||
                !connection_record_get_active(cursor) ||
                connection_record_get_closing(cursor))
                continue;
            if (connection_record_get_abort_requested(cursor)) {
                connection = cursor;
                disconnect_error = ENOBUFS;
            } else if (deadline != 0U && deadline <= now) {
                connection = cursor;
                disconnect_error = ETIMEDOUT;
            }
            if (connection != NULL) {
                (void)connection_record_set_io_users(
                    connection,
                    connection_record_get_io_users(connection) + 1U);
                break;
            }
        }
        pthread_mutex_unlock(network_get_mutex(this));
        if (connection == NULL)
            break;
        (void)network_reactor_disconnect(
            this, connection, disconnect_error);
        pthread_mutex_lock(network_get_mutex(this));
        if (connection_record_get_io_users(connection) > 0U)
            (void)connection_record_set_io_users(
                connection,
                connection_record_get_io_users(connection) - 1U);
        pthread_cond_broadcast(network_get_changed(this));
        pthread_mutex_unlock(network_get_mutex(this));
        expired += 1U;
    }
    return expired;
}

/**
 * @brief Computes the next epoll timeout from active reactor deadlines.
 *
 * @param this Network manager.
 * @return Wait milliseconds capped at 1000.
 */
static inline int network_reactor_next_timeout_ms(struct network *this) {
    uint64_t now;
    uint64_t nearest = 0U;
    struct connection_record *connection;
    if (this == NULL)
        return 1000;
    now = network_reactor_now_ms();
    pthread_mutex_lock(network_get_mutex(this));
    for (connection = network_get_connection_head(this);
         connection != NULL;
         connection = connection_record_get_next(connection)) {
        uint64_t deadline = connection_record_get_deadline_ms(connection);
        if (!connection_record_get_reactor_owned(connection) ||
            !connection_record_get_active(connection) ||
            connection_record_get_closing(connection) ||
            deadline == 0U)
            continue;
        if (nearest == 0U || deadline < nearest)
            nearest = deadline;
    }
    pthread_mutex_unlock(network_get_mutex(this));
    if (nearest == 0U)
        return 1000;
    if (nearest <= now)
        return 0;
    nearest -= now;
    return nearest > 1000U ? 1000 : (int)nearest;
}

/**
 * @brief Drains the eventfd wake counter.
 *
 * @param wake_fd Eventfd descriptor.
 * @return No return value.
 */
static inline void network_reactor_drain_wake(int wake_fd) {
    uint64_t value;
    while (read(wake_fd, &value, sizeof(value)) == (ssize_t)sizeof(value))
        ;
}

/**
 * @brief Runs the accepted-connection epoll reactor.
 *
 * @param argument Network manager.
 * @return Always returns NULL.
 */
static inline void *network_reactor_thread_callback(void *argument) {
    struct network *this = (struct network *)argument;
    struct network_reactor *reactor = network_get_reactor(this);
    struct epoll_event events[64];
    int epoll_fd = network_reactor_get_epoll_fd(reactor);
    int wake_fd = network_reactor_get_wake_fd(reactor);
    int bound_cpu = network_reactor_get_bound_cpu(reactor);
    if (bound_cpu >= 0 && bound_cpu < CPU_SETSIZE) {
        cpu_set_t set;
        CPU_ZERO(&set);
        CPU_SET(bound_cpu, &set);
        (void)pthread_setaffinity_np(
            pthread_self(), sizeof(set), &set);
    }
    while (network_reactor_get_running(reactor)) {
        int timeout_ms = network_reactor_next_timeout_ms(this);
        int count = epoll_wait(
            epoll_fd, events,
            (int)(sizeof(events) / sizeof(events[0])), timeout_ms);
        int index;
        if (count < 0) {
            if (errno == EINTR)
                continue;
            break;
        }
        for (index = 0; index < count; ++index) {
            struct listener_record *listener;
            struct connection_record *connection;
            int socket_handle = events[index].data.fd;
            int abort_requested;
            int still_active;
            if (socket_handle == wake_fd) {
                network_reactor_drain_wake(wake_fd);
                continue;
            }
            pthread_mutex_lock(network_get_mutex(this));
            listener = network_find_listener_socket_locked(
                this, socket_handle);
            if (listener != NULL &&
                !listener_record_get_closing(listener)) {
                (void)listener_record_set_io_users(
                    listener,
                    listener_record_get_io_users(listener) + 1U);
                pthread_mutex_unlock(network_get_mutex(this));
                (void)network_reactor_accept(this, listener);
                pthread_mutex_lock(network_get_mutex(this));
                if (listener_record_get_io_users(listener) > 0U)
                    (void)listener_record_set_io_users(
                        listener,
                        listener_record_get_io_users(listener) - 1U);
                pthread_cond_broadcast(network_get_changed(this));
                pthread_mutex_unlock(network_get_mutex(this));
                continue;
            }
            connection = network_find_connection_socket_locked(
                this, socket_handle);
            if (connection == NULL ||
                !connection_record_get_reactor_owned(connection) ||
                connection_record_get_closing(connection) ||
                !connection_record_get_active(connection)) {
                pthread_mutex_unlock(network_get_mutex(this));
                continue;
            }
            (void)connection_record_set_io_users(
                connection,
                connection_record_get_io_users(connection) + 1U);
            pthread_mutex_unlock(network_get_mutex(this));
            if ((events[index].events & EPOLLOUT) != 0U)
                (void)network_reactor_flush_writes(this, connection, 1);
            pthread_mutex_lock(network_get_mutex(this));
            still_active = connection_record_get_active(connection) &&
                !connection_record_get_closing(connection);
            pthread_mutex_unlock(network_get_mutex(this));
            if ((events[index].events & EPOLLIN) != 0U && still_active)
                (void)network_reactor_read(this, connection);
            pthread_mutex_lock(network_get_mutex(this));
            abort_requested =
                connection_record_get_abort_requested(connection);
            pthread_mutex_unlock(network_get_mutex(this));
            if (abort_requested)
                (void)network_reactor_disconnect(
                    this, connection, ENOBUFS);
            if ((events[index].events &
                 (EPOLLERR | EPOLLHUP | EPOLLRDHUP)) != 0U) {
                (void)network_reactor_disconnect(
                    this, connection, EIO);
            }
            pthread_mutex_lock(network_get_mutex(this));
            if (connection_record_get_io_users(connection) > 0U)
                (void)connection_record_set_io_users(
                    connection,
                    connection_record_get_io_users(connection) - 1U);
            pthread_cond_broadcast(network_get_changed(this));
            pthread_mutex_unlock(network_get_mutex(this));
        }
        (void)network_reactor_reap_control_state(this);
    }
    return NULL;
}

/**
 * @brief Starts the TCP listener/accepted-connection reactor.
 *
 * @param this Network manager with initialized reactor object.
 * @return 0 on success; -1 on descriptor or thread failure.
 */
static inline int network_reactor_start(struct network *this) {
    struct network_reactor *reactor;
    struct epoll_event event;
    int epoll_fd;
    int wake_fd;
    if (this == NULL)
        return -1;
    reactor = network_get_reactor(this);
    epoll_fd = epoll_create1(EPOLL_CLOEXEC);
    if (epoll_fd < 0)
        return -1;
    wake_fd = eventfd(0U, EFD_NONBLOCK | EFD_CLOEXEC);
    if (wake_fd < 0) {
        (void)close(epoll_fd);
        return -1;
    }
    memset(&event, 0, sizeof(event));
    event.events = EPOLLIN;
    event.data.fd = wake_fd;
    if (epoll_ctl(epoll_fd, EPOLL_CTL_ADD, wake_fd, &event) != 0) {
        (void)close(wake_fd);
        (void)close(epoll_fd);
        return -1;
    }
    (void)network_reactor_set_epoll_fd(reactor, epoll_fd);
    (void)network_reactor_set_wake_fd(reactor, wake_fd);
    (void)network_reactor_set_running(reactor, 1);
    if (pthread_create(
            &reactor->thread, NULL,
            network_reactor_thread_callback, this) != 0) {
        (void)network_reactor_set_running(reactor, 0);
        (void)network_reactor_set_epoll_fd(reactor, -1);
        (void)network_reactor_set_wake_fd(reactor, -1);
        (void)close(wake_fd);
        (void)close(epoll_fd);
        return -1;
    }
    (void)network_reactor_set_thread_started(reactor, 1);
    return 0;
}

/**
 * @brief Stops and joins the TCP listener/accepted-connection reactor.
 *
 * @param this Network manager.
 * @return 0 on success; -1 when join fails.
 */
static inline int network_reactor_stop(struct network *this) {
    struct network_reactor *reactor;
    int epoll_fd;
    int wake_fd;
    if (this == NULL)
        return -1;
    reactor = network_get_reactor(this);
    if (!network_reactor_get_thread_started(reactor))
        return 0;
    (void)network_reactor_set_running(reactor, 0);
    (void)network_reactor_wake(this);
    if (pthread_join(reactor->thread, NULL) != 0)
        return -1;
    epoll_fd = network_reactor_get_epoll_fd(reactor);
    wake_fd = network_reactor_get_wake_fd(reactor);
    (void)network_reactor_set_epoll_fd(reactor, -1);
    (void)network_reactor_set_wake_fd(reactor, -1);
    (void)network_reactor_set_thread_started(reactor, 0);
    if (wake_fd >= 0)
        (void)close(wake_fd);
    if (epoll_fd >= 0)
        (void)close(epoll_fd);
    return 0;
}

/**
 * @brief 线程入口，执行连接接收循环。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 无返回值。
 *
 * @note
 * 接收循环只由关闭、对端结束或socket错误终止；连续EINTR超过CONFIG_PKGTOOL_NETWORK_IO_RETRY_LIMIT次时按错误结束。
 */
static inline void network_receive(void *this) {
    struct connection_record *connection = this;
    struct network *network = connection_record_get_owner(connection);
    int receive_error = 0;
    unsigned int retry_count = 0U;

    pthread_mutex_lock(network_get_mutex(network));
    (void)connection_record_set_worker_thread(connection, pthread_self());
    (void)connection_record_set_worker_thread_valid(connection, true);
    if (connection_record_get_closing(connection) || !network_get_running(network)) {
        (void)connection_record_set_worker_thread_valid(connection, false);
        pthread_mutex_unlock(network_get_mutex(network));
        return;
    }
    (void)connection_record_set_active(connection, true);
    pthread_mutex_unlock(network_get_mutex(network));

    (void)network_dispatch(network,
                           connection_record_get_role(connection) == CONNECTION_CLIENT
                               ? EVENT_CONNECTED
                               : EVENT_ACCEPTED,
                           connection, NULL, 0U, 0);
    for (;;) {
        ssize_t received =
            recv(connection_record_get_socket(connection), connection_record_get_buffer(connection),
                 network_get_receive_buffer_size(network), 0);
        if (received > 0) {
            (void)network_dispatch(network, EVENT_DATA, connection,
                                   connection_record_get_buffer(connection), (size_t)received, 0);
            continue;
        }
        if (received == 0) {
            break;
        }
        if (errno == EINTR) {
            retry_count += 1U;
            if (retry_count >= CONFIG_PKGTOOL_NETWORK_IO_RETRY_LIMIT) {
                receive_error = EINTR;
                break;
            }
            continue;
        }
        receive_error = errno;
        break;
    }
    pthread_mutex_lock(network_get_mutex(network));
    (void)connection_record_set_active(connection, false);
    pthread_mutex_unlock(network_get_mutex(network));
    (void)network_dispatch(network, EVENT_DISCONNECTED, connection, NULL, 0U, receive_error);
    pthread_mutex_lock(network_get_mutex(network));
    (void)connection_record_set_worker_thread_valid(connection, false);
    pthread_cond_broadcast(network_get_changed(network));
    pthread_mutex_unlock(network_get_mutex(network));
}

/**
 * @brief Registers one accepted nonblocking connection with the reactor.
 *
 * @param this Network manager.
 * @param socket_handle Accepted socket whose ownership transfers on success.
 * @param role Connection role.
 * @param name Optional connection label.
 * @param handler Optional per-connection event handler.
 * @param handler_context Optional callback context.
 * @return Connection record on success; NULL on failure.
 */
static inline struct connection_record *network_add_reactor_connection(
    struct network *this, int socket_handle, enum connection_role role,
    const char *name, event_handler_t handler, void *handler_context) {
    struct connection_record *connection;
    struct connection_slot *connection_slot;
    int attach_failed = 0;
    if (this == NULL || socket_handle < 0) {
        if (socket_handle >= 0)
            (void)close(socket_handle);
        errno = EINVAL;
        return NULL;
    }
    connection = calloc(1U, sizeof(*connection));
    if (connection == NULL) {
        (void)close(socket_handle);
        errno = ENOMEM;
        return NULL;
    }
    (void)connection_record_init(connection, this);
    (void)connection_record_set_socket(connection, socket_handle);
    (void)connection_record_set_role(connection, role);
    (void)connection_record_set_event_handler(connection, handler);
    (void)connection_record_set_event_context(connection, handler_context);
    (void)connection_record_set_buffer(
        connection, malloc(network_get_receive_buffer_size(this)));
    if (connection_record_get_buffer(connection) == NULL) {
        (void)connection_record_release(connection);
        free(connection);
        (void)close(socket_handle);
        errno = ENOMEM;
        return NULL;
    }
    connection_slot = connection_pool_register(
        network_get_connections(this), name, socket_handle, role, NULL);
    if (connection_slot == NULL) {
        (void)connection_record_release(connection);
        free(connection);
        (void)close(socket_handle);
        return NULL;
    }
    (void)connection_record_set_connection_slot(connection, connection_slot);
    (void)connection_record_set_reactor_owned(connection, true);
    (void)connection_record_set_active(connection, true);

    pthread_mutex_lock(network_get_mutex(this));
    if (!network_get_running(this) ||
        !network_reactor_get_running(network_get_reactor(this))) {
        pthread_mutex_unlock(network_get_mutex(this));
        (void)connection_pool_close(
            network_get_connections(this), connection_slot);
        (void)connection_record_release(connection);
        free(connection);
        errno = ESHUTDOWN;
        return NULL;
    }
    (void)connection_record_set_next(
        connection, network_get_connection_head(this));
    (void)network_set_connection_head(this, connection);
    (void)network_set_connection_count(
        this, network_get_connection_count(this) + 1U);
    (void)connection_record_set_worker_thread(connection, pthread_self());
    (void)connection_record_set_worker_thread_valid(connection, true);
    (void)connection_record_set_io_users(connection, 1U);
    pthread_mutex_unlock(network_get_mutex(this));
    (void)network_dispatch(
        this,
        role == CONNECTION_CLIENT ? EVENT_CONNECTED : EVENT_ACCEPTED,
        connection, NULL, 0U, 0);
    pthread_mutex_lock(network_get_mutex(this));
    if (!network_get_running(this) || !connection_record_get_active(connection) ||
        connection_record_get_closing(connection)) {
        attach_failed = 1;
    } else if (network_reactor_attach_connection_locked(
                   this, connection) != 0) {
        attach_failed = 1;
    }
    if (connection_record_get_io_users(connection) > 0U)
        (void)connection_record_set_io_users(
            connection, connection_record_get_io_users(connection) - 1U);
    (void)connection_record_set_worker_thread_valid(connection, false);
    pthread_cond_broadcast(network_get_changed(this));
    pthread_mutex_unlock(network_get_mutex(this));
    if (attach_failed)
        (void)network_reactor_disconnect(this, connection, EIO);
    return connection;
}

/**
 * @brief 接管 socket、创建连接记录并启动接收任务。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param socket_handle socket 描述符；必须非负。
 * @param role 连接角色。
 * @param name 以 NUL 结尾的名称；允许为空。
 * @return 成功返回连接记录指针；失败返回 NULL。
 *
 * @note
 * socket无效、内存不足、worker不足、连接池满、管理器停止或任务启动失败时返回-1；失败路径不转移socket所有权。
 */
static inline struct connection_record *
network_add_connection(struct network *this, int socket_handle, enum connection_role role,
                       const char *name, event_handler_t handler, void *handler_context) {
    struct connection_record *connection;
    struct connection_slot *connection_slot;
    struct thread_slot *worker_slot;

    if (this == NULL) {
        (void)close(socket_handle);
        errno = EINVAL;
        return NULL;
    }
    if (role == CONNECTION_SERVER)
        return network_add_reactor_connection(
            this, socket_handle, role, name, handler, handler_context);
    connection = calloc(1U, sizeof(*connection));
    if (connection == NULL) {
        (void)close(socket_handle);
        errno = ENOMEM;
        return NULL;
    }
    (void)connection_record_set_owner(connection, this);
    (void)connection_record_set_socket(connection, socket_handle);
    (void)connection_record_set_role(connection, role);
    (void)connection_record_set_event_handler(connection, handler);
    (void)connection_record_set_event_context(connection, handler_context);
    (void)connection_record_set_buffer(connection, malloc(network_get_receive_buffer_size(this)));
    worker_slot = thread_pool_acquire(network_get_workers(this));
    if (connection_record_get_buffer(connection) == NULL || worker_slot == NULL) {
        (void)connection_record_release(connection);
        free(connection);
        (void)close(socket_handle);
        return NULL;
    }
    (void)connection_record_set_worker_slot(connection, worker_slot);
    connection_slot = connection_pool_register(network_get_connections(this), name, socket_handle,
                                               role, worker_slot);
    if (connection_slot == NULL) {
        (void)thread_pool_recycle(network_get_workers(this), worker_slot);
        (void)connection_record_release(connection);
        free(connection);
        (void)close(socket_handle);
        return NULL;
    }
    (void)connection_record_set_connection_slot(connection, connection_slot);
    (void)connection_record_set_active(connection, true);

    pthread_mutex_lock(network_get_mutex(this));
    if (!network_get_running(this)) {
        pthread_mutex_unlock(network_get_mutex(this));
        (void)connection_pool_close(network_get_connections(this), connection_slot);
        (void)connection_record_release(connection);
        free(connection);
        return NULL;
    }
    (void)connection_record_set_next(connection, network_get_connection_head(this));
    (void)network_set_connection_head(this, connection);
    (void)network_set_connection_count(this, network_get_connection_count(this) + 1U);
    if (thread_pool_describe(network_get_workers(this), worker_slot, name, network_receive,
                             connection) != 0 ||
        thread_pool_run(network_get_workers(this), worker_slot) != 0) {
        (void)network_set_connection_head(this, connection_record_get_next(connection));
        (void)network_set_connection_count(this, network_get_connection_count(this) - 1U);
        pthread_mutex_unlock(network_get_mutex(this));
        (void)connection_pool_close(network_get_connections(this), connection_slot);
        (void)connection_record_release(connection);
        free(connection);
        return NULL;
    }
    pthread_mutex_unlock(network_get_mutex(this));
    return connection;
}

/**
 * @brief 构造网络管理器、线程池和连接池。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param config 网络管理器配置。
 *
 * @return 成功返回 0；失败返回 -1。
 *
 * @note 失败路径由构造函数回收已经获得的资源。
 */
static inline int network_init(struct network *this, const struct network_config *config) {
    if (this == NULL || config == NULL || config->worker_count == 0U ||
        config->connection_capacity == 0U || config->receive_buffer_size == 0U) {
        return -1;
    }
    memset(this, 0, sizeof(*this));
    if (network_reactor_init(network_get_reactor(this), this) != 0)
        return -1;
    if (pthread_mutex_init(network_get_mutex(this), NULL) != 0) {
        return -1;
    }
    if (pthread_cond_init(network_get_changed(this), NULL) != 0) {
        pthread_mutex_destroy(network_get_mutex(this));
        return -1;
    }
    if (thread_pool_init(network_get_workers(this), network_config_get_worker_count(config)) != 0) {
        pthread_cond_destroy(network_get_changed(this));
        pthread_mutex_destroy(network_get_mutex(this));
        return -1;
    }
    if (connection_pool_init(network_get_connections(this), network_get_workers(this),
                             config->connection_capacity) != 0) {
        (void)thread_pool_release(network_get_workers(this));
        pthread_cond_destroy(network_get_changed(this));
        pthread_mutex_destroy(network_get_mutex(this));
        return -1;
    }
    (void)network_set_receive_buffer_size(this, network_config_get_receive_buffer_size(config));
    (void)network_set_running(this, true);
    if (network_reactor_start(this) != 0) {
        (void)network_set_running(this, false);
        (void)connection_pool_release(network_get_connections(this));
        (void)thread_pool_release(network_get_workers(this));
        pthread_cond_destroy(network_get_changed(this));
        pthread_mutex_destroy(network_get_mutex(this));
        (void)network_reactor_release(network_get_reactor(this));
        return -1;
    }
    return 0;
}

/**
 * @brief 打开绑定并进入监听状态的 TCP socket。
 *
 * @param this 指向 network 对象；用于参数校验，不得为空。
 * @param bind_address 绑定地址；空字符串表示通配地址。
 * @param port TCP端口；0表示系统分配。
 * @param backlog 监听 backlog；必须大于0。
 * @param out_socket 输出监听 socket；不得为空。
 * @param out_port 输出实际绑定端口；允许为空。
 *
 * @return 0 成功；-1 表示参数无效、地址解析失败或 socket 创建失败。
 *
 * @note 最多尝试 CONFIG_PKGTOOL_NETWORK_ADDRESS_ATTEMPT_LIMIT 个候选地址。
 */
static inline int network_open_listener_socket(struct network *this, const char *bind_address,
                                               uint16_t port, int backlog, int *out_socket,
                                               uint16_t *out_port) {
    struct addrinfo hints;
    struct addrinfo *addresses = NULL;
    struct addrinfo *address;
    char service[16];
    unsigned int attempts = 0U;
    const char *node = (bind_address != NULL && bind_address[0] != '\0') ? bind_address : NULL;

    if (this == NULL || out_socket == NULL || backlog <= 0) {
        errno = EINVAL;
        return -1;
    }
    *out_socket = -1;
    if (out_port != NULL) {
        *out_port = 0U;
    }
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;
    hints.ai_flags = AI_PASSIVE;
    (void)snprintf(service, sizeof(service), "%u", (unsigned int)port);
    if (getaddrinfo(node, service, &hints, &addresses) != 0) {
        return -1;
    }
    for (address = addresses;
         address != NULL && attempts < CONFIG_PKGTOOL_NETWORK_ADDRESS_ATTEMPT_LIMIT;
         address = address->ai_next, attempts += 1U) {
        int reuse = 1;
        int socket_handle = socket(address->ai_family, address->ai_socktype, address->ai_protocol);
        if (socket_handle < 0) {
            continue;
        }
        (void)setsockopt(socket_handle, SOL_SOCKET, SO_REUSEADDR, &reuse, (socklen_t)sizeof(reuse));
        if (bind(socket_handle, address->ai_addr, address->ai_addrlen) == 0 &&
            listen(socket_handle, backlog) == 0) {
            *out_socket = socket_handle;
            break;
        }
        (void)close(socket_handle);
    }
    freeaddrinfo(addresses);
    if (*out_socket < 0) {
        return -1;
    }
    if (out_port != NULL) {
        struct sockaddr_storage local;
        socklen_t local_size = (socklen_t)sizeof(local);
        if (getsockname(*out_socket, (struct sockaddr *)&local, &local_size) == 0) {
            if (local.ss_family == AF_INET) {
                const struct sockaddr_in *ipv4 = (const struct sockaddr_in *)&local;
                *out_port = ntohs(ipv4->sin_port);
            } else if (local.ss_family == AF_INET6) {
                const struct sockaddr_in6 *ipv6 = (const struct sockaddr_in6 *)&local;
                *out_port = ntohs(ipv6->sin6_port);
            }
        }
    }
    return 0;
}

/**
 * @brief 登记监听 socket、租借线程并启动接受任务。
 *
 * @param this 指向 network 对象；不得为空。
 * @param socket_handle 已进入监听状态的 socket；所有权转入监听记录。
 * @param name 监听器名称；允许为空。
 * @return 成功返回监听记录指针；失败返回 NULL。
 *
 * @note 任一失败路径都会关闭 socket 并归还未完成的线程资源。
 */
static inline struct listener_record *network_register_listener(struct network *this,
                                                                int socket_handle, const char *name,
                                                                event_handler_t handler,
                                                                void *handler_context) {
    struct listener_record *listener = calloc(1U, sizeof(*listener));

    if (this == NULL) {
        (void)close(socket_handle);
        errno = EINVAL;
        return NULL;
    }
    if (listener == NULL) {
        (void)close(socket_handle);
        errno = ENOMEM;
        return NULL;
    }
    if (listener_record_init(listener, this) != 0) {
        free(listener);
        (void)close(socket_handle);
        return NULL;
    }
    (void)listener_record_set_socket(listener, socket_handle);
    (void)listener_record_set_name(listener, name);
    (void)listener_record_set_event_handler(listener, handler);
    (void)listener_record_set_event_context(listener, handler_context);

    pthread_mutex_lock(network_get_mutex(this));
    if (!network_get_running(this) ||
        !network_reactor_get_running(network_get_reactor(this))) {
        pthread_mutex_unlock(network_get_mutex(this));
        (void)listener_record_release(listener);
        free(listener);
        return NULL;
    }
    (void)listener_record_set_next(listener, network_get_listener_head(this));
    (void)network_set_listener_head(this, listener);
    (void)network_set_listener_count(this, network_get_listener_count(this) + 1U);
    if (network_reactor_attach_listener_locked(this, listener) != 0) {
        (void)network_set_listener_head(this, listener_record_get_next(listener));
        (void)network_set_listener_count(this, network_get_listener_count(this) - 1U);
        pthread_mutex_unlock(network_get_mutex(this));
        (void)listener_record_release(listener);
        free(listener);
        return NULL;
    }
    pthread_mutex_unlock(network_get_mutex(this));
    return listener;
}

/**
 * @brief 创建监听器并启动接受任务。
 *
 * @param this 指向 network 对象；不得为空。
 * @param bind_address 绑定地址；空字符串表示通配地址。
 * @param port TCP端口；0表示系统分配。
 * @param backlog 监听 backlog；必须大于0。
 * @param name 监听器名称；允许为空。
 * @param out_port 输出实际绑定端口；允许为空。
 *
 * @return 成功返回监听记录指针；失败返回 NULL。
 *
 * @note 该函数组合 socket 打开与监听记录发布两个原子步骤；失败时关闭 socket。
 */
static inline struct listener_record *network_listen(struct network *this, const char *bind_address,
                                                     uint16_t port, int backlog, const char *name,
                                                     event_handler_t handler, void *handler_context,
                                                     uint16_t *out_port) {
    int socket_handle = -1;
    if (out_port != NULL) {
        *out_port = 0U;
    }
    if (this == NULL) {
        return NULL;
    }
    if (network_open_listener_socket(this, bind_address, port, backlog, &socket_handle, out_port) !=
        0) {
        return NULL;
    }
    return network_register_listener(this, socket_handle, name, handler, handler_context);
}

/**
 * @brief 打开一个已连接的 TCP 客户端 socket。
 *
 * @param this 指向 network 对象；用于参数校验，不得为空。
 * @param host 目标主机名或地址；不得为空。
 * @param port 目标TCP端口；不得为0。
 * @param out_socket 输出 connected socket；不得为空。
 *
 * @return 0 成功；-1 表示参数无效、解析失败或连接失败。
 *
 * @note 最多尝试 CONFIG_PKGTOOL_NETWORK_ADDRESS_ATTEMPT_LIMIT 个候选地址。
 */
static inline int network_open_client_socket(struct network *this, const char *host, uint16_t port,
                                             int *out_socket) {
    struct addrinfo hints;
    struct addrinfo *addresses = NULL;
    struct addrinfo *address;
    char service[16];
    unsigned int attempts = 0U;

    if (this == NULL || host == NULL || host[0] == '\0' || port == 0U || out_socket == NULL) {
        errno = EINVAL;
        return -1;
    }
    *out_socket = -1;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;
    (void)snprintf(service, sizeof(service), "%u", (unsigned int)port);
    if (getaddrinfo(host, service, &hints, &addresses) != 0) {
        return -1;
    }
    for (address = addresses;
         address != NULL && attempts < CONFIG_PKGTOOL_NETWORK_ADDRESS_ATTEMPT_LIMIT;
         address = address->ai_next, attempts += 1U) {
        int socket_handle = socket(address->ai_family, address->ai_socktype, address->ai_protocol);
        if (socket_handle < 0) {
            continue;
        }
        if (connect(socket_handle, address->ai_addr, address->ai_addrlen) == 0) {
            (void)network_set_tcp_nodelay(this, socket_handle);
            *out_socket = socket_handle;
            break;
        }
        (void)close(socket_handle);
    }
    freeaddrinfo(addresses);
    return *out_socket >= 0 ? 0 : -1;
}

/**
 * @brief 建立客户端连接并启动接收任务。
 *
 * @param this 指向 network 对象；不得为空。
 * @param host 目标主机名或地址；不得为空。
 * @param port 目标TCP端口；不得为0。
 * @param name 连接名称；允许为空。
 * @return 成功返回连接记录指针；失败返回 NULL。
 *
 * @note 该函数组合 socket 连接与连接记录发布两个原子步骤。
 */
static inline struct connection_record *network_connect(struct network *this, const char *host,
                                                        uint16_t port, const char *name,
                                                        event_handler_t handler,
                                                        void *handler_context) {
    int socket_handle = -1;
    if (this == NULL) {
        return NULL;
    }
    if (network_open_client_socket(this, host, port, &socket_handle) != 0) {
        return NULL;
    }
    return network_add_connection(this, socket_handle, CONNECTION_CLIENT, name, handler,
                                  handler_context);
}

/**
 * @brief 打开一个 UDP socket，并按需绑定或连接默认对端。
 *
 * @param bind_address 本地绑定地址；连接模式允许为空。
 * @param bind_port 本地端口；0表示系统分配。
 * @param peer_host 默认对端地址；绑定模式允许为空。
 * @param peer_port 默认对端端口；绑定模式允许为0。
 * @param out_socket 输出 socket；不得为空。
 * @param out_port 输出实际本地端口；允许为空。
 *
 * @return 成功返回0；失败返回-1并保持 errno。
 *
 * @note 该函数只创建 socket，不登记网络记录。
 */
static inline int network_open_datagram_socket(const char *bind_address, uint16_t bind_port,
                                               const char *peer_host, uint16_t peer_port,
                                               int *out_socket, uint16_t *out_port) {
    struct addrinfo hints;
    struct addrinfo *addresses = NULL;
    struct addrinfo *address;
    char service[16];
    unsigned int attempts = 0U;
    int result = -1;

    if (out_socket == NULL) {
        errno = EINVAL;
        return -1;
    }
    *out_socket = -1;
    if (out_port != NULL) {
        *out_port = 0U;
    }
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_DGRAM;
    hints.ai_protocol = IPPROTO_UDP;
    if (peer_host == NULL) {
        hints.ai_flags = AI_PASSIVE;
    }
    (void)snprintf(service, sizeof(service), "%u",
                   (unsigned int)(peer_host ? peer_port : bind_port));
    if (getaddrinfo(peer_host != NULL
                        ? peer_host
                        : (bind_address != NULL && bind_address[0] != '\0' ? bind_address : NULL),
                    service, &hints, &addresses) != 0) {
        errno = EADDRNOTAVAIL;
        return -1;
    }
    for (address = addresses;
         address != NULL && attempts < CONFIG_PKGTOOL_NETWORK_ADDRESS_ATTEMPT_LIMIT;
         address = address->ai_next, attempts += 1U) {
        int socket_handle = socket(address->ai_family, address->ai_socktype, address->ai_protocol);
        if (socket_handle < 0) {
            continue;
        }
        if (peer_host == NULL) {
            int reuse = 1;
            struct sockaddr_storage local;
            socklen_t local_size = (socklen_t)sizeof(local);
            (void)setsockopt(socket_handle, SOL_SOCKET, SO_REUSEADDR, &reuse,
                             (socklen_t)sizeof(reuse));
            if (bind(socket_handle, address->ai_addr, address->ai_addrlen) != 0) {
                (void)close(socket_handle);
                continue;
            }
            if (out_port != NULL &&
                getsockname(socket_handle, (struct sockaddr *)&local, &local_size) == 0) {
                if (local.ss_family == AF_INET) {
                    *out_port = ntohs(((const struct sockaddr_in *)&local)->sin_port);
                } else if (local.ss_family == AF_INET6) {
                    *out_port = ntohs(((const struct sockaddr_in6 *)&local)->sin6_port);
                }
            }
        } else if (connect(socket_handle, address->ai_addr, address->ai_addrlen) != 0) {
            (void)close(socket_handle);
            continue;
        }
        *out_socket = socket_handle;
        result = 0;
        break;
    }
    freeaddrinfo(addresses);
    return result;
}

/**
 * @brief UDP 接收 worker 的前向声明。
 *
 * @param this 指向 datagram_record。
 *
 * @return 无返回值。
 *
 * @note 定义位于 UDP 记录发布函数之后。
 */
static inline void network_receive_datagram(void *this);

/**
 * @brief 登记 UDP 记录并启动接收 worker。
 *
 * @param this 指向网络管理器；不得为空。
 * @param socket_handle UDP socket；所有权转入连接池。
 * @param connected 是否具有 connect 默认对端。
 * @param name 名称；允许为空。
 * @param handler 数据回调；允许为空。
 * @param handler_context 回调上下文；允许为空。
 *
 * @return 成功返回 datagram_record 指针；失败返回 NULL。
 *
 * @note 失败时不发布记录，并回收已经取得的 socket、线程和内存。
 */
static inline struct datagram_record *network_add_datagram(
    struct network *this, int socket_handle, bool connected, const char *name,
    void (*handler)(void *, struct datagram_record *, const char *, uint16_t, const void *, size_t),
    void *handler_context) {
    struct datagram_record *datagram;
    struct connection_slot *connection_slot;
    struct thread_slot *worker_slot;

    if (this == NULL) {
        (void)close(socket_handle);
        errno = EINVAL;
        return NULL;
    }
    datagram = calloc(1U, sizeof(*datagram));
    if (datagram == NULL) {
        (void)close(socket_handle);
        errno = ENOMEM;
        return NULL;
    }
    (void)datagram_record_init(datagram, this);
    (void)datagram_record_set_socket(datagram, socket_handle);
    (void)datagram_record_set_connected(datagram, connected);
    (void)datagram_record_set_on_datagram(datagram, handler);
    (void)datagram_record_set_on_datagram_context(datagram, handler_context);
    (void)datagram_record_set_name(datagram, name);
    (void)datagram_record_set_buffer(datagram, malloc(network_get_receive_buffer_size(this)));
    worker_slot = thread_pool_acquire(network_get_workers(this));
    if (datagram_record_get_buffer(datagram) == NULL || worker_slot == NULL) {
        (void)datagram_record_release(datagram);
        free(datagram);
        (void)close(socket_handle);
        errno = ENOMEM;
        return NULL;
    }
    connection_slot = connection_pool_register(network_get_connections(this), name, socket_handle,
                                               CONNECTION_UDP, worker_slot);
    if (connection_slot == NULL) {
        (void)thread_pool_recycle(network_get_workers(this), worker_slot);
        (void)datagram_record_release(datagram);
        free(datagram);
        (void)close(socket_handle);
        errno = EMFILE;
        return NULL;
    }
    (void)datagram_record_set_worker_slot(datagram, worker_slot);
    (void)datagram_record_set_connection_slot(datagram, connection_slot);
    pthread_mutex_lock(network_get_mutex(this));
    if (!network_get_running(this)) {
        pthread_mutex_unlock(network_get_mutex(this));
        (void)connection_pool_close(network_get_connections(this), connection_slot);
        (void)datagram_record_release(datagram);
        free(datagram);
        errno = ESHUTDOWN;
        return NULL;
    }
    (void)datagram_record_set_next(datagram, network_get_datagram_head(this));
    (void)network_set_datagram_head(this, datagram);
    (void)network_set_datagram_count(this, network_get_datagram_count(this) + 1U);
    (void)datagram_record_set_active(datagram, true);
    if (thread_pool_describe(network_get_workers(this), worker_slot, name, network_receive_datagram,
                             datagram) != 0 ||
        thread_pool_run(network_get_workers(this), worker_slot) != 0) {
        (void)network_set_datagram_head(this, datagram_record_get_next(datagram));
        (void)network_set_datagram_count(this, network_get_datagram_count(this) - 1U);
        pthread_mutex_unlock(network_get_mutex(this));
        (void)connection_pool_close(network_get_connections(this), connection_slot);
        (void)datagram_record_release(datagram);
        free(datagram);
        errno = EIO;
        return NULL;
    }
    pthread_mutex_unlock(network_get_mutex(this));
    return datagram;
}

/**
 * @brief UDP 接收 worker，轮询 socket 并交付数据报。
 *
 * @param this 指向 datagram_record；不得为空。
 *
 * @return 无返回值。
 *
 * @note 关闭或网络停止后退出；数据回调不持有网络锁。
 */
static inline void network_receive_datagram(void *this) {
    struct datagram_record *datagram = this;
    struct network *network = datagram_record_get_owner(datagram);
    unsigned int retry_count = 0U;

    pthread_mutex_lock(network_get_mutex(network));
    (void)datagram_record_set_worker_thread(datagram, pthread_self());
    (void)datagram_record_set_worker_thread_valid(datagram, true);
    pthread_mutex_unlock(network_get_mutex(network));
    while (true) {
        struct pollfd descriptor;
        struct sockaddr_storage source;
        socklen_t source_size = (socklen_t)sizeof(source);
        char host[INET6_ADDRSTRLEN];
        char service[16];
        int ready;
        ssize_t received;

        pthread_mutex_lock(network_get_mutex(network));
        ready = datagram_record_get_closing(datagram) || !network_get_running(network);
        pthread_mutex_unlock(network_get_mutex(network));
        if (ready) {
            break;
        }
        descriptor.fd = datagram_record_get_socket(datagram);
        descriptor.events = POLLIN;
        descriptor.revents = 0;
        ready = poll(&descriptor, 1U, CONFIG_PKGTOOL_NETWORK_POLL_TIMEOUT_MILLISECONDS);
        if (ready == 0) {
            continue;
        }
        if (ready < 0) {
            if (errno == EINTR && retry_count < CONFIG_PKGTOOL_NETWORK_IO_RETRY_LIMIT) {
                retry_count += 1U;
                continue;
            }
            break;
        }
        retry_count = 0U;
        received = recvfrom(
            datagram_record_get_socket(datagram), datagram_record_get_buffer(datagram),
            network_get_receive_buffer_size(network), 0, (struct sockaddr *)&source, &source_size);
        if (received <= 0) {
            if (received < 0 && errno == EINTR) {
                continue;
            }
            break;
        }
        host[0] = '\0';
        service[0] = '\0';
        (void)getnameinfo((struct sockaddr *)&source, source_size, host, sizeof(host), service,
                          sizeof(service), NI_NUMERICHOST | NI_NUMERICSERV);
        if (datagram_record_get_on_datagram(datagram) != NULL) {
            datagram_record_get_on_datagram(datagram)(
                datagram_record_get_on_datagram_context(datagram), datagram, host,
                (uint16_t)strtoul(service, NULL, 10), datagram_record_get_buffer(datagram),
                (size_t)received);
        }
    }
    pthread_mutex_lock(network_get_mutex(network));
    (void)datagram_record_set_active(datagram, false);
    (void)datagram_record_set_worker_thread_valid(datagram, false);
    pthread_cond_broadcast(network_get_changed(network));
    pthread_mutex_unlock(network_get_mutex(network));
}

/**
 * @brief 申请绑定到本地端口的 UDP 数据报记录。
 *
 * @param this 指向网络管理器；不得为空。
 * @param bind_address 本地绑定地址；空字符串表示通配。
 * @param port 本地 UDP 端口；0表示系统分配。
 * @param name 名称；允许为空。
 * @param handler 数据回调；允许为空。
 * @param handler_context 回调上下文；允许为空。
 * @param out_port 输出实际端口；允许为空。
 *
 * @return 成功返回 datagram_record 指针；失败返回 NULL 并设置 errno。
 *
 * @note 该记录用于发送和接收无连接 UDP 数据报。
 */
static inline struct datagram_record *network_request_datagram_bind(
    struct network *this, const char *bind_address, uint16_t port, const char *name,
    void (*handler)(void *, struct datagram_record *, const char *, uint16_t, const void *, size_t),
    void *handler_context, uint16_t *out_port) {
    int socket_handle = -1;
    if (this == NULL) {
        errno = EINVAL;
        return NULL;
    }
    if (out_port != NULL) {
        *out_port = 0U;
    }
    if (network_open_datagram_socket(bind_address, port, NULL, 0U, &socket_handle, out_port) != 0) {
        return NULL;
    }
    return network_add_datagram(this, socket_handle, false, name, handler, handler_context);
}

/**
 * @brief 申请具有默认对端的 UDP 数据报记录。
 *
 * @param this 指向网络管理器；不得为空。
 * @param host 默认对端主机；不得为空。
 * @param port 默认对端端口；不得为0。
 * @param name 名称；允许为空。
 * @param handler 数据回调；允许为空。
 * @param handler_context 回调上下文；允许为空。
 *
 * @return 成功返回 datagram_record 指针；失败返回 NULL 并设置 errno。
 *
 * @note connect 只设置默认对端，不建立可靠连接。
 */
static inline struct datagram_record *network_request_datagram_connect(
    struct network *this, const char *host, uint16_t port, const char *name,
    void (*handler)(void *, struct datagram_record *, const char *, uint16_t, const void *, size_t),
    void *handler_context) {
    int socket_handle = -1;
    if (this == NULL || host == NULL || host[0] == '\0' || port == 0U) {
        errno = EINVAL;
        return NULL;
    }
    if (network_open_datagram_socket(NULL, 0U, host, port, &socket_handle, NULL) != 0) {
        return NULL;
    }
    return network_add_datagram(this, socket_handle, true, name, handler, handler_context);
}

/**
 * @brief 通过 UDP 记录发送一个数据报。
 *
 * @param this 指向网络管理器；不得为空。
 * @param datagram 目标 UDP 记录；不得为空。
 * @param host 目标主机；已 connect 的记录允许为空。
 * @param port 目标端口；已 connect 的记录允许为0。
 * @param data 数据指针；允许为空但 size 也必须为0。
 * @param size 数据报长度。
 * @param out_sent 输出发送长度；允许为空。
 *
 * @return 成功返回0；失败返回-1并保留 errno。
 *
 * @note UDP 保持单次数据报语义，不把一次 send 拆成应用层多段。
 */
static inline int network_send_datagram(struct network *this, struct datagram_record *datagram,
                                        const char *host, uint16_t port, const void *data,
                                        size_t size, size_t *out_sent) {
    struct addrinfo hints;
    struct addrinfo *addresses = NULL;
    struct addrinfo *address;
    char service[16];
    ssize_t sent;
    int result = -1;

    if (out_sent != NULL) {
        *out_sent = 0U;
    }
    if (this == NULL || datagram == NULL || (data == NULL && size != 0U)) {
        errno = EINVAL;
        return -1;
    }
    pthread_mutex_lock(network_get_mutex(this));
    if (datagram_record_get_closing(datagram) || !datagram_record_get_active(datagram)) {
        pthread_mutex_unlock(network_get_mutex(this));
        errno = ESHUTDOWN;
        return -1;
    }
    (void)datagram_record_set_io_users(datagram, datagram_record_get_io_users(datagram) + 1U);
    pthread_mutex_unlock(network_get_mutex(this));

    if (host == NULL && datagram_record_get_connected(datagram)) {
        sent = send(datagram_record_get_socket(datagram), data, size, MSG_NOSIGNAL);
    } else {
        memset(&hints, 0, sizeof(hints));
        hints.ai_family = AF_UNSPEC;
        hints.ai_socktype = SOCK_DGRAM;
        hints.ai_protocol = IPPROTO_UDP;
        (void)snprintf(service, sizeof(service), "%u", (unsigned int)port);
        if (host == NULL || port == 0U || getaddrinfo(host, service, &hints, &addresses) != 0) {
            addresses = NULL;
            sent = -1;
            errno = EINVAL;
        } else {
            sent = -1;
            for (address = addresses; address != NULL; address = address->ai_next) {
                sent = sendto(datagram_record_get_socket(datagram), data, size, MSG_NOSIGNAL,
                              address->ai_addr, address->ai_addrlen);
                if (sent >= 0) {
                    break;
                }
            }
        }
        freeaddrinfo(addresses);
    }
    pthread_mutex_lock(network_get_mutex(this));
    (void)datagram_record_set_io_users(datagram, datagram_record_get_io_users(datagram) - 1U);
    pthread_cond_broadcast(network_get_changed(this));
    pthread_mutex_unlock(network_get_mutex(this));
    if (sent >= 0) {
        if (out_sent != NULL) {
            *out_sent = (size_t)sent;
        }
        result = 0;
    }
    return result;
}

/**
 * @brief 等待 UDP 发送用户离开。
 *
 * @param this 网络管理器；不得为空。
 * @param datagram UDP 记录；不得为空。
 *
 * @return 全部发送用户退出时返回0；超时返回-1。
 *
 * @note 使用与 TCP IO 相同的等待上限。
 */
static inline int network_wait_datagram_io_users(struct network *this,
                                                 struct datagram_record *datagram) {
    struct timespec deadline;
    (void)time(&deadline.tv_sec);
    deadline.tv_sec += CONFIG_PKGTOOL_NETWORK_IO_WAIT_TIMEOUT_SECONDS;
    deadline.tv_nsec = 0;
    pthread_mutex_lock(network_get_mutex(this));
    while (datagram_record_get_io_users(datagram) != 0U) {
        int wait_result =
            pthread_cond_timedwait(network_get_changed(this), network_get_mutex(this), &deadline);
        if (wait_result == ETIMEDOUT) {
            pthread_mutex_unlock(network_get_mutex(this));
            return -1;
        }
    }
    pthread_mutex_unlock(network_get_mutex(this));
    return 0;
}

/**
 * @brief Tests whether one connection is owned by the epoll reactor.
 *
 * @param this Network manager.
 * @param connection Connection record.
 * @return 1 when reactor-owned; otherwise 0.
 */
static inline int network_connection_is_reactor_owned(
    struct network *this, struct connection_record *connection) {
    int owned;
    if (this == NULL || connection == NULL)
        return 0;
    pthread_mutex_lock(network_get_mutex(this));
    connection = network_find_connection_locked(this, connection);
    owned = connection != NULL &&
        connection_record_get_reactor_owned(connection);
    pthread_mutex_unlock(network_get_mutex(this));
    return owned;
}

/**
 * @brief Enqueues one copied buffer for reactor-owned nonblocking send.
 *
 * @param this Network manager.
 * @param connection Reactor connection.
 * @param data Source bytes.
 * @param size Byte count.
 * @return 0 when the full buffer was enqueued; -1 otherwise.
 */
static inline int network_reactor_enqueue_write(
    struct network *this, struct connection_record *connection,
    const void *data, size_t size) {
    struct network_write_block *block;
    int attached;
    int in_reactor;
    if (this == NULL || connection == NULL || data == NULL || size == 0U)
        return -1;
    pthread_mutex_lock(network_get_mutex(this));
    connection = network_find_connection_locked(this, connection);
    if (connection == NULL ||
        !connection_record_get_reactor_owned(connection) ||
        connection_record_get_closing(connection) ||
        !connection_record_get_active(connection) ||
        connection_record_get_abort_requested(connection)) {
        pthread_mutex_unlock(network_get_mutex(this));
        errno = ESHUTDOWN;
        return -1;
    }
    if (connection_record_get_queued_bytes(connection) >
            CONFIG_PKGTOOL_NETWORK_WRITE_QUEUE_CAPACITY ||
        size > CONFIG_PKGTOOL_NETWORK_WRITE_QUEUE_CAPACITY -
            connection_record_get_queued_bytes(connection)) {
        (void)connection_record_set_abort_requested(connection, true);
        (void)network_reactor_wake(this);
        pthread_mutex_unlock(network_get_mutex(this));
        errno = ENOBUFS;
        return -1;
    }
    pthread_mutex_unlock(network_get_mutex(this));
    block = malloc(sizeof(*block));
    if (block == NULL ||
        network_write_block_init(block, data, size) != 0) {
        free(block);
        errno = ENOMEM;
        return -1;
    }
    pthread_mutex_lock(network_get_mutex(this));
    connection = network_find_connection_locked(this, connection);
    if (connection == NULL ||
        !connection_record_get_reactor_owned(connection) ||
        connection_record_get_closing(connection) ||
        !connection_record_get_active(connection) ||
        connection_record_get_abort_requested(connection)) {
        pthread_mutex_unlock(network_get_mutex(this));
        (void)network_write_block_release(block);
        free(block);
        errno = ESHUTDOWN;
        return -1;
    }
    if (connection_record_get_queued_bytes(connection) >
            CONFIG_PKGTOOL_NETWORK_WRITE_QUEUE_CAPACITY ||
        size > CONFIG_PKGTOOL_NETWORK_WRITE_QUEUE_CAPACITY -
            connection_record_get_queued_bytes(connection)) {
        (void)connection_record_set_abort_requested(connection, true);
        (void)network_reactor_wake(this);
        pthread_mutex_unlock(network_get_mutex(this));
        (void)network_write_block_release(block);
        free(block);
        errno = ENOBUFS;
        return -1;
    }
    if (connection_record_get_write_tail(connection) == NULL) {
        (void)connection_record_set_write_head(connection, block);
    } else {
        (void)network_write_block_set_next(
            connection_record_get_write_tail(connection), block);
    }
    (void)connection_record_set_write_tail(connection, block);
    (void)connection_record_set_queued_bytes(
        connection,
        connection_record_get_queued_bytes(connection) + size);
    attached = connection_record_get_reactor_attached(connection);
    if (network_reactor_update_interest_locked(this, connection) != 0) {
        struct network_write_block *head =
            connection_record_get_write_head(connection);
        struct network_write_block *tail =
            connection_record_get_write_tail(connection);
        if (tail != NULL && tail != block) {
            struct network_write_block *cursor = head;
            while (cursor != NULL &&
                   network_write_block_get_next(cursor) != block)
                cursor = network_write_block_get_next(cursor);
            if (cursor != NULL)
                (void)network_write_block_set_next(cursor, NULL);
            (void)connection_record_set_write_tail(connection, cursor);
        } else {
            (void)connection_record_set_write_head(connection, NULL);
            (void)connection_record_set_write_tail(connection, NULL);
        }
        (void)connection_record_set_queued_bytes(
            connection,
            connection_record_get_queued_bytes(connection) - size);
        pthread_mutex_unlock(network_get_mutex(this));
        (void)network_write_block_release(block);
        free(block);
        return -1;
    }
    (void)network_reactor_wake(this);
    pthread_mutex_unlock(network_get_mutex(this));
    in_reactor =
        network_reactor_get_thread_started(network_get_reactor(this)) &&
        pthread_equal(
            network_reactor_get_thread(network_get_reactor(this)),
            pthread_self());
    if (in_reactor && attached)
        (void)network_reactor_flush_writes(this, connection, 0);
    return 0;
}

/**
 * @brief 关闭 UDP 数据报记录。
 *
 * @param this 指向网络管理器；不得为空。
 * @param datagram 目标 UDP 记录；不得为空。
 *
 * @return 成功返回0；失败返回-1。
 *
 * @note 停止接收 worker 后才释放记录。
 */
static inline int network_close_datagram(struct network *this, struct datagram_record *datagram) {
    int close_result;
    if (this == NULL || datagram == NULL) {
        errno = EINVAL;
        return -1;
    }
    pthread_mutex_lock(network_get_mutex(this));
    if (datagram_record_get_closing(datagram)) {
        pthread_mutex_unlock(network_get_mutex(this));
        return -1;
    }
    if (datagram_record_get_worker_thread_valid(datagram) &&
        pthread_equal(datagram_record_get_worker_thread(datagram), pthread_self())) {
        pthread_mutex_unlock(network_get_mutex(this));
        return -1;
    }
    (void)datagram_record_set_closing(datagram, true);
    pthread_mutex_unlock(network_get_mutex(this));

    if (network_wait_datagram_io_users(this, datagram) != 0) {
        pthread_mutex_lock(network_get_mutex(this));
        (void)datagram_record_set_closing(datagram, false);
        pthread_mutex_unlock(network_get_mutex(this));
        return -1;
    }
    close_result = connection_pool_close(network_get_connections(this),
                                         datagram_record_get_connection_slot(datagram));
    if (close_result == -1) {
        return -1;
    }
    pthread_mutex_lock(network_get_mutex(this));
    {
        struct datagram_record *previous = NULL;
        struct datagram_record *current = network_get_datagram_head(this);
        while (current != NULL && current != datagram) {
            previous = current;
            current = datagram_record_get_next(current);
        }
        if (current == NULL) {
            pthread_mutex_unlock(network_get_mutex(this));
            return -1;
        }
        if (previous == NULL) {
            (void)network_set_datagram_head(this, datagram_record_get_next(current));
        } else {
            (void)datagram_record_set_next(previous, datagram_record_get_next(current));
        }
        if (network_get_datagram_count(this) > 0U) {
            (void)network_set_datagram_count(this, network_get_datagram_count(this) - 1U);
        }
    }
    pthread_cond_broadcast(network_get_changed(this));
    pthread_mutex_unlock(network_get_mutex(this));
    (void)datagram_record_release(datagram);
    free(datagram);
    return close_result;
}

/**
 * @brief 返回当前 UDP 记录数量。
 *
 * @param this 指向网络管理器；允许为空。
 *
 * @return 返回当前数量；this为空时返回0。
 *
 * @note 只读计数。
 */
static inline size_t network_datagram_count(struct network *this) {
    return this == NULL ? 0U : network_get_datagram_count(this);
}

/**
 * @brief 完整发送字节缓冲区。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param connection 目标连接记录原始指针；不得为空。
 * @param data 数据指针；长度为零时允许为空。
 * @param size 数据或缓冲区大小。
 * @param out_sent 输出已发送字节数。
 *
 * @return 成功返回 0；失败返回 -1。
 *
 * @note
 * connection不属于当前网络、未激活或正在关闭时返回-1；
 * 失败时out_sent报告已经发送的字节数。
 */
static inline int network_send(struct network *this, struct connection_record *connection,
                               const void *data, size_t size, size_t *out_sent) {
    const unsigned char *bytes = data;
    size_t sent_total = 0U;
    unsigned int retry_count = 0U;
    int send_error = 0;

    if (out_sent != NULL) {
        *out_sent = 0U;
    }
    if (this == NULL || connection == NULL || (data == NULL && size != 0U)) {
        return -1;
    }
    if (size == 0U) {
        return 0;
    }
    if (network_connection_is_reactor_owned(this, connection)) {
        if (network_reactor_enqueue_write(
                this, connection, data, size) != 0)
            return -1;
        if (out_sent != NULL)
            *out_sent = size;
        return 0;
    }
    pthread_mutex_lock(network_get_mutex(this));
    connection = network_find_connection_locked(this, connection);
    if (connection == NULL || connection_record_get_closing(connection) ||
        !connection_record_get_active(connection)) {
        pthread_mutex_unlock(network_get_mutex(this));
        return -1;
    }
    (void)connection_record_set_io_users(connection,
                                         connection_record_get_io_users(connection) + 1U);
    pthread_mutex_unlock(network_get_mutex(this));

    while (sent_total < size) {
        ssize_t sent = send(connection_record_get_socket(connection), bytes + sent_total,
                            size - sent_total, MSG_NOSIGNAL);
        if (sent > 0) {
            sent_total += (size_t)sent;
            continue;
        }
        if (sent < 0 && errno == EINTR) {
            retry_count += 1U;
            if (retry_count >= CONFIG_PKGTOOL_NETWORK_IO_RETRY_LIMIT) {
                send_error = EINTR;
                break;
            }
            continue;
        }
        send_error = sent == 0 ? EPIPE : errno;
        break;
    }
    pthread_mutex_lock(network_get_mutex(this));
    (void)connection_record_set_io_users(connection,
                                         connection_record_get_io_users(connection) - 1U);
    pthread_cond_broadcast(network_get_changed(this));
    pthread_mutex_unlock(network_get_mutex(this));
    if (out_sent != NULL) {
        *out_sent = sent_total;
    }
    return send_error == 0 ? 0 : -1;
}

/**
 * @brief 等待某连接上的直接发送用户全部退出。
 *
 * @param this 指向 network 对象；不得为空。
 * @param connection 指向正在关闭的连接记录；不得为空。
 *
 * @return 0 所有用户已退出；-1 表示等待超时。
 *
 * @note 最多等待 CONFIG_PKGTOOL_NETWORK_IO_WAIT_TIMEOUT_SECONDS 秒。
 */
static inline int network_wait_connection_io_users(struct network *this,
                                                   struct connection_record *connection) {
    struct timespec deadline;
    (void)time(&deadline.tv_sec);
    deadline.tv_sec += CONFIG_PKGTOOL_NETWORK_IO_WAIT_TIMEOUT_SECONDS;
    deadline.tv_nsec = 0;
    pthread_mutex_lock(network_get_mutex(this));
    while (connection_record_get_io_users(connection) != 0U) {
        int wait_result =
            pthread_cond_timedwait(network_get_changed(this), network_get_mutex(this), &deadline);
        if (wait_result == ETIMEDOUT) {
            pthread_mutex_unlock(network_get_mutex(this));
            return -1;
        }
    }
    pthread_mutex_unlock(network_get_mutex(this));
    return 0;
}

/**
 * @brief 从网络管理器链表中移除连接记录并减少计数。
 *
 * @param this 指向 network 对象；不得为空。
 * @param connection 要移除的连接记录；不得为空。
 *
 * @return 0 找到并移除成功；-1 表示记录不在链表中。
 *
 * @note 调用者必须持有 network mutex。
 */
static inline int network_unlink_connection_locked(struct network *this,
                                                   struct connection_record *connection) {
    struct connection_record *previous = NULL;
    struct connection_record *current = network_get_connection_head(this);
    while (current != NULL) {
        struct connection_record *next = connection_record_get_next(current);
        if (current == connection) {
            if (previous == NULL) {
                (void)network_set_connection_head(this, next);
            } else {
                (void)connection_record_set_next(previous, next);
            }
            if (network_get_connection_count(this) > 0U) {
                (void)network_set_connection_count(this, network_get_connection_count(this) - 1U);
            }
            return 0;
        }
        previous = current;
        current = next;
    }
    return -1;
}

/**
 * @brief 关闭连接及底层资源。
 *
 * @param this 指向 network 对象；不得为空。
 * @param connection 连接记录原始指针。
 *
 * @return 0 成功；-1 表示 worker 未停止且记录保留；
 *         -2 表示记录已释放但底层 socket close 系统调用失败。
 *
 * @note -1 路径保留连接记录供后续重试，-2 路径不会留下悬空 worker。
 */
static inline int network_close_connection(struct network *this,
                                           struct connection_record *connection) {
    int close_result;
    int result = 0;
    if (this == NULL || connection == NULL) {
        return -1;
    }
    pthread_mutex_lock(network_get_mutex(this));
    connection = network_find_connection_locked(this, connection);
    if (connection == NULL || connection_record_get_closing(connection)) {
        pthread_mutex_unlock(network_get_mutex(this));
        return -1;
    }
    if (connection_record_get_worker_thread_valid(connection) &&
        pthread_equal(connection_record_get_worker_thread(connection), pthread_self())) {
        pthread_mutex_unlock(network_get_mutex(this));
        return -1;
    }
    if (connection_record_get_reactor_owned(connection) &&
        network_reactor_get_thread_started(network_get_reactor(this)) &&
        pthread_equal(
            network_reactor_get_thread(network_get_reactor(this)),
            pthread_self())) {
        pthread_mutex_unlock(network_get_mutex(this));
        return -1;
    }
    (void)connection_record_set_closing(connection, true);
    if (connection_record_get_reactor_owned(connection))
        (void)network_reactor_detach_connection_locked(this, connection);
    pthread_mutex_unlock(network_get_mutex(this));

    (void)shutdown(connection_record_get_socket(connection), SHUT_RDWR);
    if (network_wait_connection_io_users(this, connection) != 0) {
        pthread_mutex_lock(network_get_mutex(this));
        (void)connection_record_set_closing(connection, false);
        pthread_mutex_unlock(network_get_mutex(this));
        return -1;
    }
    if (connection_record_get_reactor_owned(connection)) {
        pthread_mutex_lock(network_get_mutex(this));
        (void)network_reactor_drop_writes_locked(this, connection);
        pthread_mutex_unlock(network_get_mutex(this));
    }
    close_result = connection_pool_close(network_get_connections(this),
                                         connection_record_get_connection_slot(connection));
    if (close_result == -1) {
        pthread_mutex_lock(network_get_mutex(this));
        if (connection_record_get_closing(connection)) {
            (void)connection_record_set_closing(connection, false);
        }
        pthread_mutex_unlock(network_get_mutex(this));
        return -1;
    }
    if (close_result != 0) {
        result = close_result;
    }

    pthread_mutex_lock(network_get_mutex(this));
    if (network_unlink_connection_locked(this, connection) != 0) {
        pthread_mutex_unlock(network_get_mutex(this));
        return -1;
    }
    pthread_cond_broadcast(network_get_changed(this));
    pthread_mutex_unlock(network_get_mutex(this));
    if (connection_record_release(connection) != 0) {
        result = -1;
    }
    free(connection);
    return result;
}

/**
 * @brief 从网络管理器链表中移除监听记录并减少计数。
 *
 * @param this 指向 network 对象；不得为空。
 * @param listener 要移除的监听记录；不得为空。
 *
 * @return 0 找到并移除成功；-1 表示记录不在链表中。
 *
 * @note 调用者必须持有 network mutex。
 */
static inline int network_unlink_listener_locked(struct network *this,
                                                 struct listener_record *listener) {
    struct listener_record *previous = NULL;
    struct listener_record *current = network_get_listener_head(this);
    while (current != NULL) {
        struct listener_record *next = listener_record_get_next(current);
        if (current == listener) {
            if (previous == NULL) {
                (void)network_set_listener_head(this, next);
            } else {
                (void)listener_record_set_next(previous, next);
            }
            if (network_get_listener_count(this) > 0U) {
                (void)network_set_listener_count(this, network_get_listener_count(this) - 1U);
            }
            return 0;
        }
        previous = current;
        current = next;
    }
    return -1;
}

/**
 * @brief 关闭监听器及底层资源。
 *
 * @param this 指向 network 对象；不得为空。
 * @param listener 监听记录原始指针。
 *
 * @return 0 成功；-1 表示 worker 未停止且监听记录保留；
 *         -2 表示监听记录已释放但 socket close 系统调用失败。
 *
 * @note 返回 -1 时禁止释放监听记录，避免 reactor accept 回调持有悬空指针。
 */
static inline int network_close_listener(struct network *this, struct listener_record *listener) {
    struct thread_slot *worker_slot;
    int result = 0;
    if (this == NULL || listener == NULL) {
        return -1;
    }
    pthread_mutex_lock(network_get_mutex(this));
    listener = network_find_listener_locked(this, listener);
    if (listener == NULL || listener_record_get_closing(listener)) {
        pthread_mutex_unlock(network_get_mutex(this));
        return -1;
    }
    (void)listener_record_set_closing(listener, true);
    worker_slot = listener_record_get_worker_slot(listener);
    if (worker_slot == NULL)
        (void)network_reactor_detach_listener_locked(this, listener);
    pthread_mutex_unlock(network_get_mutex(this));

    (void)shutdown(listener_record_get_socket(listener), SHUT_RDWR);
    if (worker_slot == NULL) {
        struct timespec deadline;
        (void)time(&deadline.tv_sec);
        deadline.tv_sec += CONFIG_PKGTOOL_NETWORK_IO_WAIT_TIMEOUT_SECONDS;
        deadline.tv_nsec = 0;
        pthread_mutex_lock(network_get_mutex(this));
        while (listener_record_get_io_users(listener) != 0U) {
            int wait_result = pthread_cond_timedwait(
                network_get_changed(this), network_get_mutex(this),
                &deadline);
            if (wait_result == ETIMEDOUT) {
                pthread_mutex_unlock(network_get_mutex(this));
                return -1;
            }
        }
        pthread_mutex_unlock(network_get_mutex(this));
    } else if (thread_pool_request_stop(network_get_workers(this), worker_slot) != 0 ||
               thread_pool_wait(network_get_workers(this), worker_slot) != 0 ||
               thread_pool_recycle(network_get_workers(this), worker_slot) != 0) {
        return -1;
    }
    pthread_mutex_lock(network_get_mutex(this));
    if (listener_record_release(listener) != 0) {
        result = -2;
    }
    if (network_unlink_listener_locked(this, listener) != 0) {
        pthread_mutex_unlock(network_get_mutex(this));
        return -1;
    }
    pthread_cond_broadcast(network_get_changed(this));
    pthread_mutex_unlock(network_get_mutex(this));
    free(listener);
    return result;
}

/**
 * @brief 返回活动连接数量。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回当前数量。
 *
 * @note 失败时不保证外部副作用已回滚，调用者必须检查返回值和对象状态。
 */
static inline size_t network_connection_count(struct network *this) {
    return this == NULL ? 0U : network_get_connection_count(this);
}

/**
 * @brief 返回活动监听数量。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回当前数量。
 *
 * @note 失败时不保证外部副作用已回滚，调用者必须检查返回值和对象状态。
 */
static inline size_t network_listener_count(struct network *this) {
    return this == NULL ? 0U : network_get_listener_count(this);
}

/**
 * @brief 停止并释放网络管理器。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 0 表示完整释放；-1 表示释放未完成；
 *         -2 表示全部对象已释放但有 socket close 系统调用失败。
 *
 * @note 存在活动回调时拒绝释放；-1 停止后续释放以保留仍被 worker 引用的对象。
 */
static inline int network_release(struct network *this) {
    int result = 0;
    int close_result;

    if (this == NULL) {
        return -1;
    }
    pthread_mutex_lock(network_get_mutex(this));
    if (network_get_callbacks_active(this) != 0U) {
        pthread_mutex_unlock(network_get_mutex(this));
        return -1;
    }
    (void)network_set_running(this, false);
    pthread_cond_broadcast(network_get_changed(this));
    pthread_mutex_unlock(network_get_mutex(this));
    if (network_reactor_stop(this) != 0)
        return -1;

    while (network_get_datagram_head(this) != NULL) {
        close_result = network_close_datagram(this, network_get_datagram_head(this));
        if (close_result == -1) {
            return -1;
        }
        if (close_result != 0) {
            result = close_result;
        }
    }
    while (network_get_listener_head(this) != NULL) {
        close_result = network_close_listener(this, network_get_listener_head(this));
        if (close_result == -1) {
            return -1;
        }
        if (close_result != 0) {
            result = close_result;
        }
    }
    while (network_get_connection_head(this) != NULL) {
        close_result = network_close_connection(this, network_get_connection_head(this));
        if (close_result == -1) {
            return -1;
        }
        if (close_result != 0) {
            result = close_result;
        }
    }
    if (connection_pool_release(network_get_connections(this)) != 0) {
        return -1;
    }
    if (thread_pool_release(network_get_workers(this)) != 0) {
        return -1;
    }
    (void)network_reactor_release(network_get_reactor(this));
    if (pthread_cond_destroy(network_get_changed(this)) != 0) {
        return -1;
    }
    if (pthread_mutex_destroy(network_get_mutex(this)) != 0) {
        return -1;
    }
    return result;
}

#endif
