/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file thread_pool.h
 * @brief Defines the bounded pool of persistent worker slots and task lifecycle operations.
 * @note Worker threads run callbacks without holding the thread-pool mutex.
 */
#ifndef _THREAD_POOL_H_
#define _THREAD_POOL_H_

#include <errno.h>
#include <pthread.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <time.h>

#include "../config/pkgtool_network_config.h"
#include "thread_slot.h"

enum thread_pool_state { THREAD_POOL_STOPPED = 0, THREAD_POOL_RUNNING, THREAD_POOL_STOPPING };

struct thread_pool {
    pthread_mutex_t mutex;
    struct thread_slot *head;
    size_t slot_count;
    size_t leased_count;
    enum thread_pool_state state;
};

/**
 * @brief 读取 thread_pool 的 mutex 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline pthread_mutex_t *thread_pool_get_mutex(struct thread_pool *this) {
    return &this->mutex;
}

/**
 * @brief 读取 thread_pool 的 head 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline struct thread_slot *thread_pool_get_head(struct thread_pool *this) {
    return this->head;
}

/**
 * @brief 设置 thread_pool 的 head 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param head 链表头指针。
 *
 * @return 固定返回 0。
 *
 * @note 只写字段，不执行业务校验；调用者负责同步和生命周期。
 */
static inline int thread_pool_set_head(struct thread_pool *this, struct thread_slot *head) {
    this->head = head;
    return 0;
}

/**
 * @brief 读取 thread_pool 的 slot count 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline size_t thread_pool_get_slot_count(struct thread_pool *this) {
    return this->slot_count;
}

/**
 * @brief 设置 thread_pool 的 slot count 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param count 数量值。
 *
 * @return 固定返回 0。
 *
 * @note 只写字段，不执行业务校验；调用者负责同步和生命周期。
 */
static inline int thread_pool_set_slot_count(struct thread_pool *this, size_t count) {
    this->slot_count = count;
    return 0;
}

/**
 * @brief 读取 thread_pool 的 leased count 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline size_t thread_pool_get_leased_count(struct thread_pool *this) {
    return this->leased_count;
}

/**
 * @brief 设置 thread_pool 的 leased count 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param count 数量值。
 *
 * @return 固定返回 0。
 *
 * @note 只写字段，不执行业务校验；调用者负责同步和生命周期。
 */
static inline int thread_pool_set_leased_count(struct thread_pool *this, size_t count) {
    this->leased_count = count;
    return 0;
}

/**
 * @brief 读取 thread_pool 的 state 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline enum thread_pool_state thread_pool_get_state(struct thread_pool *this) {
    return this->state;
}

/**
 * @brief 设置 thread_pool 的 state 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param state 新的状态值。
 *
 * @return 固定返回 0。
 *
 * @note 只写字段，不执行业务校验；调用者负责同步和生命周期。
 */
static inline int thread_pool_set_state(struct thread_pool *this, enum thread_pool_state state) {
    this->state = state;
    return 0;
}

/**
 * @brief 在持有线程池互斥锁时确认槽位属于当前线程池。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param slot 待确认的线程槽指针；允许为空。
 *
 * @return 成功返回 0；失败返回 -1。
 *
 * @note 调用者必须已经持有对应锁；未找到时返回 NULL。
 */
static inline struct thread_slot *thread_pool_find_slot_locked(struct thread_pool *this,
                                                               struct thread_slot *slot) {
    struct thread_slot *current;

    if (this == NULL || slot == NULL) {
        return NULL;
    }
    for (current = thread_pool_get_head(this); current != NULL;
         current = thread_slot_get_next(current)) {
        if (current == slot) {
            return current;
        }
    }
    return NULL;
}

/**
 * @brief 线程入口，运行一个线程槽的工作循环。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 线程退出时返回 NULL。
 *
 * @note 这是 pthread/task ABI 边界，this 必须指向对应记录对象。
 */
