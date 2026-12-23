/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http_file_header_order_smoke.c
 * @brief Verifies the mutually dependent public file headers compile file-first.
 */
#include "http_file.h"
#include "http_file_pool.h"

/**
 * @brief References both public object families after file-first inclusion.
 *
 * @return 0.
 */
int main(void) {
    struct http_file_pool *pool = NULL;
    struct http_file *file = NULL;
    return http_file_pool_get_max_files(pool) == 0U &&
            http_file_get_size(file) == 0U
        ? 0 : 1;
}
