/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file network_smoke.c
 * @brief Verifies TCP, UDP, callbacks, lifecycle, resource counts and debug consistency.
 * @note The test binds loopback ports and requires a Linux-compatible socket runtime.
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <netinet/tcp.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "internal/network.h"
#include "pkgtool_network_port_0.1.0.h"

struct endpoint_state {
    pthread_mutex_t mutex;
    pthread_cond_t changed;
    struct network *network;
    struct connection_record *connection;
    char received[16];
    size_t received_size;
    bool closed;
    bool callback_close_rejected;
    struct connection_record *public_connections[2];
    size_t public_connection_count;
    size_t accepted_affinity_count;
    size_t affinity_cpu;
    struct connection_record *connected_handle;
    bool connected_seen;
};

static struct endpoint_state server_state;
static struct endpoint_state client_state;

/**
 * @brief 输出测试失败信息并返回失败码。
 *
 * @param message 失败原因文本；不得为空。
 * @param line 源代码行号。
 *
 * @return 固定返回1。
 *
 * @note 用于测试断言失败路径。
 */
static int fail(const char *message, int line) {
    fprintf(stderr, "network_smoke:%d: %s\n", line, message);
    return 1;
}

/**
 * @brief Verifies that one connection enabled TCP_NODELAY.
 *
 * @param connection Connection record.
 * @return 1 when enabled; otherwise 0.
 */
static int connection_tcp_nodelay_enabled(
    struct connection_record *connection) {
    int enabled = 0;
    socklen_t size = (socklen_t)sizeof(enabled);
    int socket_handle;
    if (connection == NULL)
        return 0;
    socket_handle = connection_record_get_socket(connection);
    return socket_handle >= 0 &&
        getsockopt(
            socket_handle, IPPROTO_TCP, TCP_NODELAY,
            &enabled, &size) == 0 && enabled != 0;
}

/**
 * @brief 内部网络管理器测试的服务器事件处理函数。
 *
 * @param context 指向 server_state。
 * @param event 内部事件类型。
 * @param connection 连接记录原始指针。
 * @param data 事件数据。
 * @param data_size 数据长度。
 * @param system_error 系统错误码。
 *
 * @return 无返回值。
 *
 * @note data 事件会验证回调内关闭被拒绝，然后回送相同数据。
 */
static void server_event(void *context, int event, struct connection_record *connection,
                         const void *data, size_t data_size, int system_error) {
    struct endpoint_state *this = context;

    (void)system_error;
    pthread_mutex_lock(&this->mutex);
    if (event == EVENT_ACCEPTED) {
        this->connection = connection;
    } else if (event == EVENT_DATA) {
        this->received_size =
            data_size < sizeof(this->received) ? data_size : sizeof(this->received);
        memcpy(this->received, data, this->received_size);
        pthread_cond_broadcast(&this->changed);
    } else if (event == EVENT_DISCONNECTED) {
        this->closed = true;
        pthread_cond_broadcast(&this->changed);
    }
    pthread_mutex_unlock(&this->mutex);

    if (event == EVENT_DATA) {
        bool rejected = network_close_connection(this->network, connection) != 0;
        pthread_mutex_lock(&this->mutex);
        this->callback_close_rejected = rejected;
        pthread_mutex_unlock(&this->mutex);
        (void)network_send(this->network, connection, data, data_size, NULL);
    }
}

/**
 * @brief 内部网络管理器测试的客户端事件处理函数。
 *
 * @param context 指向 client_state。
 * @param event 内部事件类型。
 * @param connection 连接记录原始指针；本测试不使用。
 * @param data 事件数据。
 * @param data_size 数据长度。
 * @param system_error 系统错误码；本测试不使用。
 *
 * @return 无返回值。
 *
 * @note data 事件记录接收内容并唤醒测试线程。
 */
static void client_event(void *context, int event, struct connection_record *connection,
                         const void *data, size_t data_size, int system_error) {
    struct endpoint_state *this = context;

    (void)connection;
    (void)system_error;
    pthread_mutex_lock(&this->mutex);
    if (event == EVENT_DATA) {
        this->received_size =
            data_size < sizeof(this->received) ? data_size : sizeof(this->received);
        memcpy(this->received, data, this->received_size);
        pthread_cond_broadcast(&this->changed);
    } else if (event == EVENT_DISCONNECTED) {
        this->closed = true;
        pthread_cond_broadcast(&this->changed);
    }
    pthread_mutex_unlock(&this->mutex);
}

