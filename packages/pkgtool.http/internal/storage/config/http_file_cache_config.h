/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http_file_cache_config.h
 * @brief Supplies compile-time defaults for the temporary HTTP file cache.
 */
#ifndef HTTP_FILE_CACHE_CONFIG_H
#define HTTP_FILE_CACHE_CONFIG_H

#define CONFIG_PKGTOOL_HTTP_FILE_DEFAULT_SHARD_SIZE 8192U
#define CONFIG_PKGTOOL_HTTP_FILE_DEFAULT_MEMORY_CACHE_SIZE (16U * 1024U * 1024U)
#define CONFIG_PKGTOOL_HTTP_FILE_DEFAULT_DISK_CACHE_SIZE (256U * 1024U * 1024U)
#define CONFIG_PKGTOOL_HTTP_FILE_DEFAULT_DIRECTORY "/tmp"
#define CONFIG_PKGTOOL_HTTP_FILE_MAX_FILES 1024U
#define CONFIG_PKGTOOL_HTTP_FILE_NAME_CAPACITY 255U
#define CONFIG_PKGTOOL_HTTP_FILE_DIRECTORY_CAPACITY 1024U
#define CONFIG_PKGTOOL_HTTP_FILE_DEFAULT_TABLE_LEVELS 3U
#define CONFIG_PKGTOOL_HTTP_FILE_MAX_TABLE_LEVELS 8U

#if CONFIG_PKGTOOL_HTTP_FILE_DEFAULT_SHARD_SIZE < 64U
#error "CONFIG_PKGTOOL_HTTP_FILE_DEFAULT_SHARD_SIZE must be at least 64"
#endif

#if CONFIG_PKGTOOL_HTTP_FILE_DEFAULT_TABLE_LEVELS < 1U || \
    CONFIG_PKGTOOL_HTTP_FILE_DEFAULT_TABLE_LEVELS > \
        CONFIG_PKGTOOL_HTTP_FILE_MAX_TABLE_LEVELS
#error "The default page-table level count is outside the supported range"
#endif

#if CONFIG_PKGTOOL_HTTP_FILE_MAX_TABLE_LEVELS > 8U
#error "The page-table traversal stack is limited to eight levels"
#endif

#if CONFIG_PKGTOOL_HTTP_FILE_MAX_FILES == 0U
#error "CONFIG_PKGTOOL_HTTP_FILE_MAX_FILES must be greater than zero"
#endif

#endif
