/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file connection_record.h
 * @brief Defines one TCP connection record, its receive buffer and callback context.
 * @note The record borrows a socket slot and worker slot while it is active.
 */
#ifndef _CONNECTION_RECORD_H_
#define _CONNECTION_RECORD_H_

#include <pthread.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#include "connection_slot.h"
#include "network_write_block.h"

struct network;
struct thread_slot;

struct connection_record {
    struct network *owner;
    struct connection_record *next;
    struct thread_slot *worker_slot;
    struct connection_slot *connection_slot;
    enum connection_role role;
    void (*event_handler)(void *context, int event, struct connection_record *connection,
                          const void *data, size_t data_size, int system_error);
    void *event_context;
    void *owner_context;
    int socket_handle;
    unsigned char *buffer;
    struct network_write_block *write_head;
    struct network_write_block *write_tail;
    uint64_t deadline_ms;
    size_t queued_bytes;
    size_t io_users;
    uint32_t timeout_ms;
    pthread_t worker_thread;
    bool worker_thread_valid;
    bool closing;
    bool active;
    bool reactor_owned;
    bool reactor_attached;
    bool abort_requested;
};

/**
 * @brief 读取 connection_record 的 owner 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline struct network *connection_record_get_owner(struct connection_record *this) {
    return this->owner;
}

/**
 * @brief 设置 connection_record 的 owner 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param owner 新的所有者对象。
 *
 * @return 固定返回 0。
 *
 * @note 只写字段，不执行业务校验；调用者负责同步和生命周期。
 */
static inline int connection_record_set_owner(struct connection_record *this,
                                              struct network *owner) {
    this->owner = owner;
    return 0;
}

/**
 * @brief Reads the protocol owner's borrowed connection context.
 *
 * @param this Connection record.
 * @return Borrowed owner context or NULL.
 *
 * @note The owner must clear this pointer before destroying its context.
 */
static inline void *connection_record_get_owner_context(
    struct connection_record *this) {
    return this == NULL ? NULL : this->owner_context;
}

/**
 * @brief Replaces the protocol owner's borrowed connection context.
 *
 * @param this Connection record.
 * @param context Borrowed owner context or NULL.
 * @return 0 on success; -1 for NULL connection input.
 */
static inline int connection_record_set_owner_context(
    struct connection_record *this, void *context) {
    if (this == NULL)
        return -1;
    this->owner_context = context;
    return 0;
}

/**
 * @brief 读取 connection_record 的 next 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline struct connection_record *connection_record_get_next(struct connection_record *this) {
    return this->next;
}

/**
 * @brief 设置 connection_record 的 next 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param next 链表下一个对象。
 *
 * @return 固定返回 0。
 *
 * @note 只写字段，不执行业务校验；调用者负责同步和生命周期。
 */
static inline int connection_record_set_next(struct connection_record *this,
                                             struct connection_record *next) {
    this->next = next;
    return 0;
}

/**
 * @brief 读取 connection_record 的 worker slot 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline struct thread_slot *
connection_record_get_worker_slot(struct connection_record *this) {
    return this->worker_slot;
}

/**
 * @brief 设置 connection_record 的 worker slot 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param worker_slot 负责该连接的线程槽指针；允许为空。
 *
 * @return 固定返回 0。
 *
 * @note 只写字段，不执行业务校验；调用者负责同步和生命周期。
 */
static inline int connection_record_set_worker_slot(struct connection_record *this,
                                                    struct thread_slot *worker_slot) {
    this->worker_slot = worker_slot;
    return 0;
}

/**
 * @brief 读取 connection_record 所属的连接槽。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回连接池槽位原始指针。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline struct connection_slot *
connection_record_get_connection_slot(struct connection_record *this) {
    return this->connection_slot;
}

/**
 * @brief 设置 connection_record 所属的连接槽。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param connection_slot 连接池槽位原始指针；允许为空。
 *
 * @return 固定返回 0。
 *
 * @note 槽位必须由当前网络管理器的连接池持有。
 */
