/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file listener_record.h
 * @brief Defines one TCP listener and the event template inherited by accepted connections.
 * @note The record owns its listening socket and borrows one persistent worker slot.
 */
#ifndef _LISTENER_RECORD_H_
#define _LISTENER_RECORD_H_

#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "../config/pkgtool_network_config.h"

struct network;
struct connection_record;
struct thread_slot;

struct listener_record {
    struct network *owner;
    struct listener_record *next;
    struct thread_slot *worker_slot;
    int socket_handle;
    size_t io_users;
    char name[CONFIG_PKGTOOL_NETWORK_NAME_CAPACITY];
    bool closing;
    void (*event_handler)(void *context, int event, struct connection_record *connection,
                          const void *data, size_t data_size, int system_error);
    void *event_context;
};

/**
 * @brief 读取 listener_record 的 owner 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline struct network *listener_record_get_owner(struct listener_record *this) {
    return this->owner;
}

/**
 * @brief 设置 listener_record 的 owner 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param owner 新的所有者对象。
 *
 * @return 固定返回 0。
 *
 * @note 只写字段，不执行业务校验；调用者负责同步和生命周期。
 */
static inline int listener_record_set_owner(struct listener_record *this, struct network *owner) {
    this->owner = owner;
    return 0;
}

/**
 * @brief 读取 listener_record 的 next 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline struct listener_record *listener_record_get_next(struct listener_record *this) {
    return this->next;
}

/**
 * @brief 设置 listener_record 的 next 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param next 链表下一个对象。
 *
 * @return 固定返回 0。
 *
 * @note 只写字段，不执行业务校验；调用者负责同步和生命周期。
 */
static inline int listener_record_set_next(struct listener_record *this,
                                           struct listener_record *next) {
    this->next = next;
    return 0;
}

/**
 * @brief 读取 listener_record 的 worker slot 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline struct thread_slot *listener_record_get_worker_slot(struct listener_record *this) {
    return this->worker_slot;
}

/**
 * @brief 设置 listener_record 的 worker slot 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param worker_slot 负责监听任务的线程槽指针；允许为空。
 *
 * @return 固定返回 0。
 *
 * @note 只写字段，不执行业务校验；调用者负责同步和生命周期。
 */
static inline int listener_record_set_worker_slot(struct listener_record *this,
                                                  struct thread_slot *worker_slot) {
    this->worker_slot = worker_slot;
    return 0;
}

/**
 * @brief 读取 listener_record 的 socket 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline int listener_record_get_socket(struct listener_record *this) {
    return this->socket_handle;
}

/**
 * @brief 设置 listener_record 的 socket 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param socket_handle socket 描述符；必须非负。
 *
 * @return 固定返回 0。
 *
 * @note 只写字段，不执行业务校验；调用者负责同步和生命周期。
 */
static inline int listener_record_set_socket(struct listener_record *this, int socket_handle) {
    this->socket_handle = socket_handle;
    return 0;
}

/**
 * @brief Reads the number of callers currently processing this listener.
 *
 * @param this Listener; must not be NULL.
 * @return User count.
 */
static inline size_t listener_record_get_io_users(
    const struct listener_record *this) {
    return this == NULL ? 0U : this->io_users;
}

/**
 * @brief Sets the listener callback-user count.
 *
 * @param this Listener; must not be NULL.
 * @param value User count.
 * @return 0 on success; -1 for invalid input.
 */
static inline int listener_record_set_io_users(
    struct listener_record *this, size_t value) {
    if (this == NULL)
        return -1;
    this->io_users = value;
    return 0;
}

/**
 * @brief 设置 listener_record 的 name 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param name 以 NUL 结尾的名称；允许为空。
 *
 * @return 固定返回 0。
 *
 * @note 只写字段，不执行业务校验；调用者负责同步和生命周期。
 */
static inline int listener_record_set_name(struct listener_record *this, const char *name) {
    size_t length;
    if (name == NULL) {
        this->name[0] = '\0';
        return 0;
    }
    length = strlen(name);
    if (length >= sizeof(this->name)) {
        length = sizeof(this->name) - 1U;
    }
    memcpy(this->name, name, length);
    this->name[length] = '\0';
    return 0;
}

/**
 * @brief 读取 listener_record 的 name 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline const char *listener_record_get_name(struct listener_record *this) {
    return this->name;
}

/**
 * @brief 读取 listener_record 的 closing 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline bool listener_record_get_closing(struct listener_record *this) {
    return this->closing;
}

/**
 * @brief 设置 listener_record 的 closing 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param closing 对象是否正在关闭。
 *
 * @return 固定返回 0。
 *
 * @note 只写字段，不执行业务校验；调用者负责同步和生命周期。
 */
static inline int listener_record_set_closing(struct listener_record *this, bool closing) {
    this->closing = closing;
    return 0;
}

/**
 * @brief 读取 accepted 连接的事件钩子模板。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回事件钩子函数。
 *
 * @note 该钩子会复制到每个 accepted connection_record。
 */
static inline void (*listener_record_get_event_handler(struct listener_record *this))(
    void *, int, struct connection_record *, const void *, size_t, int) {
    return this->event_handler;
}

/**
 * @brief 设置 accepted 连接的事件钩子模板。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param handler 事件钩子；允许为空。
 *
 * @return 固定返回 0。
 *
 * @note 监听器发布后不得并发修改。
 */
static inline int listener_record_set_event_handler(struct listener_record *this,
                                                    void (*handler)(void *, int,
                                                                    struct connection_record *,
                                                                    const void *, size_t, int)) {
    this->event_handler = handler;
    return 0;
}

/**
 * @brief 读取 accepted 连接的事件上下文模板。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回上下文指针。
 *
 * @note 只读访问。
 */
static inline void *listener_record_get_event_context(struct listener_record *this) {
    return this->event_context;
}

/**
 * @brief 设置 accepted 连接的事件上下文模板。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param context 上下文指针；允许为空。
 *
 * @return 固定返回 0。
 *
 * @note 监听器发布后不得并发修改。
 */
static inline int listener_record_set_event_context(struct listener_record *this, void *context) {
    this->event_context = context;
    return 0;
}

/**
 * @brief 构造监听记录。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param owner 新的所有者对象。
 * @return 成功返回 0；失败返回 -1。
 *
 * @note 失败路径由构造函数回收已经获得的资源。
 */
static inline int listener_record_init(struct listener_record *this, struct network *owner) {
    memset(this, 0, sizeof(*this));
    (void)listener_record_set_owner(this, owner);
    (void)listener_record_set_worker_slot(this, NULL);
    (void)listener_record_set_socket(this, -1);
    return 0;
}

/**
 * @brief 析构监听记录并关闭监听 socket。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 成功返回 0；失败返回 -1。
 *
 * @note 调用者必须满足对象已停止或空闲等前置条件。
 */
static inline int listener_record_release(struct listener_record *this) {
    int result = 0;

    if (listener_record_get_socket(this) >= 0) {
        if (close(listener_record_get_socket(this)) != 0) {
            result = -1;
        }
        (void)listener_record_set_socket(this, -1);
    }
    (void)listener_record_set_worker_slot(this, NULL);
    (void)listener_record_set_name(this, NULL);
    (void)listener_record_set_closing(this, false);
    (void)listener_record_set_io_users(this, 0U);
    return result;
}

#endif