/**
 * @brief 等待接收数据或连接关闭事件。
 *
 * @param this 指向测试端点状态。
 * @param wait_for_close true等待closed，false等待received_size非零。
 *
 * @return 0条件满足；非0表示超时或条件变量错误。
 *
 * @note 最长等待5秒。
 */
static int wait_for(struct endpoint_state *this, bool wait_for_close) {
    struct timespec deadline;
    int result = 0;

    (void)time(&deadline.tv_sec);
    deadline.tv_sec += 5;
    deadline.tv_nsec = 0;
    pthread_mutex_lock(&this->mutex);
    while ((wait_for_close ? !this->closed : this->received_size == 0U) && result == 0) {
        result = pthread_cond_timedwait(&this->changed, &this->mutex, &deadline);
    }
    pthread_mutex_unlock(&this->mutex);
    return result;
}

/**
 * @brief 等待客户端 connected 事件。
 *
 * @param this 指向公共接口测试状态；不得为空。
 *
 * @return 0 表示已经观察到 connected；非0表示等待超时。
 *
 * @note 该等待用于区分服务端 data 事件与客户端连接就绪事件。
 */
static int wait_for_connected(struct endpoint_state *this) {
    struct timespec deadline;
    int result = 0;

    (void)time(&deadline.tv_sec);
    deadline.tv_sec += 5;
    deadline.tv_nsec = 0;
    pthread_mutex_lock(&this->mutex);
    while (!this->connected_seen && result == 0) {
        result = pthread_cond_timedwait(&this->changed, &this->mutex, &deadline);
    }
    pthread_mutex_unlock(&this->mutex);
    return result;
}

/**
 * @brief 递增线程池测试任务执行次数。
 *
 * @param context 指向int计数器。
 *
 * @return 无返回值。
 *
 * @note 该任务不访问任何网络资源。
 */
static void noop_task(void *context) {
    int *runs = context;
    *runs += 1;
}

struct affinity_task_state {
    int runs;
    int cpu;
};

/**
 * @brief Records the logical CPU on which an affinity-bound worker runs.
 *
 * @param context Affinity task state.
 *
 * @return No return value.
 *
 * @note Used only from the worker's own thread context.
 */
static void affinity_task(void *context) {
    struct affinity_task_state *state = context;
    state->runs += 1;
    state->cpu = sched_getcpu();
}

/**
 * @brief Returns one CPU allowed by the current process affinity mask.
 *
 * @return Returns a zero-based CPU index; -1 when no CPU can be selected.
 *
 * @note Picking an allowed CPU avoids cgroup and container affinity failures.
 */
static int first_available_cpu(void) {
    cpu_set_t allowed;
    int cpu;

    CPU_ZERO(&allowed);
    if (sched_getaffinity(0, sizeof(allowed), &allowed) != 0) {
        return -1;
    }
    for (cpu = 0; cpu < CPU_SETSIZE; ++cpu) {
        if (CPU_ISSET(cpu, &allowed)) {
            return cpu;
        }
    }
    return -1;
}

/**
 * @brief 验证线程池生命周期和一个任务。
 *
 * @return 0全部通过；1任一步骤失败。
 *
 * @note 测试完成后线程池必须回收为0租借。
 */