static inline int connection_record_set_connection_slot(struct connection_record *this,
                                                        struct connection_slot *connection_slot) {
    this->connection_slot = connection_slot;
    return 0;
}

/**
 * @brief 读取 connection_record 的连接角色。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回 CLIENT 或 SERVER 连接角色。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline enum connection_role connection_record_get_role(struct connection_record *this) {
    return this->role;
}

/**
 * @brief 设置 connection_record 的连接角色。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param role 连接角色；必须是合法的 connection_role 值。
 *
 * @return 固定返回 0。
 *
 * @note 角色只在登记连接时设置，发布句柄后不得修改。
 */
static inline int connection_record_set_role(struct connection_record *this,
                                             enum connection_role role) {
    this->role = role;
    return 0;
}

/**
 * @brief 读取 connection_record 的连接事件钩子。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回事件钩子函数。
 *
 * @note 只读访问。
 */
static inline void (*connection_record_get_event_handler(struct connection_record *this))(
    void *, int, struct connection_record *, const void *, size_t, int) {
    return this->event_handler;
}

/**
 * @brief 设置 connection_record 的连接事件钩子。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param handler 事件钩子；允许为空。
 *
 * @return 固定返回 0。
 *
 * @note 该钩子只服务当前连接。
 */
static inline int connection_record_set_event_handler(struct connection_record *this,
                                                      void (*handler)(void *, int,
                                                                      struct connection_record *,
                                                                      const void *, size_t, int)) {
    this->event_handler = handler;
    return 0;
}

/**
 * @brief 读取 connection_record 的事件上下文。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回上下文指针。
 *
 * @note 只读访问。
 */
static inline void *connection_record_get_event_context(struct connection_record *this) {
    return this->event_context;
}

/**
 * @brief 设置 connection_record 的事件上下文。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param context 上下文指针；允许为空。
 *
 * @return 固定返回 0。
 *
 * @note 该上下文只服务当前连接。
 */
static inline int connection_record_set_event_context(struct connection_record *this,
                                                      void *context) {
    this->event_context = context;
    return 0;
}

/**
 * @brief 读取 connection_record 的 socket 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline int connection_record_get_socket(struct connection_record *this) {
    return this->socket_handle;
}

/**
 * @brief 设置 connection_record 的 socket 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param socket_handle socket 描述符；必须非负。
 *
 * @return 固定返回 0。
 *
 * @note 只写字段，不执行业务校验；调用者负责同步和生命周期。
 */
static inline int connection_record_set_socket(struct connection_record *this, int socket_handle) {
    this->socket_handle = socket_handle;
    return 0;
}

/**
 * @brief 读取 connection_record 的 buffer 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline unsigned char *connection_record_get_buffer(struct connection_record *this) {
    return this->buffer;
}

/**
 * @brief 设置 connection_record 的 buffer 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param buffer 接收缓冲区指针。
 *
 * @return 固定返回 0。
 *
 * @note 只写字段，不执行业务校验；调用者负责同步和生命周期。
 */
static inline int connection_record_set_buffer(struct connection_record *this,
                                               unsigned char *buffer) {
    this->buffer = buffer;
    return 0;
}

/** @brief Reads first queued write block. @param this Connection. @return Head. */
static inline struct network_write_block *connection_record_get_write_head(
    struct connection_record *this) {
    return this->write_head;
}

/** @brief Sets first queued write block. @param this Connection. @param value Head. @return 0. */
static inline int connection_record_set_write_head(
    struct connection_record *this, struct network_write_block *value) {
    this->write_head = value;
    return 0;
}

/** @brief Reads last queued write block. @param this Connection. @return Tail. */
static inline struct network_write_block *connection_record_get_write_tail(
    struct connection_record *this) {
    return this->write_tail;
}

