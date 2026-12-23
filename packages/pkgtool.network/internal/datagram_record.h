/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file datagram_record.h
 * @brief Defines one UDP endpoint, its receive buffer and datagram callback.
 * @note Datagram records preserve message boundaries and may hold a default peer.
 */
#ifndef _DATAGRAM_RECORD_H_
#define _DATAGRAM_RECORD_H_

#include <pthread.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "../config/pkgtool_network_config.h"

struct network;
struct thread_slot;
struct connection_slot;

struct datagram_record {
    struct network *owner;
    struct datagram_record *next;
    struct thread_slot *worker_slot;
    struct connection_slot *connection_slot;
    int socket_handle;
    unsigned char *buffer;
    size_t io_users;
    pthread_t worker_thread;
    bool worker_thread_valid;
    bool closing;
    bool active;
    bool connected;
    char name[CONFIG_PKGTOOL_NETWORK_NAME_CAPACITY];
    void (*on_datagram)(void *context, struct datagram_record *datagram, const char *source_host,
                        uint16_t source_port, const void *data, size_t data_size);
    void *on_datagram_context;
};

/**
 * @brief 读取 datagram_record 的 owner。
 * @param this 目标对象；不得为空。
 * @return 返回所属网络管理器。
 * @note 只读访问。
 */
static inline struct network *datagram_record_get_owner(struct datagram_record *this) {
    return this->owner;
}

/**
 * @brief 设置 datagram_record 的 owner。
 * @param this 目标对象；不得为空。
 * @param owner 所属网络管理器。
 * @return 固定返回0。
 * @note 只写字段。
 */
static inline int datagram_record_set_owner(struct datagram_record *this, struct network *owner) {
    this->owner = owner;
    return 0;
}

/**
 * @brief 读取 datagram_record 的 next。
 * @param this 目标对象；不得为空。
 * @return 返回下一个记录。
 * @note 只读访问。
 */
static inline struct datagram_record *datagram_record_get_next(struct datagram_record *this) {
    return this->next;
}

/**
 * @brief 设置 datagram_record 的 next。
 * @param this 目标对象；不得为空。
 * @param next 下一个记录。
 * @return 固定返回0。
 * @note 只写字段。
 */
static inline int datagram_record_set_next(struct datagram_record *this,
                                           struct datagram_record *next) {
    this->next = next;
    return 0;
}

/**
 * @brief 读取 datagram_record 的 worker slot。
 * @param this 目标对象；不得为空。
 * @return 返回线程槽指针。
 * @note 只读访问。
 */
static inline struct thread_slot *datagram_record_get_worker_slot(struct datagram_record *this) {
    return this->worker_slot;
}

/**
 * @brief 设置 datagram_record 的 worker slot。
 * @param this 目标对象；不得为空。
 * @param worker_slot 线程槽指针。
 * @return 固定返回0。
 * @note 只写字段。
 */
static inline int datagram_record_set_worker_slot(struct datagram_record *this,
                                                  struct thread_slot *worker_slot) {
    this->worker_slot = worker_slot;
    return 0;
}

/**
 * @brief 读取 datagram_record 所属连接槽。
 * @param this 目标对象；不得为空。
 * @return 返回连接槽指针。
 * @note 只读访问。
 */
static inline struct connection_slot *
datagram_record_get_connection_slot(struct datagram_record *this) {
    return this->connection_slot;
}

/**
 * @brief 设置 datagram_record 所属连接槽。
 * @param this 目标对象；不得为空。
 * @param connection_slot 连接槽指针。
 * @return 固定返回0。
 * @note 只写字段。
 */
static inline int datagram_record_set_connection_slot(struct datagram_record *this,
                                                      struct connection_slot *connection_slot) {
    this->connection_slot = connection_slot;
    return 0;
}

/**
 * @brief 读取 datagram_record 的 socket。
 * @param this 目标对象；不得为空。
 * @return 返回 socket 描述符。
 * @note 只读访问。
 */
static inline int datagram_record_get_socket(struct datagram_record *this) {
    return this->socket_handle;
}

