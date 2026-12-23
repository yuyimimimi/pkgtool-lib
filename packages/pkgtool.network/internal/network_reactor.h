/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file network_reactor.h
 * @brief Defines one epoll-backed TCP listener/accepted-connection reactor.
 * @note The reactor owns its epoll/eventfd handles and borrowed network pointer.
 */
#ifndef NETWORK_REACTOR_H
#define NETWORK_REACTOR_H

#include <pthread.h>
#include <stdatomic.h>
#include <stddef.h>
#include <string.h>

struct network;

struct network_reactor {
    struct network *owner;
    pthread_t thread;
    int epoll_fd;
    int wake_fd;
    _Atomic int running;
    int thread_started;
    int bound_cpu;
};

/**
 * @brief Initializes one reactor with closed descriptors.
 *
 * @param this Reactor storage; must not be NULL.
 * @param owner Network manager; must not be NULL.
 * @return 0 on success; -1 for invalid input.
 */
static inline int network_reactor_init(struct network_reactor *this,
                                       struct network *owner) {
    if (this == NULL || owner == NULL)
        return -1;
    memset(this, 0, sizeof(*this));
    this->owner = owner;
    this->epoll_fd = -1;
    this->wake_fd = -1;
    this->bound_cpu = -1;
    return 0;
}

/**
 * @brief Releases reactor object fields after its thread has stopped.
 *
 * @param this Reactor; must not be NULL.
 * @return 0 on success; -1 for invalid input.
 *
 * @note File-descriptor close is performed by the network event-loop owner.
 */
static inline int network_reactor_release(struct network_reactor *this) {
    if (this == NULL)
        return -1;
    memset(this, 0, sizeof(*this));
    this->epoll_fd = -1;
    this->wake_fd = -1;
    this->bound_cpu = -1;
    return 0;
}

/** @brief Reads reactor owner. @param this Reactor. @return Network. */
static inline struct network *network_reactor_get_owner(
    const struct network_reactor *this) {
    return this == NULL ? NULL : this->owner;
}

/** @brief Reads epoll descriptor. @param this Reactor. @return Descriptor. */
static inline int network_reactor_get_epoll_fd(
    const struct network_reactor *this) {
    return this == NULL ? -1 : this->epoll_fd;
}

/** @brief Sets epoll descriptor. @param this Reactor. @param value FD. @return 0/-1. */
static inline int network_reactor_set_epoll_fd(
    struct network_reactor *this, int value) {
    if (this == NULL)
        return -1;
    this->epoll_fd = value;
    return 0;
}

/** @brief Reads wake descriptor. @param this Reactor. @return Descriptor. */
static inline int network_reactor_get_wake_fd(
    const struct network_reactor *this) {
    return this == NULL ? -1 : this->wake_fd;
}

/** @brief Sets wake descriptor. @param this Reactor. @param value FD. @return 0/-1. */
static inline int network_reactor_set_wake_fd(
    struct network_reactor *this, int value) {
    if (this == NULL)
        return -1;
    this->wake_fd = value;
    return 0;
}

/** @brief Reads reactor running flag. @param this Reactor. @return Flag. */
static inline int network_reactor_get_running(
    const struct network_reactor *this) {
    return this == NULL ? 0 : atomic_load(&this->running);
}

/** @brief Sets reactor running flag. @param this Reactor. @param value Flag. @return 0/-1. */
static inline int network_reactor_set_running(
    struct network_reactor *this, int value) {
    if (this == NULL)
        return -1;
    atomic_store(&this->running, value != 0);
    return 0;
}

/** @brief Reads reactor thread-started flag. @param this Reactor. @return Flag. */
static inline int network_reactor_get_thread_started(
    const struct network_reactor *this) {
    return this == NULL ? 0 : this->thread_started;
}

/** @brief Sets reactor thread-started flag. @param this Reactor. @param value Flag. @return 0/-1. */
static inline int network_reactor_set_thread_started(
    struct network_reactor *this, int value) {
    if (this == NULL)
        return -1;
    this->thread_started = value != 0;
    return 0;
}

/** @brief Reads reactor thread handle. @param this Reactor. @return Thread. */
static inline pthread_t network_reactor_get_thread(
    const struct network_reactor *this) {
    return this == NULL ? pthread_self() : this->thread;
}

/** @brief Sets reactor thread handle. @param this Reactor. @param value Thread. @return 0/-1. */
static inline int network_reactor_set_thread(
    struct network_reactor *this, pthread_t value) {
    if (this == NULL)
        return -1;
    this->thread = value;
    return 0;
}

/** @brief Reads reactor affinity. @param this Reactor. @return CPU or -1. */
static inline int network_reactor_get_bound_cpu(
    const struct network_reactor *this) {
    return this == NULL ? -1 : this->bound_cpu;
}

/** @brief Sets reactor affinity. @param this Reactor. @param cpu CPU. @return 0/-1. */
static inline int network_reactor_set_bound_cpu(
    struct network_reactor *this, int cpu) {
    if (this == NULL)
        return -1;
    this->bound_cpu = cpu;
    return 0;
}

#endif
