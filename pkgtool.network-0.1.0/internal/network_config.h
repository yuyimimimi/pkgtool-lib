/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file network_config.h
 * @brief Defines the validated runtime configuration value object for the network manager.
 * @note Values originate from CONFIG_* macros and are not read from files at runtime.
 */
#ifndef _NETWORK_CONFIG_H_
#define _NETWORK_CONFIG_H_

#include <stddef.h>
#include <string.h>

enum event { EVENT_ACCEPTED = 0, EVENT_CONNECTED, EVENT_DATA, EVENT_DISCONNECTED };

struct connection_record;

typedef void (*event_handler_t)(void *context, int event, struct connection_record *connection,
                                const void *data, size_t data_size, int system_error);

struct network_config {
    size_t worker_count;
    size_t connection_capacity;
    size_t receive_buffer_size;
};

/**
 * @brief 读取 network_config 的 worker count 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline size_t network_config_get_worker_count(const struct network_config *this) {
    return this->worker_count;
}

/**
 * @brief 设置 network_config 的 worker count 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param count 数量值。
 *
 * @return 固定返回 0。
 *
 * @note 只写字段，不执行业务校验；调用者负责同步和生命周期。
 */
static inline int network_config_set_worker_count(struct network_config *this, size_t count) {
    this->worker_count = count;
    return 0;
}

/**
 * @brief 读取 network_config 的 connection capacity 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline size_t network_config_get_connection_capacity(const struct network_config *this) {
    return this->connection_capacity;
}

/**
 * @brief 设置 network_config 的 connection capacity 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param capacity 容量值。
 *
 * @return 固定返回 0。
 *
 * @note 只写字段，不执行业务校验；调用者负责同步和生命周期。
 */
static inline int network_config_set_connection_capacity(struct network_config *this,
                                                         size_t capacity) {
    this->connection_capacity = capacity;
    return 0;
}

/**
 * @brief 读取 network_config 的 receive buffer size 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 返回字段当前值。
 *
 * @note 只读访问；不修改对象，this 为 NULL 属于调用错误。
 */
static inline size_t network_config_get_receive_buffer_size(const struct network_config *this) {
    return this->receive_buffer_size;
}

/**
 * @brief 设置 network_config 的 receive buffer size 字段。
 *
 * @param this 指向目标结构体；不得为 NULL。
 * @param size 数据或缓冲区大小。
 *
 * @return 固定返回 0。
 *
 * @note 只写字段，不执行业务校验；调用者负责同步和生命周期。
 */
static inline int network_config_set_receive_buffer_size(struct network_config *this, size_t size) {
    this->receive_buffer_size = size;
    return 0;
}

/**
 * @brief 初始化网络配置对象。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 成功返回 0；失败返回 -1。
 *
 * @note 失败路径由构造函数回收已经获得的资源。
 */
static inline int network_config_init(struct network_config *this) {
    memset(this, 0, sizeof(*this));
    return 0;
}

/**
 * @brief 析构网络配置对象。
 *
 * @param this 指向目标结构体；不得为 NULL。
 *
 * @return 成功返回 0；失败返回 -1。
 *
 * @note 调用者必须满足对象已停止或空闲等前置条件。
 */
static inline int network_config_release(struct network_config *this) {
    memset(this, 0, sizeof(*this));
    return 0;
}

#endif