static int test_thread_pool(void) {
    struct thread_pool workers;
    struct thread_slot *slot;
    int runs = 0;
    int cpu = first_available_cpu();
    struct affinity_task_state affinity_state = {0, -1};

    if (cpu < 0) {
        return fail("available CPU", __LINE__);
    }
    if (thread_pool_init(&workers, 1U) != 0) {
        return fail("initialize thread pool", __LINE__);
    }
    slot = thread_pool_acquire(&workers);
    if (slot == NULL) {
        return fail("acquire worker slot", __LINE__);
    }
    if (thread_pool_describe(&workers, slot, "noop", noop_task, &runs) != 0) {
        return fail("describe task", __LINE__);
    }
    if (thread_pool_run(&workers, slot) != 0) {
        return fail("run task", __LINE__);
    }
    if (thread_pool_wait(&workers, slot) != 0) {
        return fail("wait task", __LINE__);
    }
    if (runs != 1) {
        return fail("task executed once", __LINE__);
    }
    if (thread_pool_recycle(&workers, slot) != 0) {
        return fail("release worker slot", __LINE__);
    }
    slot = thread_pool_acquire(&workers);
    if (slot == NULL || thread_pool_bind_cpu(&workers, slot, (size_t)cpu) != 0 ||
        thread_pool_bound_cpu(&workers, slot) != cpu ||
        thread_pool_describe(&workers, slot, "affinity", affinity_task, &affinity_state) != 0 ||
        thread_pool_run(&workers, slot) != 0 || thread_pool_wait(&workers, slot) != 0 ||
        affinity_state.runs != 1 || affinity_state.cpu != cpu) {
        return fail("worker CPU affinity", __LINE__);
    }
    if (thread_pool_recycle(&workers, slot) != 0) {
        return fail("recycle affine worker", __LINE__);
    }
    slot = thread_pool_acquire(&workers);
    if (slot == NULL || thread_pool_bound_cpu(&workers, slot) != -1 ||
        thread_pool_recycle(&workers, slot) != 0) {
        return fail("clear worker CPU affinity", __LINE__);
    }
    if (thread_pool_release(&workers) != 0) {
        return fail("dispose thread pool", __LINE__);
    }
    return 0;
}

/**
 * @brief 公共子系统接口测试的事件处理函数。
 *
 * @param context 指向测试端点状态。
 * @param event 公共事件编号：0=accepted、1=connected、2=data、3=disconnected。
 * @param connection 公共连接句柄。
 * @param data 事件数据；仅 data 事件有效。
 * @param data_size 事件数据长度。
 * @param system_error 系统错误码。
 *
 * @return 无返回值。
 *
 * @note 回调只记录状态，不执行阻塞关闭操作。
 */
static void public_event(void *context, int event, struct connection_record *connection,
                         const void *data, size_t data_size, int system_error) {
    struct endpoint_state *this = context;

    (void)system_error;
    pthread_mutex_lock(&this->mutex);
    if (event == 0 && this->public_connection_count < 2U) {
        bool bound =
            pkgtool_network_TCP_connection_bind_cpu(connection, this->affinity_cpu) == 0 &&
            pkgtool_network_TCP_connection_cpu_affinity(connection) == (int)this->affinity_cpu;
        this->public_connections[this->public_connection_count++] = connection;
        if (bound) {
            this->accepted_affinity_count += 1U;
        }
    } else if (event == 1) {
        this->connected_handle = connection;
        this->connected_seen = true;
        pthread_cond_broadcast(&this->changed);
    } else if (event == 2) {
        this->received_size =
            data_size < sizeof(this->received) ? data_size : sizeof(this->received);
        memcpy(this->received, data, this->received_size);
        pthread_cond_broadcast(&this->changed);
    }
    pthread_mutex_unlock(&this->mutex);
}

/**
 * @brief UDP 数据报测试回调。
 *
 * @param context 指向测试端点状态。
 * @param datagram UDP 记录；本测试不使用。
 * @param source_host 来源主机字符串。
 * @param source_port 来源端口。
 * @param data 数据报内容。
 * @param data_size 数据长度。
 *
 * @return 无返回值。
 *
 * @note 记录数据并确认来源字段非空。
 */
static void udp_event(void *context, struct datagram_record *datagram, const char *source_host,
                      uint16_t source_port, const void *data, size_t data_size) {
    struct endpoint_state *this = context;

    (void)datagram;
    (void)source_port;
    pthread_mutex_lock(&this->mutex);
    if (source_host != NULL && source_host[0] != '\0') {
        this->received_size =
            data_size < sizeof(this->received) ? data_size : sizeof(this->received);
        memcpy(this->received, data, this->received_size);
        pthread_cond_broadcast(&this->changed);
    }
    pthread_mutex_unlock(&this->mutex);
}

/**
 * @brief 通过公开子系统接口完成连接、发送和关闭。
 *
 * @return 0 全部步骤成功；1 任一步骤失败并已打印诊断。
 *
 * @note 测试成功后全局网络对象已停止并释放。
 */
