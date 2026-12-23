/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http_file_smoke.c
 * @brief Verifies slab, page-table, temporary-file and eviction semantics.
 */
#include <errno.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "http_file_page.h"
#include "http_file_pool.h"
#include "http_file_slab.h"
#include "http_memory_slab.h"
#include "http_slab_allocator.h"

/**
 * @brief Verifies shared free-list allocation and double-release rejection.
 *
 * @return 0 on success; non-zero test stage on failure.
 */
static int test_allocator(void) {
    struct http_slab_allocator allocator;
    uint32_t first;
    uint32_t second;
    uint32_t third;
    if (http_slab_allocator_init(&allocator, 3U) != 0)
        return 1;
    first = http_slab_allocator_block_allocate(&allocator);
    second = http_slab_allocator_block_allocate(&allocator);
    third = http_slab_allocator_block_allocate(&allocator);
    if (first != 0U || second != 1U || third != 2U ||
        http_slab_allocator_get_free_count(&allocator) != 0U ||
        http_slab_allocator_block_allocate(&allocator) !=
            HTTP_SLAB_BLOCK_NONE ||
        errno != ENOSPC ||
        http_slab_allocator_block_release(&allocator, second) != 0 ||
        http_slab_allocator_block_release(&allocator, second) == 0 ||
        http_slab_allocator_block_allocate(&allocator) != second) {
        (void)http_slab_allocator_release(&allocator);
        return 1;
    }
    return http_slab_allocator_release(&allocator) == 0 ? 0 : 1;
}

/**
 * @brief Verifies fixed-size memory block I/O and slab reuse.
 *
 * @return 0 on success; non-zero test stage on failure.
 */
static int test_memory_slab(void) {
    unsigned char input[64];
    unsigned char output[64];
    struct http_memory_slab slab;
    uint32_t block;
    size_t index;
    for (index = 0U; index < sizeof(input); ++index)
        input[index] = (unsigned char)index;
    if (http_memory_slab_init(&slab, sizeof(input), 2U) != 0)
        return 1;
    block = http_memory_slab_block_allocate(&slab);
    if (block == HTTP_SLAB_BLOCK_NONE ||
        http_memory_slab_block_write(&slab, block, input) != 0 ||
        http_memory_slab_block_read(&slab, block, output) != 0 ||
        memcmp(input, output, sizeof(input)) != 0 ||
        http_memory_slab_block_release(&slab, block) != 0 ||
        http_memory_slab_block_allocate(&slab) != block ||
        http_memory_slab_format(&slab) != 0 ||
        http_memory_slab_get_free_count(&slab) != 2U) {
        (void)http_memory_slab_release(&slab);
        return 1;
    }
    return http_memory_slab_release(&slab) == 0 ? 0 : 1;
}

/**
 * @brief Verifies anonymous temporary-file block I/O and slab reuse.
 *
 * @return 0 on success; non-zero test stage on failure.
 */
static int test_file_slab(void) {
    unsigned char input[64];
    unsigned char output[64];
    struct http_file_slab slab;
    uint32_t block;
    size_t index;
    for (index = 0U; index < sizeof(input); ++index)
        input[index] = (unsigned char)(255U - index);
    if (http_file_slab_init(&slab, "/tmp", sizeof(input), 2U) != 0)
        return 1;
    block = http_file_slab_block_allocate(&slab);
    if (block == HTTP_FILE_SLAB_BLOCK_NONE ||
        http_file_slab_block_write(&slab, block, input) != 0 ||
        http_file_slab_block_read(&slab, block, output) != 0 ||
        memcmp(input, output, sizeof(input)) != 0 ||
        http_file_slab_block_release(&slab, block) != 0 ||
        http_file_slab_block_allocate(&slab) != block ||
        http_file_slab_format(&slab) != 0 ||
        http_file_slab_get_free_count(&slab) != 2U) {
        (void)http_file_slab_release(&slab);
        return 1;
    }
    return http_file_slab_release(&slab) == 0 ? 0 : 1;
}

/**
 * @brief Verifies the fixed 32-bit page encoding.
 *
 * @return 0 on success; non-zero on failure.
 */