/** @brief Sets last queued write block. @param this Connection. @param value Tail. @return 0. */
static inline int connection_record_set_write_tail(
    struct connection_record *this, struct network_write_block *value) {
    this->write_tail = value;
    return 0;
}

/** @brief Reads queued write bytes. @param this Connection. @return Byte count. */
static inline size_t connection_record_get_queued_bytes(
    struct connection_record *this) {
    return this->queued_bytes;
}

/** @brief Sets queued write bytes. @param this Connection. @param value Byte count. @return 0. */
static inline int connection_record_set_queued_bytes(
    struct connection_record *this, size_t value) {
    this->queued_bytes = value;
    return 0;
}

/** @brief Reads absolute timeout deadline. @param this Connection. @return Milliseconds or 0. */
static inline uint64_t connection_record_get_deadline_ms(
    struct connection_record *this) {
    return this->deadline_ms;
}

/** @brief Sets absolute timeout deadline. @param this Connection. @param value Milliseconds or 0. @return 0. */
static inline int connection_record_set_deadline_ms(
    struct connection_record *this, uint64_t value) {
    this->deadline_ms = value;
    return 0;
}

/** @brief Reads reactor ownership flag. @param this Connection. @return Flag. */
static inline bool connection_record_get_reactor_owned(
    struct connection_record *this) {
    return this->reactor_owned;
}

/** @brief Sets reactor ownership flag. @param this Connection. @param value Flag. @return 0. */
static inline int connection_record_set_reactor_owned(
    struct connection_record *this, bool value) {
    this->reactor_owned = value;
    return 0;
}

/** @brief Reads reactor registration flag. @param this Connection. @return Flag. */
static inline bool connection_record_get_reactor_attached(
    struct connection_record *this) {
    return this->reactor_attached;
}

/** @brief Sets reactor registration flag. @param this Connection. @param value Flag. @return 0. */
static inline int connection_record_set_reactor_attached(
    struct connection_record *this, bool value) {
    this->reactor_attached = value;
    return 0;
}

/** @brief Reads deferred abort flag. @param this Connection. @return Flag. */
static inline bool connection_record_get_abort_requested(
    struct connection_record *this) {
    return this->abort_requested;
}

/** @brief Sets deferred abort flag. @param this Connection. @param value Flag. @return 0. */
static inline int connection_record_set_abort_requested(
    struct connection_record *this, bool value) {
    this->abort_requested = value;
    return 0;
}

/**
 * @brief 读取 connection_record 的 io users 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline size_t connection_record_get_io_users(struct connection_record *this) {
    return this->io_users;
}

/**
 * @brief 设置 connection_record 的 io users 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param io_users 直接使用 socket 的调用者数量。
 *
 * @return 固定返回 0。
 *
 * @note 只写字段，不执行业务校验；调用者负责同步和生命周期。
 */
static inline int connection_record_set_io_users(struct connection_record *this, size_t io_users) {
    this->io_users = io_users;
    return 0;
}

/**
 * @brief Reads the connection timeout in milliseconds.
 *
 * @param this Target connection; must not be NULL.
 *
 * @return Returns the configured timeout, or 0 when unset.
 *
 * @note Read-only accessor.
 */
static inline uint32_t connection_record_get_timeout_ms(struct connection_record *this) {
    return this->timeout_ms;
}

/**
 * @brief Sets the connection timeout in milliseconds.
 *
 * @param this Target connection; must not be NULL.
 * @param timeout_ms Timeout in milliseconds; 0 disables the timeout.
 *
 * @return Always returns 0.
 *
 * @note Write-only field accessor; socket options are applied by the network manager.
 */
static inline int connection_record_set_timeout_ms(struct connection_record *this,
                                                   uint32_t timeout_ms) {
    this->timeout_ms = timeout_ms;
    return 0;
}