static inline void *thread_pool_worker_entry(void *this) {
    struct thread_slot *slot = this;
    struct thread_pool *pool = thread_slot_get_owner(slot);

    pthread_mutex_lock(thread_pool_get_mutex(pool));
    for (;;) {
        while (!thread_slot_get_task_pending(slot) && !thread_slot_get_retire_requested(slot) &&
               thread_pool_get_state(pool) == THREAD_POOL_RUNNING) {
            pthread_cond_wait(thread_slot_get_changed(slot), thread_pool_get_mutex(pool));
        }
        if (thread_slot_get_retire_requested(slot) ||
            thread_pool_get_state(pool) != THREAD_POOL_RUNNING) {
            break;
        }
        (void)thread_slot_set_task_pending(slot, false);
        (void)thread_slot_set_task_active(slot, true);
        (void)thread_slot_set_state(slot, THREAD_SLOT_RUNNING);
        if (thread_slot_get_stop_requested(slot)) {
            (void)thread_slot_set_task_active(slot, false);
            (void)thread_slot_set_state(slot, THREAD_SLOT_FINISHED);
            pthread_cond_broadcast(thread_slot_get_changed(slot));
            continue;
        }
        {
            void (*task)(void *) = thread_slot_get_task(slot);
            void *context = thread_slot_get_context(slot);
            pthread_mutex_unlock(thread_pool_get_mutex(pool));
            if (task != NULL) {
                task(context);
            }
            pthread_mutex_lock(thread_pool_get_mutex(pool));
        }
        (void)thread_slot_set_task_active(slot, false);
        (void)thread_slot_set_state(slot, THREAD_SLOT_FINISHED);
        pthread_cond_broadcast(thread_slot_get_changed(slot));
    }
    pthread_mutex_unlock(thread_pool_get_mutex(pool));
    return NULL;
}

/**
 * @brief 等待并回收线程池中的全部槽位。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 全部 worker 已 join 且条件变量和槽位已释放时返回 0；否则返回 -1。
 *
 * @note 任一 join 或条件变量销毁失败时立即停止释放，保留剩余槽位和锁供安全诊断。
 */
static inline int thread_pool_destroy_slots(struct thread_pool *this) {
    struct thread_slot *slot;

    if (this == NULL) {
        return -1;
    }
    for (slot = thread_pool_get_head(this); slot != NULL; slot = thread_slot_get_next(slot)) {
        if (!thread_slot_get_thread_started(slot)) {
            continue;
        }
        if (pthread_equal(thread_slot_get_thread(slot), pthread_self()) ||
            pthread_join(thread_slot_get_thread(slot), NULL) != 0) {
            return -1;
        }
        (void)thread_slot_set_thread_started(slot, false);
    }
    for (slot = thread_pool_get_head(this); slot != NULL; slot = thread_slot_get_next(slot)) {
        if (pthread_cond_destroy(thread_slot_get_changed(slot)) != 0) {
            return -1;
        }
    }
    slot = thread_pool_get_head(this);
    while (slot != NULL) {
        struct thread_slot *next = thread_slot_get_next(slot);
        free(slot);
        slot = next;
    }
    (void)thread_pool_set_head(this, NULL);
    (void)thread_pool_set_slot_count(this, 0U);
    return 0;
}

/**
 * @brief 构造固定线程数量的常驻线程池。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param worker_count 常驻线程数量；必须大于0。
 *
 * @return 成功返回 0；失败返回 -1。
 *
 * @note slot_count为0返回-1；任一内存、条件变量或pthread创建失败都会回收已经创建的资源并返回-1。
 */