static int test_page_encoding(void) {
    struct http_file_page page;
    if (http_file_page_init(&page) != 0 ||
        http_file_page_set_target(
            &page, HTTP_FILE_PAGE_TYPE_BLOCK,
            HTTP_FILE_PAGE_LOCATION_FILE, 0x123456U) != 0 ||
        http_file_page_get_type(&page) != HTTP_FILE_PAGE_TYPE_BLOCK ||
        http_file_page_get_location(&page) != HTTP_FILE_PAGE_LOCATION_FILE ||
        http_file_page_get_block_index(&page) != 0x123456U ||
        http_file_page_set_target(
            &page, HTTP_FILE_PAGE_TYPE_TABLE,
            HTTP_FILE_PAGE_LOCATION_FILE, 1U) == 0)
        return 1;
    return http_file_page_clear(&page) == 0 &&
            http_file_page_get_encoded(&page) == 0U
        ? 0 : 1;
}

/**
 * @brief Verifies configurable table depth, sparse creation and capacity.
 *
 * @return 0 on success; non-zero test stage on failure.
 */
static int test_pool_addressing(void) {
    struct http_file_pool pool;
    struct http_file *file;
    unsigned char input[64];
    unsigned char output[64];
    struct http_file_page_table *root;
    if (http_file_pool_init_config(
            &pool, "/tmp", sizeof(input), 12U * sizeof(input),
            12U * sizeof(input), 3U) != 0)
        return 1;
    root = (struct http_file_page_table *)0x1;
    if (http_file_page_table_get_capacity(
            root, sizeof(input), 1U) != 16U ||
        http_file_page_table_get_capacity(
            root, sizeof(input), 2U) != 256U ||
        http_file_page_table_get_capacity(
            root, sizeof(input), 3U) != 4096U ||
        http_file_pool_set_memory_cache_size(&pool, 1U) == 0 ||
        http_file_pool_get_memory_cache_size(&pool) !=
            12U * sizeof(input)) {
        (void)http_file_pool_release(&pool);
        return 2;
    }
    file = http_file_pool_request_file(&pool, "Source_Ability_Chart");
    if (file == NULL) {
        (void)http_file_pool_release(&pool);
        return 3;
    }
    memset(input, 0, sizeof(input));
    if (http_file_get_root_table(file) != NULL ||
        http_file_pool_get_memory_free_count(&pool) != 12U ||
        http_file_write_block(file, 5U, input) != 0 ||
        http_file_get_root_table(file) != NULL ||
        http_file_pool_get_memory_free_count(&pool) != 12U ||
        http_file_get_size(file) != 6U * sizeof(input)) {
        (void)http_file_pool_release_file(&pool, file);
        (void)http_file_pool_release(&pool);
        return 4;
    }
    memset(input, 0x11, sizeof(input));
    if (http_file_write_block(file, 0U, input) != 0) {
        (void)http_file_pool_release_file(&pool, file);
        (void)http_file_pool_release(&pool);
        return 5;
    }
    memset(input, 0x22, sizeof(input));
    if (http_file_write_block(file, 256U, input) != 0) {
        (void)http_file_pool_release_file(&pool, file);
        (void)http_file_pool_release(&pool);
        return 6;
    }
    if (http_file_read_block(file, 0U, output) != 0 ||
        output[0] != 0x11U ||
        http_file_read_block(file, 256U, output) != 0 ||
        output[0] != 0x22U) {
        (void)http_file_pool_release_file(&pool, file);
        (void)http_file_pool_release(&pool);
        return 7;
    }
    memset(output, 0xa5, sizeof(output));
    if (http_file_read_block(file, 100U, output) != 0 ||
        output[0] != 0U || output[63] != 0U ||
        http_file_write_block(file, 4096U, input) == 0 ||
        errno != EFBIG ||
        http_file_get_resident_page_count(file) != 2U ||
        http_file_pool_request_file(&pool, "Source_Ability_Chart") != NULL ||
        errno != EEXIST ||
        http_file_pool_set_max_levels(&pool, 1U) == 0) {
        (void)http_file_pool_release_file(&pool, file);
        (void)http_file_pool_release(&pool);
        return 8;
    }
    if (http_file_flush(file) != 0 ||
        http_file_pool_release_file(&pool, file) != 0 ||
        http_file_pool_get_file_count(&pool) != 0U ||
        http_file_pool_get_memory_free_count(&pool) != 12U ||
        http_file_pool_get_file_free_count(&pool) != 12U) {
        (void)http_file_pool_release(&pool);
        return 9;
    }
    return http_file_pool_release(&pool) == 0 ? 0 : 10;
}

