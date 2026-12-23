/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file thread_slot.h
 * @brief Defines one persistent worker thread, its task descriptor and state transitions.
 * @note The slot owns pthread join responsibility and is recycled only after completion.
 */
#ifndef _THREAD_SLOT_H_
#define _THREAD_SLOT_H_

#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#include "../config/pkgtool_network_config.h"

struct thread_pool;

enum thread_slot_state {
    THREAD_SLOT_FREE = 0,
    THREAD_SLOT_READY,
    THREAD_SLOT_RUNNING,
    THREAD_SLOT_FINISHED,
    THREAD_SLOT_STOP_REQUESTED
};

struct thread_slot {
    struct thread_pool *owner;
    struct thread_slot *next;
    pthread_t thread;
    pthread_cond_t changed;
    char name[CONFIG_PKGTOOL_NETWORK_NAME_CAPACITY];
    void (*task)(void *context);
    void *context;
    enum thread_slot_state state;
    bool task_pending;
    bool task_active;
    bool stop_requested;
    bool retire_requested;
    bool thread_started;
    bool original_affinity_valid;
    int affinity_cpu;
    cpu_set_t original_affinity;
};

/**
 * @brief 读取 thread_slot 的 owner 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline struct thread_pool *thread_slot_get_owner(struct thread_slot *this) {
    return this->owner;
}

/**
 * @brief 设置 thread_slot 的 owner 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param owner 新的所有者对象。
 *
 * @return 固定返回 0。
 *
 * @note 只写字段，不执行业务校验；调用者负责同步和生命周期。
 */
static inline int thread_slot_set_owner(struct thread_slot *this, struct thread_pool *owner) {
    this->owner = owner;
    return 0;
}

/**
 * @brief 读取 thread_slot 的 next 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline struct thread_slot *thread_slot_get_next(struct thread_slot *this) {
    return this->next;
}

/**
 * @brief 设置 thread_slot 的 next 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param next 链表下一个对象。
 *
 * @return 固定返回 0。
 *
 * @note 只写字段，不执行业务校验；调用者负责同步和生命周期。
 */
static inline int thread_slot_set_next(struct thread_slot *this, struct thread_slot *next) {
    this->next = next;
    return 0;
}

/**
 * @brief 读取 thread_slot 的 thread 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline pthread_t thread_slot_get_thread(struct thread_slot *this) {
    return this->thread;
}

/**
 * @brief 读取 thread_slot 的 thread address 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline pthread_t *thread_slot_get_thread_address(struct thread_slot *this) {
    return &this->thread;
}

/**
 * @brief 设置 thread_slot 的 thread 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param thread 线程句柄。
 *
 * @return 固定返回 0。
 *
 * @note 只写字段，不执行业务校验；调用者负责同步和生命周期。
 */
static inline int thread_slot_set_thread(struct thread_slot *this, pthread_t thread) {
    this->thread = thread;
    return 0;
}

/**
 * @brief 读取 thread_slot 的 changed 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline pthread_cond_t *thread_slot_get_changed(struct thread_slot *this) {
    return &this->changed;
}

/**
 * @brief 设置 thread_slot 的 name 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param name 以 NUL 结尾的名称；允许为空。
 *
 * @return 固定返回 0。
 *
 * @note 只写字段，不执行业务校验；调用者负责同步和生命周期。
 */