static inline int thread_pool_init(struct thread_pool *this, size_t worker_count) {
    size_t index;
    struct thread_slot *tail = NULL;

    if (this == NULL || worker_count == 0U) {
        return -1;
    }
    memset(this, 0, sizeof(*this));
    if (pthread_mutex_init(thread_pool_get_mutex(this), NULL) != 0) {
        return -1;
    }
    (void)thread_pool_set_state(this, THREAD_POOL_RUNNING);
    for (index = 0U; index < worker_count; index += 1U) {
        struct thread_slot *slot = calloc(1U, sizeof(*slot));
        if (slot == NULL || thread_slot_init(slot, this) != 0) {
            free(slot);
            goto fail;
        }
        if (tail == NULL) {
            (void)thread_pool_set_head(this, slot);
        } else {
            (void)thread_slot_set_next(tail, slot);
        }
        tail = slot;
        (void)thread_pool_set_slot_count(this, thread_pool_get_slot_count(this) + 1U);
    }
    for (struct thread_slot *slot = thread_pool_get_head(this); slot != NULL;
         slot = thread_slot_get_next(slot)) {
        if (pthread_create(thread_slot_get_thread_address(slot), NULL, thread_pool_worker_entry,
                           slot) != 0) {
            goto fail;
        }
        (void)thread_slot_set_thread_started(slot, true);
        if (thread_slot_capture_affinity(slot) != 0) {
            goto fail;
        }
    }
    return 0;

fail:
    pthread_mutex_lock(thread_pool_get_mutex(this));
    (void)thread_pool_set_state(this, THREAD_POOL_STOPPING);
    for (struct thread_slot *slot = thread_pool_get_head(this); slot != NULL;
         slot = thread_slot_get_next(slot)) {
        (void)thread_slot_set_retire_requested(slot, true);
        pthread_cond_broadcast(thread_slot_get_changed(slot));
    }
    pthread_mutex_unlock(thread_pool_get_mutex(this));
    if (thread_pool_destroy_slots(this) != 0) {
        return -1;
    }
    if (pthread_mutex_destroy(thread_pool_get_mutex(this)) != 0) {
        return -1;
    }
    memset(this, 0, sizeof(*this));
    return -1;
}

/**
 * @brief 停止并释放线程池及全部线程槽。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 成功返回 0；失败返回 -1。
 *
 * @note 存在已租借slot时拒绝释放；成功路径等待线程退出并销毁全部slot和同步原语。
 */
static inline int thread_pool_release(struct thread_pool *this) {
    struct thread_slot *slot;

    if (this == NULL) {
        return -1;
    }
    pthread_mutex_lock(thread_pool_get_mutex(this));
    if (thread_pool_get_state(this) != THREAD_POOL_RUNNING ||
        thread_pool_get_leased_count(this) != 0U) {
        pthread_mutex_unlock(thread_pool_get_mutex(this));
        return -1;
    }
    (void)thread_pool_set_state(this, THREAD_POOL_STOPPING);
    for (slot = thread_pool_get_head(this); slot != NULL; slot = thread_slot_get_next(slot)) {
        (void)thread_slot_set_retire_requested(slot, true);
        pthread_cond_broadcast(thread_slot_get_changed(slot));
    }
    pthread_mutex_unlock(thread_pool_get_mutex(this));

    if (thread_pool_destroy_slots(this) != 0) {
        return -1;
    }
    (void)thread_pool_set_state(this, THREAD_POOL_STOPPED);
    if (pthread_mutex_destroy(thread_pool_get_mutex(this)) != 0) {
        return -1;
    }
    return 0;
}

/**
 * @brief 返回线程池配置的线程数量。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回当前数量。
 *
 * @note 失败时不保证外部副作用已回滚，调用者必须检查返回值和对象状态。
 */
static inline size_t thread_pool_worker_count(struct thread_pool *this) {
    return this == NULL ? 0U : thread_pool_get_slot_count(this);
}

/**
 * @brief 从池中租借一个空闲线程槽并直接返回原始指针。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @return 成功返回线程槽指针；没有空闲槽或池未运行时返回 NULL。
 *
 * @note 与 malloc 相同，失败不分配资源；调用者负责稍后 recycle。
 */
static inline struct thread_slot *thread_pool_acquire(struct thread_pool *this) {
    struct thread_slot *slot;

    if (this == NULL) {
        return NULL;
    }
    pthread_mutex_lock(thread_pool_get_mutex(this));
    if (thread_pool_get_state(this) != THREAD_POOL_RUNNING) {
        pthread_mutex_unlock(thread_pool_get_mutex(this));
        return NULL;
    }
    for (slot = thread_pool_get_head(this); slot != NULL; slot = thread_slot_get_next(slot)) {
        if (thread_slot_get_state(slot) != THREAD_SLOT_FREE) {
            continue;
        }
        (void)thread_slot_clear(slot);
        (void)thread_slot_set_state(slot, THREAD_SLOT_READY);
        (void)thread_pool_set_leased_count(this, thread_pool_get_leased_count(this) + 1U);
        pthread_mutex_unlock(thread_pool_get_mutex(this));
        return slot;
    }
    pthread_mutex_unlock(thread_pool_get_mutex(this));
    return NULL;
}