/**
 * @brief Verifies sparse 32 KiB byte I/O and lazy block allocation.
 *
 * @return 0 on success; non-zero test stage on failure.
 */
static int test_sparse_byte_io(void) {
    const size_t block_size = 8192U;
    struct http_file_pool pool;
    struct http_file *sparse;
    struct http_file *zero_file;
    struct http_file *short_file;
    unsigned char *first;
    unsigned char *last;
    unsigned char *middle;
    unsigned char short_output[12];
    unsigned char zero_input[1024];
    size_t count = 0U;
    size_t index;
    int result = 1;
    first = (unsigned char *)malloc(block_size);
    last = (unsigned char *)malloc(block_size);
    middle = (unsigned char *)malloc(2U * block_size);
    if (first == NULL || last == NULL || middle == NULL)
        goto cleanup;
    if (http_file_pool_init_config(
            &pool, "/tmp", block_size, 12U * block_size,
            12U * block_size, 3U) != 0)
        goto cleanup;
    sparse = http_file_pool_request_file(&pool, "sparse-32k");
    if (sparse == NULL)
        goto cleanup_pool;
    if (http_file_get_root_table(sparse) != NULL ||
        http_file_pool_get_memory_free_count(&pool) != 12U) {
        result = 2;
        goto cleanup_sparse;
    }
    memset(first, 0x11, block_size);
    memset(last, 0x22, block_size);
    if (http_file_write(
            sparse, 0U, first, block_size, &count) != 0 ||
        count != block_size ||
        http_file_get_size(sparse) != block_size ||
        http_file_get_root_table(sparse) == NULL) {
        result = 3;
        goto cleanup_sparse;
    }
    if (http_file_write(
            sparse, 24576U, last, block_size, &count) != 0 ||
        count != block_size ||
        http_file_get_size(sparse) != 32768U ||
        http_file_get_allocated_size(sparse) != 5U * block_size ||
        http_file_pool_get_memory_free_count(&pool) != 7U) {
        result = 4;
        goto cleanup_sparse;
    }
    if (http_file_read(
            sparse, 8192U, middle, 2U * block_size, &count) != 0 ||
        count != 2U * block_size)
        goto cleanup_sparse_zero;
    for (index = 0U; index < 2U * block_size; ++index) {
        if (middle[index] != 0U)
            goto cleanup_sparse_zero;
    }
    if (http_file_read(
            sparse, 0U, middle, block_size, &count) != 0 ||
        count != block_size || memcmp(first, middle, block_size) != 0 ||
        http_file_read(
            sparse, 24576U, middle, block_size, &count) != 0 ||
        count != block_size || memcmp(last, middle, block_size) != 0) {
        result = 5;
        goto cleanup_sparse;
    }

    zero_file = http_file_pool_request_file(&pool, "zero-only");
    if (zero_file == NULL)
        goto cleanup_sparse;
    memset(zero_input, 0, sizeof(zero_input));
    if (http_file_write(
            zero_file, 0U, zero_input, sizeof(zero_input), &count) != 0 ||
        count != sizeof(zero_input) ||
        http_file_get_size(zero_file) != sizeof(zero_input) ||
        http_file_get_allocated_size(zero_file) != 0U ||
        http_file_get_root_table(zero_file) != NULL ||
        http_file_pool_get_memory_free_count(&pool) != 7U) {
        result = 6;
        goto cleanup_zero;
    }

    short_file = http_file_pool_request_file(&pool, "short-write");
    if (short_file == NULL)
        goto cleanup_zero;
    if (http_file_write(
            short_file, 100U, "0123456789", 10U, &count) != 0 ||
        count != 10U ||
        http_file_get_size(short_file) != 110U ||
        http_file_read(
            short_file, 99U, short_output, sizeof(short_output),
            &count) != 0 ||
        count != 11U ||
        short_output[0] != 0U ||
        memcmp(short_output + 1U, "0123456789", 10U) != 0) {
        result = 7;
        goto cleanup_short;
    }
    if (http_file_pool_release_file(&pool, short_file) != 0) {
        short_file = NULL;
        result = 8;
        goto cleanup_zero;
    }
    short_file = NULL;
    if (http_file_pool_release_file(&pool, zero_file) != 0) {
        zero_file = NULL;
        result = 9;
        goto cleanup_sparse;
    }
    zero_file = NULL;
    if (http_file_pool_release_file(&pool, sparse) != 0) {
        sparse = NULL;
        result = 10;
        goto cleanup_pool;
    }
    sparse = NULL;
    if (http_file_pool_get_file_count(&pool) != 0U ||
        http_file_pool_get_memory_free_count(&pool) != 12U ||
        http_file_pool_get_file_free_count(&pool) != 12U) {
        result = 11;
        goto cleanup_pool;
    }
    result = http_file_pool_release(&pool) == 0 ? 0 : 12;
    goto cleanup;

cleanup_short:
    if (short_file != NULL)
        (void)http_file_pool_release_file(&pool, short_file);
cleanup_zero:
    if (zero_file != NULL)
        (void)http_file_pool_release_file(&pool, zero_file);
cleanup_sparse_zero:
cleanup_sparse:
    if (sparse != NULL)
        (void)http_file_pool_release_file(&pool, sparse);
cleanup_pool:
    (void)http_file_pool_release(&pool);
cleanup:
    free(middle);
    free(last);
    free(first);
    return result;
}

