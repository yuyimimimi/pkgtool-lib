/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file connection_pool.h
 * @brief Defines the bounded pool that owns socket slots and enforces close-once release.
 * @note The pool does not interpret protocols or dispatch user callbacks.
 */
#ifndef _CONNECTION_POOL_H_
#define _CONNECTION_POOL_H_

#include <pthread.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <unistd.h>

#include "connection_slot.h"
#include "thread_pool.h"

struct connection_pool {
    pthread_mutex_t mutex;
    struct thread_pool *worker_pool;
    struct connection_slot *head;
    size_t capacity;
    size_t connection_count;
    bool running;
};

/**
 * @brief 读取 connection_pool 的 mutex 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline pthread_mutex_t *connection_pool_get_mutex(struct connection_pool *this) {
    return &this->mutex;
}

/**
 * @brief 读取 connection_pool 的 worker pool 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline struct thread_pool *connection_pool_get_worker_pool(struct connection_pool *this) {
    return this->worker_pool;
}

/**
 * @brief 设置 connection_pool 的 worker pool 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param worker_pool 借用的线程池。
 *
 * @return 固定返回 0。
 *
 * @note 只写字段，不执行业务校验；调用者负责同步和生命周期。
 */
static inline int connection_pool_set_worker_pool(struct connection_pool *this,
                                                  struct thread_pool *worker_pool) {
    this->worker_pool = worker_pool;
    return 0;
}

/**
 * @brief 读取 connection_pool 的 head 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline struct connection_slot *connection_pool_get_head(struct connection_pool *this) {
    return this->head;
}

/**
 * @brief 设置 connection_pool 的 head 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param head 链表头指针。
 *
 * @return 固定返回 0。
 *
 * @note 只写字段，不执行业务校验；调用者负责同步和生命周期。
 */
static inline int connection_pool_set_head(struct connection_pool *this,
                                           struct connection_slot *head) {
    this->head = head;
    return 0;
}

/**
 * @brief 读取 connection_pool 的 capacity 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline size_t connection_pool_get_capacity(struct connection_pool *this) {
    return this->capacity;
}

/**
 * @brief 设置 connection_pool 的 capacity 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param capacity 容量值。
 *
 * @return 固定返回 0。
 *
 * @note 只写字段，不执行业务校验；调用者负责同步和生命周期。
 */
static inline int connection_pool_set_capacity(struct connection_pool *this, size_t capacity) {
    this->capacity = capacity;
    return 0;
}

/**
 * @brief 读取 connection_pool 的 count 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline size_t connection_pool_get_count(struct connection_pool *this) {
    return this->connection_count;
}

/**
 * @brief 设置 connection_pool 的 count 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param count 数量值。
 *
 * @return 固定返回 0。
 *
 * @note 只写字段，不执行业务校验；调用者负责同步和生命周期。
 */
static inline int connection_pool_set_count(struct connection_pool *this, size_t count) {
    this->connection_count = count;
    return 0;
}

/**
 * @brief 读取 connection_pool 的 running 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline bool connection_pool_get_running(struct connection_pool *this) {
    return this->running;
}

/**
 * @brief 设置 connection_pool 的 running 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param running 对象是否运行。
 *
 * @return 固定返回 0。
 *
 * @note 只写字段，不执行业务校验；调用者负责同步和生命周期。
 */
static inline int connection_pool_set_running(struct connection_pool *this, bool running) {
    this->running = running;
    return 0;
}

/**
 * @brief 构造连接池并绑定线程池。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param worker_pool 借用的线程池。
 * @param capacity 容量值。
 *
 * @return 成功返回 0；失败返回 -1。
 *
 * @note worker_pool为空或capacity为0时返回-1；pthread mutex初始化失败返回-1。
 */
static inline int connection_pool_init(struct connection_pool *this,
                                       struct thread_pool *worker_pool, size_t capacity) {
    if (this == NULL || worker_pool == NULL || capacity == 0U) {
        return -1;
    }
    memset(this, 0, sizeof(*this));
    if (pthread_mutex_init(connection_pool_get_mutex(this), NULL) != 0) {
        return -1;
    }
    (void)connection_pool_set_worker_pool(this, worker_pool);
    (void)connection_pool_set_capacity(this, capacity);
    (void)connection_pool_set_running(this, true);
    return 0;
}

/**
 * @brief 在持有连接池锁时确认连接槽属于当前池。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param slot 待确认的连接槽指针；允许为空。
 *
 * @return 成功返回 0；失败返回 -1。
 *
 * @note 调用者必须已经持有对应锁；未找到时返回 NULL。
 */
static inline struct connection_slot *
connection_pool_find_slot_locked(struct connection_pool *this, struct connection_slot *slot) {
    struct connection_slot *current;

    if (this == NULL || slot == NULL) {
        return NULL;
    }
    for (current = connection_pool_get_head(this); current != NULL;
         current = connection_slot_get_next(current)) {
        if (current == slot && connection_slot_get_state(current) != CONNECTION_FREE) {
            return current;
        }
    }
    return NULL;
}

