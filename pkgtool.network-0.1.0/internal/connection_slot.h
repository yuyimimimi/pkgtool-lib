/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file connection_slot.h
 * @brief Defines one bounded socket resource and its connection lifecycle state.
 * @note The slot owns the socket descriptor after successful pool registration.
 */
#ifndef _CONNECTION_SLOT_H_
#define _CONNECTION_SLOT_H_

#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "../config/pkgtool_network_config.h"

struct connection_pool;
struct thread_slot;

enum connection_state {
    CONNECTION_FREE = 0,
    CONNECTION_ACTIVE,
    CONNECTION_CLOSING,
    CONNECTION_CLOSED
};

enum connection_role { CONNECTION_SERVER = 0, CONNECTION_CLIENT, CONNECTION_UDP };

struct connection_slot {
    struct connection_pool *owner;
    struct connection_slot *next;
    char name[CONFIG_PKGTOOL_NETWORK_NAME_CAPACITY];
    int socket_handle;
    struct thread_slot *worker_slot;
    enum connection_role role;
    enum connection_state state;
    bool closing;
};

/**
 * @brief 读取 connection_slot 的 owner 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline struct connection_pool *connection_slot_get_owner(struct connection_slot *this) {
    return this->owner;
}

/**
 * @brief 设置 connection_slot 的 owner 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param owner 新的所有者对象。
 *
 * @return 固定返回 0。
 *
 * @note 只写字段，不执行业务校验；调用者负责同步和生命周期。
 */
static inline int connection_slot_set_owner(struct connection_slot *this,
                                            struct connection_pool *owner) {
    this->owner = owner;
    return 0;
}

/**
 * @brief 读取 connection_slot 的 next 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline struct connection_slot *connection_slot_get_next(struct connection_slot *this) {
    return this->next;
}

/**
 * @brief 设置 connection_slot 的 next 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param next 链表下一个对象。
 *
 * @return 固定返回 0。
 *
 * @note 只写字段，不执行业务校验；调用者负责同步和生命周期。
 */
static inline int connection_slot_set_next(struct connection_slot *this,
                                           struct connection_slot *next) {
    this->next = next;
    return 0;
}

/**
 * @brief 设置 connection_slot 的 name 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param name 以 NUL 结尾的名称；允许为空。
 *
 * @return 固定返回 0。
 *
 * @note 只写字段，不执行业务校验；调用者负责同步和生命周期。
 */
static inline int connection_slot_set_name(struct connection_slot *this, const char *name) {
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
 * @brief 读取 connection_slot 的 name 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline const char *connection_slot_get_name(struct connection_slot *this) {
    return this->name;
}

/**
 * @brief 读取 connection_slot 的 socket 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline int connection_slot_get_socket(struct connection_slot *this) {
    return this->socket_handle;
}

/**
 * @brief 设置 connection_slot 的 socket 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param socket_handle socket 描述符；必须非负。
 *
 * @return 固定返回 0。
 *
 * @note 只写字段，不执行业务校验；调用者负责同步和生命周期。
 */
static inline int connection_slot_set_socket(struct connection_slot *this, int socket_handle) {
    this->socket_handle = socket_handle;
    return 0;
}

/**
 * @brief 读取 connection_slot 的 worker slot 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline struct thread_slot *connection_slot_get_worker_slot(struct connection_slot *this) {
    return this->worker_slot;
}

/**
 * @brief 设置 connection_slot 的 worker slot 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param worker_slot 负责该连接的线程槽指针；允许为空。
 *
 * @return 固定返回 0。
 *
 * @note 只写字段，不执行业务校验；调用者负责同步和生命周期。
 */
static inline int connection_slot_set_worker_slot(struct connection_slot *this,
                                                  struct thread_slot *worker_slot) {
    this->worker_slot = worker_slot;
    return 0;
}

/**
 * @brief 读取 connection_slot 的 role 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline enum connection_role connection_slot_get_role(struct connection_slot *this) {
    return this->role;
}

/**
 * @brief 设置 connection_slot 的 role 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param role 连接角色。
 *
 * @return 固定返回 0。
 *
 * @note 只写字段，不执行业务校验；调用者负责同步和生命周期。
 */
static inline int connection_slot_set_role(struct connection_slot *this,
                                           enum connection_role role) {
    this->role = role;
    return 0;
}

/**
 * @brief 读取 connection_slot 的 state 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline enum connection_state connection_slot_get_state(struct connection_slot *this) {
    return this->state;
}

/**
 * @brief 设置 connection_slot 的 state 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param state 新的状态值。
 *
 * @return 固定返回 0。
 *
 * @note 只写字段，不执行业务校验；调用者负责同步和生命周期。
 */
static inline int connection_slot_set_state(struct connection_slot *this,
                                            enum connection_state state) {
    this->state = state;
    return 0;
}

/**
 * @brief 读取 connection_slot 的 closing 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline bool connection_slot_get_closing(struct connection_slot *this) {
    return this->closing;
}

/**
 * @brief 设置 connection_slot 的 closing 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param closing 对象是否正在关闭。
 *
 * @return 固定返回 0。
 *
 * @note 只写字段，不执行业务校验；调用者负责同步和生命周期。
 */
static inline int connection_slot_set_closing(struct connection_slot *this, bool closing) {
    this->closing = closing;
    return 0;
}

/**
 * @brief 构造可复用连接槽。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param owner 新的所有者对象。
 * @return 成功返回 0；失败返回 -1。
 *
 * @note 失败路径由构造函数回收已经获得的资源。
 */
static inline int connection_slot_init(struct connection_slot *this,
                                       struct connection_pool *owner) {
    memset(this, 0, sizeof(*this));
    (void)connection_slot_set_owner(this, owner);
    (void)connection_slot_set_worker_slot(this, NULL);
    (void)connection_slot_set_socket(this, -1);
    (void)connection_slot_set_state(this, CONNECTION_FREE);
    return 0;
}

/**
 * @brief 析构连接槽并关闭 socket。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 成功返回 0；失败返回 -1。
 *
 * @note 调用者必须满足对象已停止或空闲等前置条件。
 */
static inline int connection_slot_release(struct connection_slot *this) {
    int result = 0;

    if (connection_slot_get_socket(this) >= 0) {
        if (close(connection_slot_get_socket(this)) != 0) {
            result = -1;
        }
        (void)connection_slot_set_socket(this, -1);
    }
    (void)connection_slot_set_worker_slot(this, NULL);
    (void)connection_slot_set_name(this, NULL);
    (void)connection_slot_set_closing(this, false);
    (void)connection_slot_set_state(this, CONNECTION_FREE);
    return result;
}

#endif