/**
 * @brief 设置 datagram_record 的 socket。
 * @param this 目标对象；不得为空。
 * @param socket_handle socket 描述符。
 * @return 固定返回0。
 * @note 只写字段。
 */
static inline int datagram_record_set_socket(struct datagram_record *this, int socket_handle) {
    this->socket_handle = socket_handle;
    return 0;
}

/**
 * @brief 读取 datagram_record 的接收缓冲区。
 * @param this 目标对象；不得为空。
 * @return 返回缓冲区指针。
 * @note 只读访问。
 */
static inline unsigned char *datagram_record_get_buffer(struct datagram_record *this) {
    return this->buffer;
}

/**
 * @brief 设置 datagram_record 的接收缓冲区。
 * @param this 目标对象；不得为空。
 * @param buffer 缓冲区指针。
 * @return 固定返回0。
 * @note 只写字段。
 */
static inline int datagram_record_set_buffer(struct datagram_record *this, unsigned char *buffer) {
    this->buffer = buffer;
    return 0;
}

/**
 * @brief 读取 datagram_record 的发送用户数。
 * @param this 目标对象；不得为空。
 * @return 返回当前数量。
 * @note 只读访问。
 */
static inline size_t datagram_record_get_io_users(struct datagram_record *this) {
    return this->io_users;
}

/**
 * @brief 设置 datagram_record 的发送用户数。
 * @param this 目标对象；不得为空。
 * @param io_users 当前数量。
 * @return 固定返回0。
 * @note 只写字段。
 */
static inline int datagram_record_set_io_users(struct datagram_record *this, size_t io_users) {
    this->io_users = io_users;
    return 0;
}

/**
 * @brief 读取 datagram_record 的 worker 线程。
 * @param this 目标对象；不得为空。
 * @return 返回 pthread 句柄。
 * @note 只读访问。
 */
static inline pthread_t datagram_record_get_worker_thread(struct datagram_record *this) {
    return this->worker_thread;
}

/**
 * @brief 设置 datagram_record 的 worker 线程。
 * @param this 目标对象；不得为空。
 * @param thread pthread 句柄。
 * @return 固定返回0。
 * @note 只写字段。
 */
static inline int datagram_record_set_worker_thread(struct datagram_record *this,
                                                    pthread_t thread) {
    this->worker_thread = thread;
    return 0;
}

/**
 * @brief 读取 worker 线程是否有效。
 * @param this 目标对象；不得为空。
 * @return 返回布尔值。
 * @note 只读访问。
 */
static inline bool datagram_record_get_worker_thread_valid(struct datagram_record *this) {
    return this->worker_thread_valid;
}

/**
 * @brief 设置 worker 线程是否有效。
 * @param this 目标对象；不得为空。
 * @param valid 是否有效。
 * @return 固定返回0。
 * @note 只写字段。
 */
static inline int datagram_record_set_worker_thread_valid(struct datagram_record *this,
                                                          bool valid) {
    this->worker_thread_valid = valid;
    return 0;
}

/**
 * @brief 读取 datagram_record 是否正在关闭。
 * @param this 目标对象；不得为空。
 * @return 返回布尔值。
 * @note 只读访问。
 */
static inline bool datagram_record_get_closing(struct datagram_record *this) {
    return this->closing;
}

/**
 * @brief 设置 datagram_record 是否正在关闭。
 * @param this 目标对象；不得为空。
 * @param closing 是否正在关闭。
 * @return 固定返回0。
 * @note 只写字段。
 */
static inline int datagram_record_set_closing(struct datagram_record *this, bool closing) {
    this->closing = closing;
    return 0;
}

/**
 * @brief 读取 datagram_record 是否活动。
 * @param this 目标对象；不得为空。
 * @return 返回布尔值。
 * @note 只读访问。
 */
static inline bool datagram_record_get_active(struct datagram_record *this) {
    return this->active;
}

/**
 * @brief 设置 datagram_record 是否活动。
 * @param this 目标对象；不得为空。
 * @param active 是否活动。
 * @return 固定返回0。
 * @note 只写字段。
 */