static inline int thread_slot_set_name(struct thread_slot *this, const char *name) {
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
 * @brief 读取 thread_slot 的 name 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline const char *thread_slot_get_name(struct thread_slot *this) {
    return this->name;
}

/**
 * @brief 读取 thread_slot 的 task 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline void (*thread_slot_get_task(struct thread_slot *this))(void *) {
    return this->task;
}

/**
 * @brief 设置 thread_slot 的 task 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param task 任务函数；不得为空。
 *
 * @return 固定返回 0。
 *
 * @note 只写字段，不执行业务校验；调用者负责同步和生命周期。
 */
static inline int thread_slot_set_task(struct thread_slot *this, void (*task)(void *context)) {
    this->task = task;
    return 0;
}

/**
 * @brief 读取 thread_slot 的 context 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline void *thread_slot_get_context(struct thread_slot *this) {
    return this->context;
}

/**
 * @brief 设置 thread_slot 的 context 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param context 回调上下文；允许为空。
 *
 * @return 固定返回 0。
 *
 * @note 只写字段，不执行业务校验；调用者负责同步和生命周期。
 */
static inline int thread_slot_set_context(struct thread_slot *this, void *context) {
    this->context = context;
    return 0;
}

/**
 * @brief 读取 thread_slot 的 state 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline enum thread_slot_state thread_slot_get_state(struct thread_slot *this) {
    return this->state;
}

/**
 * @brief 设置 thread_slot 的 state 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param state 新的状态值。
 *
 * @return 固定返回 0。
 *
 * @note 只写字段，不执行业务校验；调用者负责同步和生命周期。
 */
static inline int thread_slot_set_state(struct thread_slot *this, enum thread_slot_state state) {
    this->state = state;
    return 0;
}

/**
 * @brief 读取 thread_slot 的 task pending 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline bool thread_slot_get_task_pending(struct thread_slot *this) {
    return this->task_pending;
}

/**
 * @brief 设置 thread_slot 的 task pending 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param pending 是否存在待执行任务。
 *
 * @return 固定返回 0。
 *
 * @note 只写字段，不执行业务校验；调用者负责同步和生命周期。
 */
static inline int thread_slot_set_task_pending(struct thread_slot *this, bool pending) {
    this->task_pending = pending;
    return 0;
}

/**
 * @brief 读取 thread_slot 的 task active 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline bool thread_slot_get_task_active(struct thread_slot *this) {
    return this->task_active;
}

/**
 * @brief 设置 thread_slot 的 task active 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param active 是否存在活动任务。
 *
 * @return 固定返回 0。
 *
 * @note 只写字段，不执行业务校验；调用者负责同步和生命周期。
 */
static inline int thread_slot_set_task_active(struct thread_slot *this, bool active) {
    this->task_active = active;
    return 0;
}

/**
 * @brief 读取 thread_slot 的 stop requested 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline bool thread_slot_get_stop_requested(struct thread_slot *this) {
    return this->stop_requested;
}

/**
 * @brief 设置 thread_slot 的 stop requested 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param requested 是否已请求停止或退休。
 *
 * @return 固定返回 0。
 *
 * @note 只写字段，不执行业务校验；调用者负责同步和生命周期。
 */
static inline int thread_slot_set_stop_requested(struct thread_slot *this, bool requested) {
    this->stop_requested = requested;
    return 0;
}

/**
 * @brief 读取 thread_slot 的 retire requested 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline bool thread_slot_get_retire_requested(struct thread_slot *this) {
    return this->retire_requested;
}

/**
 * @brief 设置 thread_slot 的 retire requested 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param requested 是否已请求停止或退休。
 *
 * @return 固定返回 0。
 *
 * @note 只写字段，不执行业务校验；调用者负责同步和生命周期。
 */
static inline int thread_slot_set_retire_requested(struct thread_slot *this, bool requested) {
    this->retire_requested = requested;
    return 0;
}

/**
 * @brief 读取 thread_slot 的 thread started 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline bool thread_slot_get_thread_started(struct thread_slot *this) {
    return this->thread_started;
}

/**
 * @brief 设置 thread_slot 的 thread started 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param started 是否已经启动。
 *
 * @return 固定返回 0。
 *
 * @note 只写字段，不执行业务校验；调用者负责同步和生命周期。
 */
static inline int thread_slot_set_thread_started(struct thread_slot *this, bool started) {
    this->thread_started = started;
    return 0;
}

/**
 * @brief Reads the CPU core currently bound to the worker.
 *
 * @param this Target thread slot; must not be NULL.
 *
 * @return Returns a zero-based CPU index or -1 when unrestricted.
 *
 * @note Read-only accessor.
 */
static inline int thread_slot_get_affinity_cpu(struct thread_slot *this) {
    return this->affinity_cpu;
}

/**
 * @brief Sets the CPU core currently bound to the worker.
 *
 * @param this Target thread slot; must not be NULL.
 * @param cpu Zero-based CPU index, or -1 for unrestricted.
 *
 * @return Always returns 0.
 *
 * @note This accessor only records the projection; it does not call the OS.
 */
static inline int thread_slot_set_affinity_cpu(struct thread_slot *this, int cpu) {
    this->affinity_cpu = cpu;
    return 0;
}

/**
 * @brief Captures the worker's original affinity mask.
 *
 * @param this Target thread slot with a created pthread; must not be NULL.
 *
 * @return Returns 0 on success; -1 when the OS affinity query fails.
 *
 * @note The captured mask is restored before the slot is recycled.
 */
static inline int thread_slot_capture_affinity(struct thread_slot *this) {
    int result;

    if (this == NULL || !thread_slot_get_thread_started(this)) {
        errno = EINVAL;
        return -1;
    }
    CPU_ZERO(&this->original_affinity);
    result = pthread_getaffinity_np(thread_slot_get_thread(this), sizeof(this->original_affinity),
                                    &this->original_affinity);
    if (result != 0) {
        errno = result;
        return -1;
    }
    this->original_affinity_valid = true;
    return 0;
}

/**
 * @brief Binds the worker pthread to one CPU core.
 *
 * @param this Target thread slot with a created pthread; must not be NULL.
 * @param cpu Zero-based CPU index.
 *
 * @return Returns 0 on success; -1 for invalid input or affinity failure.
 *
 * @note The OS error is returned through errno. A failed bind preserves the old affinity.
 */
static inline int thread_slot_bind_cpu(struct thread_slot *this, size_t cpu) {
    cpu_set_t mask;
    int result;

    if (this == NULL || !thread_slot_get_thread_started(this) || cpu >= (size_t)CPU_SETSIZE) {
        errno = EINVAL;
        return -1;
    }
    CPU_ZERO(&mask);
    CPU_SET((int)cpu, &mask);
    result = pthread_setaffinity_np(thread_slot_get_thread(this), sizeof(mask), &mask);
    if (result != 0) {
        errno = result;
        return -1;
    }
    (void)thread_slot_set_affinity_cpu(this, (int)cpu);
    return 0;
}

/**
 * @brief Restores the original affinity mask after a bound task ends.
 *
 * @param this Target thread slot; must not be NULL.
 *
 * @return Returns 0 when already unrestricted or restored; -1 on restore failure.
 *
 * @note Failure keeps affinity_cpu set so diagnostics do not claim a reset.
 */
static inline int thread_slot_reset_affinity(struct thread_slot *this) {
    int result;

    if (this == NULL) {
        errno = EINVAL;
        return -1;
    }
    if (thread_slot_get_affinity_cpu(this) < 0) {
        return 0;
    }
    if (!this->original_affinity_valid) {
        errno = EINVAL;
        return -1;
    }
    result = pthread_setaffinity_np(thread_slot_get_thread(this), sizeof(this->original_affinity),
                                    &this->original_affinity);
    if (result != 0) {
        errno = result;
        return -1;
    }
    (void)thread_slot_set_affinity_cpu(this, -1);
    return 0;
}

/**
 * @brief 构造线程槽和条件变量。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param owner 新的所有者对象。
 * @return 成功返回 0；失败返回 -1。
 *
 * @note 失败路径由构造函数回收已经获得的资源。
 */
static inline int thread_slot_init(struct thread_slot *this, struct thread_pool *owner) {
    memset(this, 0, sizeof(*this));
    (void)thread_slot_set_owner(this, owner);
    (void)thread_slot_set_state(this, THREAD_SLOT_FREE);
    (void)thread_slot_set_affinity_cpu(this, -1);
    if (pthread_cond_init(thread_slot_get_changed(this), NULL) != 0) {
        return -1;
    }
    return 0;
}

/**
 * @brief 清除线程槽上一次租借的任务状态。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 成功返回 0；失败返回 -1。
 *
 * @note 失败时不保证外部副作用已回滚，调用者必须检查返回值和对象状态。
 */
static inline int thread_slot_clear(struct thread_slot *this) {
    (void)thread_slot_set_name(this, NULL);
    (void)thread_slot_set_task(this, NULL);
    (void)thread_slot_set_context(this, NULL);
    (void)thread_slot_set_state(this, THREAD_SLOT_FREE);
    (void)thread_slot_set_task_pending(this, false);
    (void)thread_slot_set_task_active(this, false);
    (void)thread_slot_set_stop_requested(this, false);
    return 0;
}

/**
 * @brief 析构线程槽并汇合其 pthread。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 成功返回 0；失败返回 -1。
 *
 * @note 调用者必须满足对象已停止或空闲等前置条件。
 */
static inline int thread_slot_release(struct thread_slot *this) {
    if (thread_slot_get_thread_started(this)) {
        if (pthread_equal(thread_slot_get_thread(this), pthread_self())) {
            return -1;
        }
        if (pthread_join(thread_slot_get_thread(this), NULL) != 0) {
            return -1;
        }
        (void)thread_slot_set_thread_started(this, false);
    }
    if (pthread_cond_destroy(thread_slot_get_changed(this)) != 0) {
        return -1;
    }
    (void)thread_slot_clear(this);
    return 0;
}

#endif