/**
 * @brief Verifies file fallback and table-triggered random eviction.
 *
 * @return 0 on success; non-zero test stage on failure.
 */
static int test_eviction(void) {
    struct http_file_pool pool;
    struct http_file *first;
    struct http_file *second;
    unsigned char first_data[64];
    unsigned char second_data[64];
    unsigned char output[64];
    if (http_file_pool_init_config(
            &pool, "/tmp", sizeof(first_data), 4U * sizeof(first_data),
            8U * sizeof(first_data), 2U) != 0)
        return 1;
    first = http_file_pool_request_file(&pool, "first");
    second = http_file_pool_request_file(&pool, "second");
    if (first == NULL || second == NULL ||
        http_file_get_root_table(first) != NULL ||
        http_file_get_root_table(second) != NULL ||
        http_file_pool_get_memory_free_count(&pool) != 4U)
        return 2;
    memset(first_data, 0x31, sizeof(first_data));
    if (http_file_write_block(first, 0U, first_data) != 0)
        return 3;
    memset(first_data, 0x32, sizeof(first_data));
    if (http_file_write_block(first, 1U, first_data) != 0 ||
        http_file_pool_get_memory_free_count(&pool) != 0U)
        return 4;
    memset(second_data, 0x41, sizeof(second_data));
    if (http_file_write_block(second, 0U, second_data) != 0 ||
        http_file_get_resident_page_count(first) != 0U ||
        http_file_get_resident_page_count(second) != 0U ||
        http_file_pool_get_memory_free_count(&pool) != 0U ||
        http_file_pool_get_file_free_count(&pool) != 5U)
        return 5;
    if (http_file_read_block(first, 0U, output) != 0 ||
        output[0] != 0x31U ||
        http_file_read_block(first, 1U, output) != 0 ||
        output[0] != 0x32U ||
        http_file_read_block(second, 0U, output) != 0 ||
        output[0] != 0x41U)
        return 6;
    if (http_file_pool_release_file(&pool, first) != 0 ||
        http_file_pool_release_file(&pool, second) != 0 ||
        http_file_pool_get_memory_free_count(&pool) != 4U ||
        http_file_pool_get_file_free_count(&pool) != 8U)
        return 7;
    return http_file_pool_release(&pool) == 0 ? 0 : 8;
}

/**
 * @brief Verifies explicit transactional MEMORY/FILE page swapping.
 *
 * @return 0 on success; non-zero test stage on failure.
 */