/**
 * @brief 为已租借线程槽设置任务信息。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param slot 已租借的线程槽；不得为空。
 * @param name 以 NUL 结尾的名称；允许为空。
 * @param task 任务函数；不得为空。
 * @param context 回调上下文；允许为空。
 *
 * @return 成功返回 0；失败返回 -1。
 *
 * @note slot不属于当前池、不是READY、task为空时返回-1。
 */
static inline int thread_pool_describe(struct thread_pool *this, struct thread_slot *slot,
                                       const char *name, void (*task)(void *context),
                                       void *context) {
    if (this == NULL || slot == NULL || task == NULL) {
        return -1;
    }
    pthread_mutex_lock(thread_pool_get_mutex(this));
    slot = thread_pool_find_slot_locked(this, slot);
    if (slot == NULL || thread_slot_get_state(slot) != THREAD_SLOT_READY) {
        pthread_mutex_unlock(thread_pool_get_mutex(this));
        return -1;
    }
    (void)thread_slot_set_name(slot, name);
    (void)thread_slot_set_task(slot, task);
    (void)thread_slot_set_context(slot, context);
    pthread_mutex_unlock(thread_pool_get_mutex(this));
    return 0;
}

/**
 * @brief 启动线程槽中的任务。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param slot 已描述的线程槽；不得为空。
 *
 * @return 成功返回 0；失败返回 -1。
 *
 * @note slot不属于当前池、非READY、task为空、线程未启动或池已停止时返回-1。
 */
static inline int thread_pool_run(struct thread_pool *this, struct thread_slot *slot) {
    if (this == NULL || slot == NULL) {
        return -1;
    }
    pthread_mutex_lock(thread_pool_get_mutex(this));
    slot = thread_pool_find_slot_locked(this, slot);
    if (slot == NULL || thread_slot_get_state(slot) != THREAD_SLOT_READY ||
        thread_slot_get_task(slot) == NULL || !thread_slot_get_thread_started(slot) ||
        thread_pool_get_state(this) != THREAD_POOL_RUNNING) {
        pthread_mutex_unlock(thread_pool_get_mutex(this));
        return -1;
    }
    (void)thread_slot_set_task_pending(slot, true);
    (void)thread_slot_set_task_active(slot, true);
    (void)thread_slot_set_state(slot, THREAD_SLOT_RUNNING);
    pthread_cond_broadcast(thread_slot_get_changed(slot));
    pthread_mutex_unlock(thread_pool_get_mutex(this));
    return 0;
}

/**
 * @brief 等待线程槽中的任务结束。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param slot 待等待的线程槽；不得为空。
 *
 * @return 成功返回 0；失败返回 -1。
 *
 * @note
 * slot不属于当前池时返回-1。
 */
static inline int thread_pool_wait(struct thread_pool *this, struct thread_slot *slot) {
    if (this == NULL || slot == NULL) {
        return -1;
    }
    pthread_mutex_lock(thread_pool_get_mutex(this));
    slot = thread_pool_find_slot_locked(this, slot);
    if (slot == NULL) {
        pthread_mutex_unlock(thread_pool_get_mutex(this));
        return -1;
    }
    while (thread_slot_get_task_active(slot)) {
        pthread_cond_wait(thread_slot_get_changed(slot), thread_pool_get_mutex(this));
    }
    pthread_mutex_unlock(thread_pool_get_mutex(this));
    return 0;
}

/**
 * @brief 向线程槽发布协作停止请求。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param slot 请求停止的线程槽；不得为空。
 *
 * @return 成功返回 0；失败返回 -1。
 *
 * @note slot不属于当前池或为FREE时返回-1；FINISHED状态直接成功。
 */