static int test_subsystem_interface(void) {
    struct endpoint_state state;
    struct listener_record *listener;
    struct connection_record *client_connection;
    struct datagram_record *udp_server;
    struct datagram_record *udp_client;
    uint16_t port = 0U;
    uint16_t udp_port = 0U;
    size_t index;
    int cpu = first_available_cpu();

    memset(&state, 0, sizeof(state));
    pthread_mutex_init(&state.mutex, NULL);
    pthread_cond_init(&state.changed, NULL);
    state.affinity_cpu = (size_t)cpu;
    if (pkgtool_network_init() != 0) {
        return fail("public init", __LINE__);
    }
    errno = 0;
    if (pkgtool_network_TCP_request_listen("127.0.0.1", 0U, 0, "invalid-listener", public_event,
                                           &state, &port) != NULL ||
        errno == 0) {
        return fail("public listen failure contract", __LINE__);
    }
    errno = 0;
    if (pkgtool_network_TCP_request_connect("", 0U, "invalid-client", public_event, &state) !=
            NULL ||
        errno == 0) {
        return fail("public connect failure contract", __LINE__);
    }
    listener = pkgtool_network_TCP_request_listen("127.0.0.1", 0U, 4, "public-listener",
                                                  public_event, &state, &port);
    if (listener == NULL || port == 0U || cpu < 0 ||
        listener_record_get_worker_slot(listener) != NULL ||
        pkgtool_network_TCP_listener_bind_cpu(listener, (size_t)cpu) != 0 ||
        pkgtool_network_TCP_listener_cpu_affinity(listener) != cpu ||
        pkgtool_network_debug_leased_worker_count() != 0U) {
        return fail("public listen", __LINE__);
    }
    client_connection = pkgtool_network_TCP_request_connect("127.0.0.1", port, "public-client",
                                                            public_event, &state);
    if (client_connection == NULL ||
        pkgtool_network_TCP_connection_bind_cpu(client_connection, (size_t)cpu) != 0 ||
        pkgtool_network_TCP_connection_cpu_affinity(client_connection) != cpu ||
        pkgtool_network_TCP_connection_set_timeout(client_connection, 2000U) != 0 ||
        pkgtool_network_TCP_connection_timeout(client_connection) != 2000 ||
        pkgtool_network_TCP_connection_bind_cpu(client_connection, (size_t)CPU_SETSIZE) == 0 ||
        pkgtool_network_TCP_connection_cpu_affinity(client_connection) != cpu) {
        return fail("public connect", __LINE__);
    }
    if (wait_for_connected(&state) != 0) {
        return fail("public wait connected", __LINE__);
    }
    if (pkgtool_network_TCP_send(client_connection, "pub", 3U, NULL) != 0) {
        return fail("public send", __LINE__);
    }
    if (wait_for(&state, false) != 0) {
        return fail("public wait", __LINE__);
    }
    pthread_mutex_lock(&state.mutex);
    if (state.connected_handle != client_connection) {
        pthread_mutex_unlock(&state.mutex);
        return fail("public connected handle mismatch", __LINE__);
    }
    if (pkgtool_network_TCP_connection_count() != 2U ||
        pkgtool_network_TCP_listener_count() != 1U || state.public_connection_count == 0U ||
        state.accepted_affinity_count != state.public_connection_count) {
        pthread_mutex_unlock(&state.mutex);
        return fail("public handle counts", __LINE__);
    }
    if (pkgtool_network_TCP_connection_find("public-client") != client_connection ||
        pkgtool_network_TCP_listener_find("public-listener") != listener ||
        pkgtool_network_debug_check() != 0 ||
        pkgtool_network_debug_worker_count() != CONFIG_PKGTOOL_NETWORK_WORKER_COUNT ||
        pkgtool_network_debug_leased_worker_count() != 1U) {
        pthread_mutex_unlock(&state.mutex);
        return fail("public TCP debug/traversal", __LINE__);
    }
    {
        struct connection_record *cursor = pkgtool_network_TCP_connection_first();
        size_t connection_total = 0U;
        while (cursor != NULL) {
            connection_total += 1U;
            cursor = pkgtool_network_TCP_connection_next(cursor);
        }
        if (connection_total != 2U) {
            pthread_mutex_unlock(&state.mutex);
            return fail("public TCP traversal", __LINE__);
        }
    }
    for (index = 0U; index < state.public_connection_count; index += 1U) {
        struct connection_record *handle = state.public_connections[index];
        pthread_mutex_unlock(&state.mutex);
        if (pkgtool_network_TCP_release_connection(handle) != 0) {
            return fail("public close connection", __LINE__);
        }
        pthread_mutex_lock(&state.mutex);
    }
    pthread_mutex_unlock(&state.mutex);
    if (pkgtool_network_TCP_release_connection(client_connection) != 0) {
        return fail("public release client", __LINE__);
    }
    if (pkgtool_network_TCP_connection_count() != 0U) {
        return fail("public connection count after release", __LINE__);
    }
    if (pkgtool_network_TCP_release_listener(listener) != 0) {
        return fail("public close listener", __LINE__);
    }
    if (pkgtool_network_TCP_listener_count() != 0U) {
        return fail("public listener count after release", __LINE__);
    }
    pthread_mutex_lock(&state.mutex);
    state.received_size = 0U;
    memset(state.received, 0, sizeof(state.received));
    pthread_mutex_unlock(&state.mutex);
    udp_server = pkgtool_network_UDP_request_bind("127.0.0.1", 0U, "udp-server", udp_event, &state,
                                                  &udp_port);
    if (udp_server == NULL || udp_port == 0U ||
        pkgtool_network_UDP_bind_cpu(udp_server, (size_t)cpu) != 0 ||
        pkgtool_network_UDP_cpu_affinity(udp_server) != cpu) {
        return fail("public UDP bind", __LINE__);
    }
    udp_client =
        pkgtool_network_UDP_request_connect("127.0.0.1", udp_port, "udp-client", NULL, NULL);
    if (udp_client == NULL || pkgtool_network_UDP_bind_cpu(udp_client, (size_t)cpu) != 0 ||
        pkgtool_network_UDP_cpu_affinity(udp_client) != cpu) {
        return fail("public UDP connect", __LINE__);
    }
    if (pkgtool_network_UDP_send(udp_client, NULL, 0U, "udp", 3U, NULL) != 0) {
        return fail("public UDP send", __LINE__);
    }
    if (wait_for(&state, false) != 0) {
        return fail("public UDP wait", __LINE__);
    }
    pthread_mutex_lock(&state.mutex);
    if (state.received_size != 3U || memcmp(state.received, "udp", 3U) != 0) {
        pthread_mutex_unlock(&state.mutex);
        return fail("public UDP data", __LINE__);
    }
    pthread_mutex_unlock(&state.mutex);
    if (pkgtool_network_UDP_count() != 2U) {
        return fail("public UDP count", __LINE__);
    }
    if (pkgtool_network_UDP_find("udp-server") != udp_server ||
        pkgtool_network_UDP_find("udp-client") != udp_client ||
        !pkgtool_network_UDP_active(udp_server) || !pkgtool_network_UDP_connected(udp_client) ||
        pkgtool_network_debug_check() != 0 || pkgtool_network_debug_leased_worker_count() != 2U) {
        return fail("public UDP debug/traversal", __LINE__);
    }
    {
        struct datagram_record *cursor = pkgtool_network_UDP_first();
        size_t datagram_total = 0U;
        while (cursor != NULL) {
            datagram_total += 1U;
            cursor = pkgtool_network_UDP_next(cursor);
        }
        if (datagram_total != 2U) {
            return fail("public UDP traversal", __LINE__);
        }
    }
    if (pkgtool_network_UDP_release(udp_client) != 0 ||
        pkgtool_network_UDP_release(udp_server) != 0) {
        return fail("public UDP release", __LINE__);
    }
    if (pkgtool_network_UDP_count() != 0U) {
        return fail("public UDP count after release", __LINE__);
    }
    pkgtool_network_release();
    pthread_cond_destroy(&state.changed);
    pthread_mutex_destroy(&state.mutex);
    return 0;
}