/**
 * @brief 判断 socket 是否已由连接池持有。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param socket_handle socket 描述符；必须非负。
 *
 * @return 返回布尔判断结果。
 *
 * @note 失败时不保证外部副作用已回滚，调用者必须检查返回值和对象状态。
 */
static inline bool connection_pool_socket_in_use(struct connection_pool *this, int socket_handle) {
    struct connection_slot *slot;

    for (slot = connection_pool_get_head(this); slot != NULL;
         slot = connection_slot_get_next(slot)) {
        if (connection_slot_get_state(slot) != CONNECTION_FREE &&
            connection_slot_get_socket(slot) == socket_handle) {
            return true;
        }
    }
    return false;
}

/**
 * @brief 判断线程槽是否已借给连接。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param worker_slot 借用的线程槽指针。
 *
 * @return 返回布尔判断结果。
 *
 * @note 失败时不保证外部副作用已回滚，调用者必须检查返回值和对象状态。
 */
static inline bool connection_pool_worker_in_use(struct connection_pool *this,
                                                 struct thread_slot *worker_slot) {
    struct connection_slot *slot;

    if (worker_slot == NULL) {
        return false;
    }
    for (slot = connection_pool_get_head(this); slot != NULL;
         slot = connection_slot_get_next(slot)) {
        if (connection_slot_get_state(slot) != CONNECTION_FREE &&
            connection_slot_get_worker_slot(slot) == worker_slot) {
            return true;
        }
    }
    return false;
}

/**
 * @brief 登记 connected socket 并转移所有权。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param name 以 NUL 结尾的名称；允许为空。
 * @param socket_handle socket 描述符；必须非负。
 * @param role 连接角色。
 * @param worker_slot 借用的线程槽指针。
 * @return 成功返回连接槽原始指针；失败返回 NULL。
 *
 * @note 池满、socket重复、worker槽重复或角色非法时返回 NULL；
 *       失败不转移 socket 所有权。
 */
static inline struct connection_slot *connection_pool_register(struct connection_pool *this,
                                                               const char *name, int socket_handle,
                                                               enum connection_role role,
                                                               struct thread_slot *worker_slot) {
    struct connection_slot *slot;
    struct connection_slot *tail = NULL;

    if (this == NULL || socket_handle < 0 ||
        (role != CONNECTION_SERVER && role != CONNECTION_CLIENT && role != CONNECTION_UDP)) {
        return NULL;
    }
    pthread_mutex_lock(connection_pool_get_mutex(this));
    if (!connection_pool_get_running(this) ||
        connection_pool_get_count(this) >= connection_pool_get_capacity(this) ||
        connection_pool_socket_in_use(this, socket_handle) ||
        connection_pool_worker_in_use(this, worker_slot)) {
        pthread_mutex_unlock(connection_pool_get_mutex(this));
        return NULL;
    }
    for (slot = connection_pool_get_head(this); slot != NULL;
         slot = connection_slot_get_next(slot)) {
        if (connection_slot_get_state(slot) == CONNECTION_FREE) {
            break;
        }
        tail = slot;
    }
    if (slot == NULL) {
        slot = calloc(1U, sizeof(*slot));
        if (slot == NULL) {
            pthread_mutex_unlock(connection_pool_get_mutex(this));
            return NULL;
        }
        if (connection_slot_init(slot, this) != 0) {
            free(slot);
            pthread_mutex_unlock(connection_pool_get_mutex(this));
            return NULL;
        }
        if (tail == NULL) {
            (void)connection_pool_set_head(this, slot);
        } else {
            (void)connection_slot_set_next(tail, slot);
        }
    }
    (void)connection_slot_set_name(slot, name);
    (void)connection_slot_set_socket(slot, socket_handle);
    (void)connection_slot_set_role(slot, role);
    (void)connection_slot_set_worker_slot(slot, worker_slot);
    (void)connection_slot_set_closing(slot, false);
    (void)connection_slot_set_state(slot, CONNECTION_ACTIVE);
    (void)connection_pool_set_count(this, connection_pool_get_count(this) + 1U);
    pthread_mutex_unlock(connection_pool_get_mutex(this));
    return slot;
}

/**
 * @brief 向连接工作线程发布停止请求。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param slot 目标连接槽；不得为空。
 *
 * @return 成功返回 0；失败返回 -1。
 *
 * @note slot不属于当前池、连接已关闭或正在关闭时返回-1。
 */
static inline int connection_pool_request_stop(struct connection_pool *this,
                                               struct connection_slot *slot) {
    struct thread_slot *worker_slot;

    if (this == NULL || slot == NULL) {
        return -1;
    }
    pthread_mutex_lock(connection_pool_get_mutex(this));
    slot = connection_pool_find_slot_locked(this, slot);
    if (slot == NULL || connection_slot_get_closing(slot)) {
        pthread_mutex_unlock(connection_pool_get_mutex(this));
        return -1;
    }
    worker_slot = connection_slot_get_worker_slot(slot);
    (void)connection_slot_set_state(slot, CONNECTION_CLOSING);
    pthread_mutex_unlock(connection_pool_get_mutex(this));
    return thread_pool_request_stop(connection_pool_get_worker_pool(this), worker_slot);
}