static inline int thread_pool_request_stop(struct thread_pool *this, struct thread_slot *slot) {
    enum thread_slot_state state;

    if (this == NULL || slot == NULL) {
        return -1;
    }
    pthread_mutex_lock(thread_pool_get_mutex(this));
    slot = thread_pool_find_slot_locked(this, slot);
    if (slot == NULL) {
        pthread_mutex_unlock(thread_pool_get_mutex(this));
        return -1;
    }
    state = thread_slot_get_state(slot);
    if (state == THREAD_SLOT_FREE) {
        pthread_mutex_unlock(thread_pool_get_mutex(this));
        return -1;
    }
    if (state == THREAD_SLOT_READY) {
        (void)thread_slot_set_task_pending(slot, false);
        (void)thread_slot_set_task_active(slot, false);
        (void)thread_slot_set_state(slot, THREAD_SLOT_FINISHED);
        pthread_cond_broadcast(thread_slot_get_changed(slot));
    } else if (state != THREAD_SLOT_FINISHED) {
        (void)thread_slot_set_stop_requested(slot, true);
        (void)thread_slot_set_state(slot, THREAD_SLOT_STOP_REQUESTED);
        pthread_cond_broadcast(thread_slot_get_changed(slot));
    }
    pthread_mutex_unlock(thread_pool_get_mutex(this));
    return 0;
}

/**
 * @brief Binds one leased worker slot to a CPU core.
 *
 * @param this Target thread pool; must not be NULL.
 * @param slot Leased worker slot; must not be NULL.
 * @param cpu Zero-based CPU index.
 *
 * @return Returns 0 on success; -1 for invalid slot or affinity failure.
 *
 * @note The pool mutex prevents the slot from being recycled during the OS call.
 */
static inline int thread_pool_bind_cpu(struct thread_pool *this, struct thread_slot *slot,
                                       size_t cpu) {
    int result;

    if (this == NULL || slot == NULL) {
        errno = EINVAL;
        return -1;
    }
    pthread_mutex_lock(thread_pool_get_mutex(this));
    slot = thread_pool_find_slot_locked(this, slot);
    if (slot == NULL || thread_slot_get_state(slot) == THREAD_SLOT_FREE) {
        pthread_mutex_unlock(thread_pool_get_mutex(this));
        errno = EINVAL;
        return -1;
    }
    result = thread_slot_bind_cpu(slot, cpu);
    pthread_mutex_unlock(thread_pool_get_mutex(this));
    return result;
}

/**
 * @brief Reads the CPU core currently bound to one worker slot.
 *
 * @param this Target thread pool; must not be NULL.
 * @param slot Worker slot; must not be NULL.
 *
 * @return Returns a zero-based CPU index, -1 when unrestricted, or -2 for invalid slots.
 *
 * @note This is a state snapshot protected by the pool mutex.
 */
static inline int thread_pool_bound_cpu(struct thread_pool *this, struct thread_slot *slot) {
    int cpu;

    if (this == NULL || slot == NULL) {
        return -2;
    }
    pthread_mutex_lock(thread_pool_get_mutex(this));
    slot = thread_pool_find_slot_locked(this, slot);
    if (slot == NULL || thread_slot_get_state(slot) == THREAD_SLOT_FREE) {
        pthread_mutex_unlock(thread_pool_get_mutex(this));
        return -2;
    }
    cpu = thread_slot_get_affinity_cpu(slot);
    pthread_mutex_unlock(thread_pool_get_mutex(this));
    return cpu;
}

/**
 * @brief 将已结束线程槽归还到空闲池。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param slot 已结束的线程槽；不得为空。
 *
 * @return 成功返回 0；失败返回 -1。
 *
 * @note
 * slot不属于当前池、任务仍活动/待执行、运行中或停止中时返回-1。
 */
static inline int thread_pool_recycle(struct thread_pool *this, struct thread_slot *slot) {
    if (this == NULL || slot == NULL) {
        return -1;
    }
    pthread_mutex_lock(thread_pool_get_mutex(this));
    slot = thread_pool_find_slot_locked(this, slot);
    if (slot == NULL || thread_slot_get_task_active(slot) || thread_slot_get_task_pending(slot) ||
        thread_slot_get_state(slot) == THREAD_SLOT_RUNNING ||
        thread_slot_get_state(slot) == THREAD_SLOT_STOP_REQUESTED) {
        pthread_mutex_unlock(thread_pool_get_mutex(this));
        return -1;
    }
    if (thread_slot_reset_affinity(slot) != 0) {
        pthread_mutex_unlock(thread_pool_get_mutex(this));
        return -1;
    }
    (void)thread_slot_clear(slot);
    (void)thread_pool_set_leased_count(this, thread_pool_get_leased_count(this) - 1U);
    pthread_mutex_unlock(thread_pool_get_mutex(this));
    return 0;
}

#endif