static int test_explicit_swap(void) {
    struct http_file_pool pool;
    struct http_file *file;
    struct http_file_page_table *leaf;
    struct http_file_page *page;
    unsigned char input[64];
    size_t leaf_index;
    if (http_file_pool_init_config(
            &pool, "/tmp", sizeof(input), 3U * sizeof(input),
            2U * sizeof(input), 2U) != 0)
        return 1;
    file = http_file_pool_request_file(&pool, "swap");
    if (file == NULL)
        return 2;
    memset(input, 0x55, sizeof(input));
    if (http_file_write_block(file, 0U, input) != 0 ||
        http_file_get_resident_page_count(file) != 1U ||
        http_file_pool_lock(&pool) != 0)
        return 3;
    if (http_file_page_table_lookup(
            http_file_get_root_table(file),
            http_file_pool_get_memory_slab(&pool),
            http_file_pool_get_block_size(&pool),
            http_file_pool_get_max_levels(&pool), 0U, 0,
            &leaf, &leaf_index) != 0) {
        (void)http_file_pool_unlock(&pool);
        return 4;
    }
    page = http_file_page_table_get_page(leaf, leaf_index);
    if (http_file_page_get_type(page) != HTTP_FILE_PAGE_TYPE_BLOCK ||
        http_file_page_get_location(page) != HTTP_FILE_PAGE_LOCATION_MEMORY ||
        http_file_page_swap_out(file, leaf, leaf_index) != 0 ||
        http_file_page_get_location(page) != HTTP_FILE_PAGE_LOCATION_FILE ||
        http_file_get_resident_page_count(file) != 0U ||
        http_file_page_swap_in(file, leaf, leaf_index) != 0 ||
        http_file_page_get_location(page) != HTTP_FILE_PAGE_LOCATION_MEMORY ||
        http_file_get_resident_page_count(file) != 1U) {
        (void)http_file_pool_unlock(&pool);
        return 5;
    }
    (void)http_file_pool_unlock(&pool);
    if (http_file_read_block(file, 0U, input) != 0 ||
        input[0] != 0x55U ||
        http_file_pool_release_file(&pool, file) != 0 ||
        http_file_pool_get_memory_free_count(&pool) != 3U ||
        http_file_pool_get_file_free_count(&pool) != 2U)
        return 6;
    return http_file_pool_release(&pool) == 0 ? 0 : 7;
}

/**
 * @brief Per-thread input for shared-pool concurrency verification.
 */
struct thread_case {
    struct http_file_pool *pool;
    unsigned int thread_index;
    int result;
};

/**
 * @brief Creates, writes, reads and releases files on a shared pool.
 *
 * @param argument Thread case.
 * @return NULL after storing the first failed stage in the case.
 */
static void *thread_case_run(void *argument) {
    struct thread_case *test = (struct thread_case *)argument;
    unsigned char input[64];
    unsigned char output[64];
    unsigned int iteration;
    for (iteration = 0U; iteration < 200U; ++iteration) {
        char name[64];
        struct http_file *file;
        (void)snprintf(
            name, sizeof(name), "thread-%u-file-%u",
            test->thread_index, iteration);
        file = http_file_pool_request_file(test->pool, name);
        if (file == NULL) {
            test->result = 1;
            return NULL;
        }
        memset(input, (int)(test->thread_index + 1U), sizeof(input));
        if (http_file_write_block(file, 0U, input) != 0) {
            test->result = 2;
            (void)http_file_pool_release_file(test->pool, file);
            return NULL;
        }
        memset(input, (int)(test->thread_index + 0x41U), sizeof(input));
        if (http_file_write_block(file, 1U, input) != 0 ||
            http_file_read_block(file, 0U, output) != 0 ||
            output[0] != (unsigned char)(test->thread_index + 1U) ||
            http_file_read_block(file, 1U, output) != 0 ||
            output[0] != (unsigned char)(test->thread_index + 0x41U)) {
            test->result = 3;
            (void)http_file_pool_release_file(test->pool, file);
            return NULL;
        }
        if (http_file_pool_release_file(test->pool, file) != 0) {
            test->result = 4;
            return NULL;
        }
    }
    return NULL;
}

/**
 * @brief Verifies concurrent file creation and block I/O on one pool.
 *
 * @return 0 on success; non-zero test stage on failure.
 */
static int test_concurrent_pool(void) {
    struct http_file_pool pool;
    struct thread_case cases[4];
    pthread_t threads[4];
    size_t index;
    int result = 0;
    if (http_file_pool_init_config(
            &pool, "/tmp", 64U, 64U * 64U, 32U * 64U, 2U) != 0)
        return 1;
    for (index = 0U; index < 4U; ++index) {
        cases[index].pool = &pool;
        cases[index].thread_index = (unsigned int)index;
        cases[index].result = 0;
        if (pthread_create(
                &threads[index], NULL, thread_case_run,
                &cases[index]) != 0) {
            result = 2;
            break;
        }
    }
    while (index > 0U) {
        --index;
        if (index < 4U && threads[index] != 0)
            (void)pthread_join(threads[index], NULL);
    }
    if (result == 0) {
        for (index = 0U; index < 4U; ++index) {
            if (cases[index].result != 0) {
                result = 3;
                break;
            }
        }
    }
    if (result == 0 &&
        (http_file_pool_get_file_count(&pool) != 0U ||
         http_file_pool_get_memory_free_count(&pool) != 64U ||
         http_file_pool_get_file_free_count(&pool) != 32U))
        result = 4;
    if (http_file_pool_release(&pool) != 0 && result == 0)
        result = 5;
    return result;
}