static inline int datagram_record_set_active(struct datagram_record *this, bool active) {
    this->active = active;
    return 0;
}

/**
 * @brief 读取 datagram_record 是否具有默认对端。
 * @param this 目标对象；不得为空。
 * @return 返回布尔值。
 * @note 只读访问。
 */
static inline bool datagram_record_get_connected(struct datagram_record *this) {
    return this->connected;
}

/**
 * @brief 设置 datagram_record 是否具有默认对端。
 * @param this 目标对象；不得为空。
 * @param connected 是否已 connect。
 * @return 固定返回0。
 * @note 只写字段。
 */
static inline int datagram_record_set_connected(struct datagram_record *this, bool connected) {
    this->connected = connected;
    return 0;
}

/**
 * @brief 设置 datagram_record 名称。
 * @param this 目标对象；不得为空。
 * @param name 名称；允许为空。
 * @return 固定返回0。
 * @note 名称超长时截断。
 */
static inline int datagram_record_set_name(struct datagram_record *this, const char *name) {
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
 * @brief 读取 datagram_record 名称。
 * @param this 目标对象；不得为空。
 * @return 返回 NUL 结尾名称。
 * @note 只读访问。
 */
static inline const char *datagram_record_get_name(struct datagram_record *this) {
    return this->name;
}

/**
 * @brief 读取 UDP 数据回调。
 * @param this 目标对象；不得为空。
 * @return 返回回调指针。
 * @note 只读访问。
 */
static inline void (*datagram_record_get_on_datagram(struct datagram_record *this))(
    void *, struct datagram_record *, const char *, uint16_t, const void *, size_t) {
    return this->on_datagram;
}

/**
 * @brief 设置 UDP 数据回调。
 * @param this 目标对象；不得为空。
 * @param handler 回调指针；允许为空。
 * @return 固定返回0。
 * @note 只写字段。
 */
static inline int datagram_record_set_on_datagram(struct datagram_record *this,
                                                  void (*handler)(void *, struct datagram_record *,
                                                                  const char *, uint16_t,
                                                                  const void *, size_t)) {
    this->on_datagram = handler;
    return 0;
}

/**
 * @brief 读取 UDP 数据回调上下文。
 * @param this 目标对象；不得为空。
 * @return 返回上下文指针。
 * @note 只读访问。
 */
static inline void *datagram_record_get_on_datagram_context(struct datagram_record *this) {
    return this->on_datagram_context;
}

/**
 * @brief 设置 UDP 数据回调上下文。
 * @param this 目标对象；不得为空。
 * @param context 上下文指针；允许为空。
 * @return 固定返回0。
 * @note 只写字段。
 */
static inline int datagram_record_set_on_datagram_context(struct datagram_record *this,
                                                          void *context) {
    this->on_datagram_context = context;
    return 0;
}

/**
 * @brief 构造 datagram_record。
 * @param this 目标对象；不得为空。
 * @param owner 所属网络管理器。
 * @return 成功返回0；失败返回-1。
 * @note 清空全部字段。
 */
static inline int datagram_record_init(struct datagram_record *this, struct network *owner) {
    memset(this, 0, sizeof(*this));
    (void)datagram_record_set_owner(this, owner);
    (void)datagram_record_set_socket(this, -1);
    return 0;
}

/**
 * @brief 析构 datagram_record。
 * @param this 目标对象；不得为空。
 * @return 成功返回0。
 * @note 释放接收缓冲区并清空资源字段。
 */
static inline int datagram_record_release(struct datagram_record *this) {
    free(datagram_record_get_buffer(this));
    (void)datagram_record_set_buffer(this, NULL);
    (void)datagram_record_set_worker_slot(this, NULL);
    (void)datagram_record_set_connection_slot(this, NULL);
    (void)datagram_record_set_socket(this, -1);
    (void)datagram_record_set_active(this, false);
    (void)datagram_record_set_closing(this, false);
    return 0;
}

#endif