/**
 * @brief 等待连接工作线程结束。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param slot 目标连接槽；不得为空。
 *
 * @return 成功返回 0；失败返回 -1。
 *
 * @note slot不属于当前池时返回-1。
 */
static inline int connection_pool_wait(struct connection_pool *this, struct connection_slot *slot) {
    struct thread_slot *worker_slot;

    if (this == NULL || slot == NULL) {
        return -1;
    }
    pthread_mutex_lock(connection_pool_get_mutex(this));
    slot = connection_pool_find_slot_locked(this, slot);
    if (slot == NULL) {
        pthread_mutex_unlock(connection_pool_get_mutex(this));
        return -1;
    }
    worker_slot = connection_slot_get_worker_slot(slot);
    pthread_mutex_unlock(connection_pool_get_mutex(this));
    return thread_pool_wait(connection_pool_get_worker_pool(this), worker_slot);
}

/**
 * @brief 关闭连接并归还线程槽。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param slot 目标连接槽；不得为空。
 *
 * @return 0 表示完整关闭；-1 表示 worker 未停止且连接槽保留；
 *         -2 表示连接槽已回收但 socket close 系统调用失败。
 *
 * @note -1 路径恢复 closing 状态供重试；-2 路径已经完成资源回收。
 */
static inline int connection_pool_close(struct connection_pool *this,
                                        struct connection_slot *slot) {
    struct thread_slot *worker_slot;
    int socket_handle;
    int result = 0;

    if (this == NULL || slot == NULL) {
        return -1;
    }
    pthread_mutex_lock(connection_pool_get_mutex(this));
    slot = connection_pool_find_slot_locked(this, slot);
    if (slot == NULL || connection_slot_get_closing(slot)) {
        pthread_mutex_unlock(connection_pool_get_mutex(this));
        return -1;
    }
    (void)connection_slot_set_closing(slot, true);
    (void)connection_slot_set_state(slot, CONNECTION_CLOSING);
    worker_slot = connection_slot_get_worker_slot(slot);
    socket_handle = connection_slot_get_socket(slot);
    pthread_mutex_unlock(connection_pool_get_mutex(this));

    (void)shutdown(socket_handle, SHUT_RDWR);
    if (worker_slot != NULL &&
        (thread_pool_request_stop(connection_pool_get_worker_pool(this), worker_slot) != 0 ||
         thread_pool_wait(connection_pool_get_worker_pool(this), worker_slot) != 0 ||
         thread_pool_recycle(connection_pool_get_worker_pool(this), worker_slot) != 0)) {
        pthread_mutex_lock(connection_pool_get_mutex(this));
        slot = connection_pool_find_slot_locked(this, slot);
        if (slot != NULL) {
            (void)connection_slot_set_closing(slot, false);
            (void)connection_slot_set_state(slot, CONNECTION_ACTIVE);
        }
        pthread_mutex_unlock(connection_pool_get_mutex(this));
        return -1;
    }

    pthread_mutex_lock(connection_pool_get_mutex(this));
    if (connection_slot_release(slot) != 0) {
        result = -2;
    }
    if (connection_pool_get_count(this) > 0U) {
        (void)connection_pool_set_count(this, connection_pool_get_count(this) - 1U);
    }
    pthread_mutex_unlock(connection_pool_get_mutex(this));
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
static inline size_t connection_pool_count(struct connection_pool *this) {
    return this == NULL ? 0U : connection_pool_get_count(this);
}

/**
 * @brief 释放空闲连接池和连接槽。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 成功返回 0；失败返回 -1。
 *
 * @note 仍有活动连接或池已停止时返回-1；成功释放全部已分配槽位。
 */
static inline int connection_pool_release(struct connection_pool *this) {
    struct connection_slot *slot;

    if (this == NULL) {
        return -1;
    }
    pthread_mutex_lock(connection_pool_get_mutex(this));
    if (!connection_pool_get_running(this) || connection_pool_get_count(this) != 0U) {
        pthread_mutex_unlock(connection_pool_get_mutex(this));
        return -1;
    }
    (void)connection_pool_set_running(this, false);
    slot = connection_pool_get_head(this);
    (void)connection_pool_set_head(this, NULL);
    (void)connection_pool_set_capacity(this, 0U);
    pthread_mutex_unlock(connection_pool_get_mutex(this));
    while (slot != NULL) {
        struct connection_slot *next = connection_slot_get_next(slot);
        (void)connection_slot_release(slot);
        free(slot);
        slot = next;
    }
    if (pthread_mutex_destroy(connection_pool_get_mutex(this)) != 0) {
        return -1;
    }
    return 0;
}

#endif