/**
 * @brief Verifies a broad fixed-block pattern across sparse page tables.
 *
 * @return 0 on success; non-zero test stage on failure.
 */
static int test_randomized_blocks(void) {
    struct http_file_pool pool;
    struct http_file *files[2];
    unsigned char expected[2][64][64];
    unsigned char data[64];
    unsigned char output[64];
    uint32_t random_state = UINT32_C(0x51f15e5d);
    unsigned int operation;
    unsigned int file_index;
    unsigned int block_index;
    if (http_file_pool_init_config(
            &pool, "/tmp", 64U, 20U * 64U, 256U * 64U, 2U) != 0)
        return 1;
    files[0] = http_file_pool_request_file(&pool, "random-a");
    files[1] = http_file_pool_request_file(&pool, "random-b");
    if (files[0] == NULL || files[1] == NULL)
        return 2;
    memset(expected, 0, sizeof(expected));
    for (file_index = 0U; file_index < 2U; ++file_index) {
        for (block_index = 0U; block_index < 64U; ++block_index) {
            memset(
                data, (int)(file_index * 64U + block_index + 1U),
                sizeof(data));
            memcpy(expected[file_index][block_index], data, sizeof(data));
            if (http_file_write_block(
                    files[file_index], block_index, data) != 0)
                return 3;
        }
    }
    for (operation = 0U; operation < 300U; ++operation) {
        random_state = random_state * UINT32_C(1664525) +
            UINT32_C(1013904223);
        file_index = random_state % 2U;
        random_state = random_state * UINT32_C(1664525) +
            UINT32_C(1013904223);
        block_index = random_state % 64U;
        memset(data, (int)(operation + 0x80U), sizeof(data));
        if (http_file_write_block(
                files[file_index], block_index, data) != 0)
            return 4;
        memcpy(expected[file_index][block_index], data, sizeof(data));
    }
    for (file_index = 0U; file_index < 2U; ++file_index) {
        for (block_index = 0U; block_index < 64U; ++block_index) {
            if (http_file_read_block(
                    files[file_index], block_index, output) != 0 ||
                memcmp(
                    output, expected[file_index][block_index],
                    sizeof(output)) != 0)
                return 5;
        }
    }
    if (http_file_pool_release_file(&pool, files[0]) != 0 ||
        http_file_pool_release_file(&pool, files[1]) != 0 ||
        http_file_pool_get_memory_free_count(&pool) != 20U ||
        http_file_pool_get_file_free_count(&pool) != 256U)
        return 6;
    return http_file_pool_release(&pool) == 0 ? 0 : 7;
}

/**
 * @brief Runs all temporary-cache foundation checks.
 *
 * @return 0 when every test passes; non-zero on the first failed group.
 */
int main(void) {
    int result;
    if (test_allocator() != 0) {
        fprintf(stderr, "slab allocator test failed\n");
        return 1;
    }
    if (test_memory_slab() != 0) {
        fprintf(stderr, "memory slab test failed\n");
        return 1;
    }
    if (test_file_slab() != 0) {
        fprintf(stderr, "file slab test failed\n");
        return 1;
    }
    if (test_page_encoding() != 0) {
        fprintf(stderr, "page encoding test failed\n");
        return 1;
    }
    result = test_pool_addressing();
    if (result != 0) {
        fprintf(stderr, "pool addressing test failed: %d\n", result);
        return 1;
    }
    result = test_sparse_byte_io();
    if (result != 0) {
        fprintf(stderr, "sparse byte I/O test failed: %d\n", result);
        return 1;
    }
    result = test_eviction();
    if (result != 0) {
        fprintf(stderr, "eviction test failed: %d\n", result);
        return 1;
    }
    result = test_explicit_swap();
    if (result != 0) {
        fprintf(stderr, "explicit swap test failed: %d\n", result);
        return 1;
    }
    result = test_concurrent_pool();
    if (result != 0) {
        fprintf(stderr, "concurrent pool test failed: %d\n", result);
        return 1;
    }
    result = test_randomized_blocks();
    if (result != 0) {
        fprintf(stderr, "randomized block test failed: %d\n", result);
        return 1;
    }
    return 0;
}