/**
 * @brief 读取 connection_record 的 worker thread 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline pthread_t connection_record_get_worker_thread(struct connection_record *this) {
    return this->worker_thread;
}

/**
 * @brief 设置 connection_record 的 worker thread 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param thread 线程句柄。
 *
 * @return 固定返回 0。
 *
 * @note 只写字段，不执行业务校验；调用者负责同步和生命周期。
 */
static inline int connection_record_set_worker_thread(struct connection_record *this,
                                                      pthread_t thread) {
    this->worker_thread = thread;
    return 0;
}

/**
 * @brief 读取 connection_record 的 worker thread valid 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline bool connection_record_get_worker_thread_valid(struct connection_record *this) {
    return this->worker_thread_valid;
}

/**
 * @brief 设置 connection_record 的 worker thread valid 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param valid 输入参数 valid，有效范围由对象状态决定。
 *
 * @return 固定返回 0。
 *
 * @note 只写字段，不执行业务校验；调用者负责同步和生命周期。
 */
static inline int connection_record_set_worker_thread_valid(struct connection_record *this,
                                                            bool valid) {
    this->worker_thread_valid = valid;
    return 0;
}

/**
 * @brief 读取 connection_record 的 closing 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline bool connection_record_get_closing(struct connection_record *this) {
    return this->closing;
}

/**
 * @brief 设置 connection_record 的 closing 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param closing 对象是否正在关闭。
 *
 * @return 固定返回 0。
 *
 * @note 只写字段，不执行业务校验；调用者负责同步和生命周期。
 */
static inline int connection_record_set_closing(struct connection_record *this, bool closing) {
    this->closing = closing;
    return 0;
}

/**
 * @brief 读取 connection_record 的 active 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline bool connection_record_get_active(struct connection_record *this) {
    return this->active;
}

/**
 * @brief 设置 connection_record 的 active 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param active 是否存在活动任务。
 *
 * @return 固定返回 0。
 *
 * @note 只写字段，不执行业务校验；调用者负责同步和生命周期。
 */
static inline int connection_record_set_active(struct connection_record *this, bool active) {
    this->active = active;
    return 0;
}

/**
 * @brief 构造连接记录。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param owner 新的所有者对象。
 * @return 成功返回 0；失败返回 -1。
 *
 * @note 失败路径由构造函数回收已经获得的资源。
 */
static inline int connection_record_init(struct connection_record *this, struct network *owner) {
    memset(this, 0, sizeof(*this));
    (void)connection_record_set_owner(this, owner);
    (void)connection_record_set_worker_slot(this, NULL);
    (void)connection_record_set_socket(this, -1);
    return 0;
}

/**
 * @brief 析构连接记录并释放接收缓冲区。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 成功返回 0；失败返回 -1。
 *
 * @note 调用者必须满足对象已停止或空闲等前置条件。
 */
static inline int connection_record_release(struct connection_record *this) {
    struct network_write_block *block;
    if (this == NULL)
        return -1;
    block = connection_record_get_write_head(this);
    while (block != NULL) {
        struct network_write_block *next =
            network_write_block_get_next(block);
        (void)network_write_block_release(block);
        free(block);
        block = next;
    }
    (void)connection_record_set_write_head(this, NULL);
    (void)connection_record_set_write_tail(this, NULL);
    (void)connection_record_set_queued_bytes(this, 0U);
    free(connection_record_get_buffer(this));
    (void)connection_record_set_buffer(this, NULL);
    (void)connection_record_set_worker_slot(this, NULL);
    (void)connection_record_set_connection_slot(this, NULL);
    (void)connection_record_set_worker_thread_valid(this, false);
    (void)connection_record_set_active(this, false);
    (void)connection_record_set_closing(this, false);
    (void)connection_record_set_reactor_owned(this, false);
    (void)connection_record_set_reactor_attached(this, false);
    (void)connection_record_set_abort_requested(this, false);
    return 0;
}

#endif