/**
 * @brief 运行内部对象和公开子系统接口测试。
 *
 * @return 0全部通过；1失败。
 *
 * @note 测试会创建真实本机TCP连接。
 */
int main(void) {
    struct network server;
    struct network client;
    struct network_config server_config;
    struct network_config client_config;
    struct listener_record *listener;
    struct connection_record *connection;
    uint16_t port = 0U;

    if (test_thread_pool() != 0) {
        return 1;
    }
    memset(&server_state, 0, sizeof(server_state));
    memset(&client_state, 0, sizeof(client_state));
    pthread_mutex_init(&server_state.mutex, NULL);
    pthread_cond_init(&server_state.changed, NULL);
    pthread_mutex_init(&client_state.mutex, NULL);
    pthread_cond_init(&client_state.changed, NULL);

    memset(&server_config, 0, sizeof(server_config));
    (void)network_config_set_worker_count(&server_config, 2U);
    (void)network_config_set_connection_capacity(&server_config, 2U);
    (void)network_config_set_receive_buffer_size(&server_config, 256U);
    if (network_init(&server, &server_config) != 0) {
        return fail("create server", __LINE__);
    }
    server_state.network = &server;

    memset(&client_config, 0, sizeof(client_config));
    (void)network_config_set_worker_count(&client_config, 1U);
    (void)network_config_set_connection_capacity(&client_config, 1U);
    (void)network_config_set_receive_buffer_size(&client_config, 256U);
    if (network_init(&client, &client_config) != 0) {
        return fail("create client", __LINE__);
    }
    client_state.network = &client;

    listener = network_listen(&server, "127.0.0.1", 0U, 4, "smoke-listener", server_event,
                              &server_state, &port);
    if (listener == NULL) {
        return fail("listen", __LINE__);
    }
    if (port == 0U) {
        return fail("assigned port", __LINE__);
    }
    connection =
        network_connect(&client, "127.0.0.1", port, "smoke-client", client_event, &client_state);
    if (connection == NULL) {
        return fail("connect", __LINE__);
    }
    if (!connection_tcp_nodelay_enabled(connection)) {
        return fail("client TCP_NODELAY", __LINE__);
    }
    if (pkgtool_network_TCP_connection_set_owner_context(
            connection, &client_state) != 0 ||
        pkgtool_network_TCP_connection_owner_context(connection) !=
            &client_state ||
        pkgtool_network_TCP_connection_set_owner_context(
            connection, NULL) != 0) {
        return fail("connection owner context", __LINE__);
    }
    if (network_send(&client, connection, "ping", 4U, NULL) != 0) {
        return fail("send", __LINE__);
    }
    if (wait_for(&client_state, false) != 0) {
        return fail("wait for echo", __LINE__);
    }
    if (client_state.received_size != 4U || memcmp(client_state.received, "ping", 4U) != 0) {
        return fail("echo content", __LINE__);
    }
    pthread_mutex_lock(&server_state.mutex);
    if (server_state.connection == NULL ||
        connection_record_get_worker_slot(server_state.connection) != NULL ||
        !connection_record_get_reactor_owned(server_state.connection) ||
        !connection_tcp_nodelay_enabled(server_state.connection) ||
        thread_pool_get_leased_count(network_get_workers(&server)) != 0U) {
        pthread_mutex_unlock(&server_state.mutex);
        return fail("accepted connection reactor ownership", __LINE__);
    }
    pthread_mutex_unlock(&server_state.mutex);
    if (network_close_connection(&client, connection) != 0) {
        return fail("close client connection", __LINE__);
    }
    if (wait_for(&server_state, true) != 0) {
        return fail("wait for server disconnect", __LINE__);
    }

    pthread_mutex_lock(&server_state.mutex);
    connection = server_state.connection;
    {
        bool guarded = server_state.callback_close_rejected;
        pthread_mutex_unlock(&server_state.mutex);
        if (!guarded) {
            return fail("callback close guard", __LINE__);
        }
    }
    if (connection == NULL) {
        return fail("accepted connection", __LINE__);
    }
    if (network_close_connection(&server, connection) != 0) {
        return fail("close accepted connection", __LINE__);
    }
    if (network_close_listener(&server, listener) != 0) {
        return fail("close listener", __LINE__);
    }
    if (network_connection_count(&client) != 0U) {
        return fail("client count", __LINE__);
    }
    if (network_connection_count(&server) != 0U) {
        return fail("server count", __LINE__);
    }
    if (network_release(&client) != 0) {
        return fail("release client", __LINE__);
    }
    if (network_release(&server) != 0) {
        return fail("release server", __LINE__);
    }
    if (test_subsystem_interface() != 0) {
        return 1;
    }
    return 0;
}
