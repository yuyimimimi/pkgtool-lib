/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file https_server_smoke.c
 * @brief Verifies one real TLS 1.2+ HTTPS request over the public server and connection ports.
 * @note Merged-package test with a temporary self-signed certificate per process.
 */
#define _POSIX_C_SOURCE 200809L

#include <arpa/inet.h>
#include <errno.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#include <openssl/err.h>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/rsa.h>
#include <openssl/ssl.h>
#include <openssl/x509.h>
#include <openssl/x509v3.h>

#include "http_server.h"
#include "pkgtool_network_port_0.1.0.h"

/**
 * @brief Prints a failing test stage.
 *
 * @param message Stage description.
 * @param line Source line.
 *
 * @return Always returns 1.
 *
 * @note Keeps smoke failures actionable.
 */
static int fail(const char *message, int line) {
    fprintf(stderr, "https_server_smoke:%d: %s\n", line, message);
    return 1;
}

/**
 * @brief Adds one certificate extension.
 *
 * @param certificate Target certificate.
 * @param name OpenSSL extension name.
 * @param value OpenSSL extension value.
 *
 * @return Returns 0 on success; -1 on failure.
 *
 * @note Used for SAN, basic constraints and server key usage.
 */
static int add_extension(X509 *certificate, int name, const char *value) {
    X509_EXTENSION *extension = X509V3_EXT_conf_nid(NULL, NULL, name, value);
    int result;
    if (extension == NULL)
        return -1;
    result = X509_add_ext(certificate, extension, -1) == 1 ? 0 : -1;
    X509_EXTENSION_free(extension);
    return result;
}

/**
 * @brief Writes one private key as PEM.
 *
 * @param path Destination path.
 * @param key Private key.
 *
 * @return Returns 0 on success; -1 on failure.
 *
 * @note The file was pre-created with restrictive mkstemp permissions.
 */
static int write_private_key(const char *path, EVP_PKEY *key) {
    FILE *file = fopen(path, "wb");
    int result;
    if (file == NULL)
        return -1;
    result = PEM_write_PrivateKey(file, key, NULL, NULL, 0, NULL, NULL) == 1 ? 0 : -1;
    if (fclose(file) != 0)
        result = -1;
    return result;
}

/**
 * @brief Writes one certificate as PEM.
 *
 * @param path Destination path.
 * @param certificate Certificate.
 *
 * @return Returns 0 on success; -1 on failure.
 *
 * @note The file was pre-created with restrictive mkstemp permissions.
 */
static int write_certificate(const char *path, X509 *certificate) {
    FILE *file = fopen(path, "wb");
    int result;
    if (file == NULL)
        return -1;
    result = PEM_write_X509(file, certificate) == 1 ? 0 : -1;
    if (fclose(file) != 0)
        result = -1;
    return result;
}

/**
 * @brief Generates one temporary self-signed localhost certificate and key.
 *
 * @param certificate_path Pre-created certificate path.
 * @param private_key_path Pre-created private-key path.
 *
 * @return Returns 0 on success; -1 on failure.
 *
 * @note Covers localhost DNS and 127.0.0.1 IP SANs.
 */
static int generate_certificate(const char *certificate_path, const char *private_key_path) {
    EVP_PKEY_CTX *key_context = NULL;
    EVP_PKEY *key = NULL;
    X509 *certificate = NULL;
    X509_NAME *subject;
    int result = -1;

    key_context = EVP_PKEY_CTX_new_id(EVP_PKEY_RSA, NULL);
    if (key_context == NULL || EVP_PKEY_keygen_init(key_context) <= 0 ||
        EVP_PKEY_CTX_set_rsa_keygen_bits(key_context, 2048) <= 0 ||
        EVP_PKEY_keygen(key_context, &key) <= 0) {
        goto cleanup;
    }
    certificate = X509_new();
    if (certificate == NULL || X509_set_version(certificate, 2L) != 1 ||
        ASN1_INTEGER_set(X509_get_serialNumber(certificate), 1L) != 1 ||
        X509_gmtime_adj(X509_getm_notBefore(certificate), 0L) == NULL ||
        X509_gmtime_adj(X509_getm_notAfter(certificate), 86400L) == NULL ||
        X509_set_pubkey(certificate, key) != 1) {
        goto cleanup;
    }
    subject = X509_get_subject_name(certificate);
    if (subject == NULL ||
        X509_NAME_add_entry_by_txt(subject, "CN", MBSTRING_ASC, (const unsigned char *)"localhost",
                                   -1, -1, 0) != 1 ||
        X509_set_issuer_name(certificate, subject) != 1 ||
        add_extension(certificate, NID_basic_constraints, "critical,CA:FALSE") != 0 ||
        add_extension(certificate, NID_key_usage, "critical,digitalSignature,keyEncipherment") !=
            0 ||
        add_extension(certificate, NID_ext_key_usage, "serverAuth") != 0 ||
        add_extension(certificate, NID_subject_alt_name, "DNS:localhost,IP:127.0.0.1") != 0 ||
        X509_sign(certificate, key, EVP_sha256()) <= 0 ||
        write_private_key(private_key_path, key) != 0 ||
        write_certificate(certificate_path, certificate) != 0) {
        goto cleanup;
    }
    result = 0;

cleanup:
    X509_free(certificate);
    EVP_PKEY_free(key);
    EVP_PKEY_CTX_free(key_context);
    return result;
}

/**
 * @brief Opens a loopback client socket.
 *
 * @param port Destination port.
 *
 * @return Connected socket or -1.
 *
 * @note Applies a two-second receive timeout.
 */
static int connect_client(uint16_t port) {
    struct sockaddr_in address;
    struct timeval timeout = {2, 0};
    int socket_handle = socket(AF_INET, SOCK_STREAM, 0);
    if (socket_handle < 0)
        return -1;
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(0x7f000001U);
    if (connect(socket_handle, (const struct sockaddr *)&address, sizeof(address)) != 0) {
        (void)close(socket_handle);
        return -1;
    }
    (void)setsockopt(socket_handle, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
    (void)setsockopt(socket_handle, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
    return socket_handle;
}

/**
 * @brief Finds one bounded byte sequence.
 *
 * @param data Buffer.
 * @param size Buffer size.
 * @param needle Needle.
 * @param needle_size Needle size.
 *
 * @return Match offset or SIZE_MAX.
 *
 * @note Linear bounded search.
 */
static size_t find_bytes(const unsigned char *data, size_t size, const char *needle,
                         size_t needle_size) {
    size_t index;
    if (needle_size == 0U || size < needle_size)
        return SIZE_MAX;
    for (index = 0U; index + needle_size <= size; ++index) {
        if (memcmp(data + index, needle, needle_size) == 0)
            return index;
    }
    return SIZE_MAX;
}

/**
 * @brief Parses response Content-Length.
 *
 * @param header Header bytes.
 * @param size Header size.
 * @param body_size Output size.
 *
 * @return Returns 0 on success; -1 on failure.
 *
 * @note Case-insensitive prefix.
 */
static int parse_content_length(const unsigned char *header, size_t size, size_t *body_size) {
    static const char name[] = "content-length:";
    size_t index;
    *body_size = 0U;
    for (index = 0U; index + sizeof(name) - 1U <= size; ++index) {
        char number[32];
        char *end = NULL;
        size_t cursor;
        size_t length = 0U;
        bool match = true;
        size_t offset;
        for (offset = 0U; offset < sizeof(name) - 1U; ++offset) {
            unsigned char value = header[index + offset];
            if (value >= 'A' && value <= 'Z')
                value = (unsigned char)(value - 'A' + 'a');
            if (value != (unsigned char)name[offset]) {
                match = false;
                break;
            }
        }
        if (!match)
            continue;
        cursor = index + sizeof(name) - 1U;
        while (cursor < size && (header[cursor] == ' ' || header[cursor] == '\t'))
            ++cursor;
        while (cursor < size && header[cursor] >= '0' && header[cursor] <= '9' &&
               length + 1U < sizeof(number)) {
            number[length++] = (char)header[cursor++];
        }
        number[length] = '\0';
        if (length == 0U)
            return -1;
        *body_size = (size_t)strtoul(number, &end, 10);
        return end != number ? 0 : -1;
    }
    return -1;
}

/**
 * @brief Handles GET /secure.
 *
 * @param context Unused context.
 * @param exchange HTTPS exchange.
 *
 * @return No return value.
 *
 * @note Returns a fixed plaintext body to prove decrypted routing.
 */
static void secure_hook(void *context, struct http_exchange *exchange) {
    static const char body[] = "secure";
    (void)context;
    (void)http_exchange_set_response(exchange, 200, "text/plain", body,
                                                    sizeof(body) - 1U);
}

/**
 * @brief Waits for active HTTPS exchanges to close.
 *
 * @param server Server handle.
 *
 * @return Returns 0 when idle; -1 on timeout.
 *
 * @note Waits up to about two seconds.
 */
static int wait_for_idle(struct http_server *server) {
    struct timespec delay = {0, 10000000L};
    size_t attempt;
    for (attempt = 0U; attempt < 200U; ++attempt) {
        if (http_server_get_exchange_count(server) == 0U)
            return 0;
        (void)nanosleep(&delay, NULL);
    }
    return -1;
}

/**
 * @brief Reads one Content-Length framed HTTPS response.
 *
 * @param ssl Connected TLS client.
 * @param response Response buffer.
 * @param capacity Buffer capacity.
 * @param header_size Output header bytes.
 * @param body_size Output body bytes.
 * @return 0 on success; -1 on failure.
 */
static int read_secure_response(
    SSL *ssl, unsigned char *response, size_t capacity,
    size_t *header_size, size_t *body_size) {
    size_t received = 0U;
    size_t header_end;
    if (ssl == NULL || response == NULL || header_size == NULL ||
        body_size == NULL || capacity == 0U)
        return -1;
    *header_size = 0U;
    *body_size = 0U;
    while (received < capacity) {
        int size = SSL_read(
            ssl, response + received, (int)(capacity - received));
        if (size <= 0)
            return -1;
        received += (size_t)size;
        header_end = find_bytes(response, received, "\r\n\r\n", 4U);
        if (header_end == SIZE_MAX)
            continue;
        *header_size = header_end + 4U;
        if (parse_content_length(
                response, *header_size, body_size) != 0 ||
            *header_size + *body_size > capacity)
            return -1;
        if (received >= *header_size + *body_size)
            return 0;
    }
    return -1;
}

/**
 * @brief Performs two sequential verified TLS requests on one connection.
 *
 * @param port HTTPS port.
 *
 * @return Returns 0 on success; -1 on failure.
 *
 * @note Uses a fresh TLS client context and loopback TCP connection.
 */
static int request_secure(uint16_t port) {
    static const unsigned char alpn_http11[] = "\x08http/1.1";
    static const char request[] = "GET /secure HTTP/1.1\r\nHost: localhost\r\n\r\n";
    static const char close_request[] =
        "GET /secure HTTP/1.1\r\n"
        "Host: localhost\r\n"
        "Connection: close\r\n\r\n";
    unsigned char response[2048];
    size_t header_size = 0U;
    size_t body_size = 0U;
    const char *version;
    const unsigned char *selected_alpn = NULL;
    unsigned int selected_alpn_length = 0U;
    SSL_CTX *context = NULL;
    SSL *ssl = NULL;
    int client = -1;
    int result = -1;
    int status = 0;
    const char *stage = "connect";

    client = connect_client(port);
    context = SSL_CTX_new(TLS_client_method());
    if (client < 0 || context == NULL ||
        SSL_CTX_set_min_proto_version(context, TLS1_2_VERSION) != 1 ||
        SSL_CTX_set_alpn_protos(
            context, alpn_http11,
            sizeof(alpn_http11) - 1U) != 0) {
        goto cleanup;
    }
    stage = "client setup";
    SSL_CTX_set_verify(context, SSL_VERIFY_NONE, NULL);
    ssl = SSL_new(context);
    if (ssl == NULL || SSL_set_fd(ssl, client) != 1 || SSL_connect(ssl) != 1 ||
        SSL_write(ssl, request, (int)(sizeof(request) - 1U)) != (int)(sizeof(request) - 1U)) {
        goto cleanup;
    }
    stage = "TLS version";
    version = SSL_get_version(ssl);
    SSL_get0_alpn_selected(
        ssl, &selected_alpn, &selected_alpn_length);
    if (version == NULL ||
        (strcmp(version, "TLSv1.2") != 0 &&
         strcmp(version, "TLSv1.3") != 0) ||
        selected_alpn_length != 8U ||
        memcmp(selected_alpn, "http/1.1", 8U) != 0) {
        goto cleanup;
    }
    stage = "response read";
    if (read_secure_response(
            ssl, response, sizeof(response),
            &header_size, &body_size) != 0)
        goto cleanup;
    stage = "response validation";
    if (sscanf((const char *)response, "HTTP/1.1 %d", &status) != 1 || status != 200 ||
        body_size != 6U || memcmp(response + header_size, "secure", 6U) != 0 ||
        find_bytes(
            response, header_size, "Connection: keep-alive\r\n", 24U) ==
            SIZE_MAX) {
        goto cleanup;
    }
    stage = "keep-alive second request";
    if (SSL_write(
            ssl, close_request,
            (int)(sizeof(close_request) - 1U)) !=
            (int)(sizeof(close_request) - 1U) ||
        read_secure_response(
            ssl, response, sizeof(response),
            &header_size, &body_size) != 0 ||
        sscanf((const char *)response, "HTTP/1.1 %d", &status) != 1 ||
        status != 200 || body_size != 6U ||
        memcmp(response + header_size, "secure", 6U) != 0 ||
        find_bytes(
            response, header_size, "Connection: close\r\n", 19U) ==
            SIZE_MAX)
        goto cleanup;
    result = 0;

cleanup:
    if (result != 0) {
        fprintf(stderr, "secure request stage: %s\n", stage);
        ERR_print_errors_fp(stderr);
    }
    if (ssl != NULL) {
        (void)SSL_shutdown(ssl);
        SSL_free(ssl);
    }
    SSL_CTX_free(context);
    if (client >= 0)
        (void)close(client);
    return result;
}

/**
 * @brief Verifies that plaintext sent to a TLS listener fails closed quickly.
 *
 * @param port TLS listener port.
 * @return 0 when invalid plaintext clients observe EOF; 1 otherwise.
 *
 * @note TLS alert bytes may precede EOF, so the helper drains until close.
 */
static int request_plaintext_to_tls(uint16_t port) {
    static const char request[] =
        "GET /secure HTTP/1.1\r\nHost: localhost\r\n\r\n";
    struct sockaddr_in address;
    char buffer[512];
    int socket_handle;
    int attempts;
    memset(&address, 0, sizeof(address));
    socket_handle = socket(AF_INET, SOCK_STREAM, 0);
    if (socket_handle < 0)
        return 1;
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(0x7f000001U);
    if (connect(
            socket_handle, (const struct sockaddr *)&address,
            sizeof(address)) != 0 ||
        send(
            socket_handle, request, sizeof(request) - 1U,
            MSG_NOSIGNAL) != (ssize_t)(sizeof(request) - 1U)) {
        (void)close(socket_handle);
        return 1;
    }
    for (attempts = 0; attempts < 20; ++attempts) {
        struct pollfd descriptor = {socket_handle, POLLIN, 0};
        int ready = poll(&descriptor, 1U, 100);
        if (ready < 0 && errno == EINTR)
            continue;
        if (ready < 0)
            break;
        if (ready == 0)
            continue;
        if (recv(socket_handle, buffer, sizeof(buffer), 0) <= 0) {
            (void)close(socket_handle);
            return 0;
        }
    }
    (void)close(socket_handle);
    return 1;
}

/**
 * @brief Verifies that an h2-only ALPN client fails while h2 is unsupported.
 *
 * @param port TLS listener port.
 * @return 0 when the TLS handshake fails as required; 1 otherwise.
 */
static int request_h2_only_alpn(uint16_t port) {
    static const unsigned char alpn_h2[] = "\x02h2";
    SSL_CTX *context;
    SSL *ssl;
    int client = connect_client(port);
    int result = 1;
    if (client < 0)
        return 1;
    context = SSL_CTX_new(TLS_client_method());
    if (context == NULL)
        goto cleanup_client;
    SSL_CTX_set_verify(context, SSL_VERIFY_NONE, NULL);
    if (SSL_CTX_set_min_proto_version(
            context, TLS1_2_VERSION) != 1 ||
        SSL_CTX_set_alpn_protos(
            context, alpn_h2, sizeof(alpn_h2) - 1U) != 0)
        goto cleanup_context;
    ssl = SSL_new(context);
    if (ssl == NULL)
        goto cleanup_context;
    if (SSL_set_fd(ssl, client) == 1)
        result = SSL_connect(ssl) <= 0 ? 0 : 1;
    SSL_free(ssl);

cleanup_context:
    SSL_CTX_free(context);
cleanup_client:
    (void)close(client);
    ERR_clear_error();
    return result;
}

/**
 * @brief Verifies h2+http/1.1 clients negotiate the supported fallback.
 *
 * @param port TLS listener port.
 * @return 0 when http/1.1 is selected; 1 otherwise.
 */
static int request_mixed_alpn(uint16_t port) {
    static const unsigned char protocols[] =
        "\x02h2\x08http/1.1";
    const unsigned char *selected = NULL;
    unsigned int selected_length = 0U;
    SSL_CTX *context;
    SSL *ssl;
    int client = connect_client(port);
    int result = 1;
    if (client < 0)
        return 1;
    context = SSL_CTX_new(TLS_client_method());
    if (context == NULL)
        goto cleanup_client;
    SSL_CTX_set_verify(context, SSL_VERIFY_NONE, NULL);
    if (SSL_CTX_set_min_proto_version(
            context, TLS1_2_VERSION) != 1 ||
        SSL_CTX_set_alpn_protos(
            context, protocols, sizeof(protocols) - 1U) != 0)
        goto cleanup_context;
    ssl = SSL_new(context);
    if (ssl == NULL)
        goto cleanup_context;
    if (SSL_set_fd(ssl, client) == 1 && SSL_connect(ssl) == 1) {
        SSL_get0_alpn_selected(
            ssl, &selected, &selected_length);
        if (selected_length == 8U &&
            memcmp(selected, "http/1.1", 8U) == 0)
            result = 0;
    }
    SSL_free(ssl);

cleanup_context:
    SSL_CTX_free(context);
cleanup_client:
    (void)close(client);
    ERR_clear_error();
    return result;
}

struct secure_job {
    uint16_t port;
    int result;
};

/**
 * @brief Runs one concurrent HTTPS request.
 *
 * @param argument Secure job.
 *
 * @return Always returns NULL.
 *
 * @note The HTTP server owns all synchronization between TLS sessions.
 */
static void *secure_job_run(void *argument) {
    struct secure_job *job = argument;
    job->result = request_secure(job->port);
    return NULL;
}

/**
 * @brief Runs the real-loopback HTTPS smoke.
 *
 * @return Returns 0 on success; 1 on failure.
 *
 * @note Network and HTTP subsystem initialization precede certificate loading.
 */
int main(void) {
    char certificate_path[] = "/tmp/pkgtool-https-cert-XXXXXX";
    char private_key_path[] = "/tmp/pkgtool-https-key-XXXXXX";
    struct secure_job jobs[4];
    pthread_t threads[4];
    size_t created_threads = 0U;
    size_t index;
    bool concurrent_failed = false;
    struct http_server server_storage;
    struct http_server invalid_server_storage;
    struct http_server *server = &server_storage;
    struct http_server *invalid_server = &invalid_server_storage;
    struct http_route *connection;
    uint16_t port = 0U;
    int certificate_fd = -1;
    int key_fd = -1;
    int exit_code = 1;
    int server_initialized = 0;
    int invalid_server_initialized = 0;

    (void)signal(SIGPIPE, SIG_IGN);
    certificate_fd = mkstemp(certificate_path);
    key_fd = mkstemp(private_key_path);
    if (certificate_fd < 0 || key_fd < 0 ||
        generate_certificate(certificate_path, private_key_path) != 0) {
        if (certificate_fd >= 0)
            (void)close(certificate_fd);
        if (key_fd >= 0)
            (void)close(key_fd);
        (void)unlink(certificate_path);
        (void)unlink(private_key_path);
        return fail("certificate generation", __LINE__);
    }
    (void)close(certificate_fd);
    (void)close(key_fd);
    certificate_fd = -1;
    key_fd = -1;
    if (http_server_init(invalid_server, "https-invalid") != 0) {
        fail("invalid server initialization", __LINE__);
        goto subsystems_cleanup;
    }
    invalid_server_initialized = 1;
    if (
        http_server_enable_tls(invalid_server, "/missing/certificate.pem",
                                       "/missing/private-key.pem") != 0 ||
        http_server_start(invalid_server, NULL) == 0 ||
        http_server_release(invalid_server) != 0) {
        fail("invalid certificate rejection", __LINE__);
        goto subsystems_cleanup;
    }
    invalid_server_initialized = 0;
    if (http_server_init(server, "https-smoke") != 0) {
        fail("server initialization", __LINE__);
        goto subsystems_cleanup;
    }
    server_initialized = 1;
    if (http_server_set_bind_address(server, "127.0.0.1") != 0 ||
        http_server_enable_tls(server, certificate_path, private_key_path) != 0 ||
        http_server_tls_enabled(server) != 1 ||
        http_server_start(server, &port) != 0 || port == 0U) {
        fail("server configuration", __LINE__);
        goto subsystems_cleanup;
    }
    connection =
        http_server_route_request(server, secure_hook, "/secure", "GET", NULL);
    if (connection == NULL || request_secure(port) != 0 ||
        request_mixed_alpn(port) != 0 ||
        request_h2_only_alpn(port) != 0 ||
        request_plaintext_to_tls(port) != 0 || wait_for_idle(server) != 0) {
        fail("HTTPS request", __LINE__);
        goto subsystems_cleanup;
    }
    for (index = 0U; index < sizeof(jobs) / sizeof(jobs[0]); ++index) {
        jobs[index].port = port;
        jobs[index].result = -1;
        if (pthread_create(&threads[index], NULL, secure_job_run, &jobs[index]) != 0)
            break;
        created_threads += 1U;
    }
    if (created_threads != sizeof(jobs) / sizeof(jobs[0])) {
        fail("concurrent HTTPS thread creation", __LINE__);
        concurrent_failed = true;
    }
    for (index = 0U; index < created_threads; ++index)
        (void)pthread_join(threads[index], NULL);
    for (index = 0U; index < created_threads; ++index) {
        if (jobs[index].result != 0) {
            fail("concurrent HTTPS request", __LINE__);
            concurrent_failed = true;
        }
    }
    if (concurrent_failed) {
        (void)wait_for_idle(server);
        (void)http_server_stop(server);
        (void)http_server_release(server);
        server_initialized = 0;
        goto subsystems_cleanup;
    }
    if (wait_for_idle(server) != 0 ||
        http_server_subsystem_debug_check(http_server_get_owner(server)) != 0 ||
        http_server_stop(server) != 0 || http_server_release(server) != 0) {
        fail("HTTPS server release", __LINE__);
        goto subsystems_cleanup;
    }
    server_initialized = 0;
    exit_code = 0;

subsystems_cleanup:
    if (server_initialized) {
        if (http_server_get_started(server))
            (void)http_server_stop(server);
        (void)http_server_release(server);
    }
    if (invalid_server_initialized)
        (void)http_server_release(invalid_server);
    if (certificate_fd >= 0)
        (void)close(certificate_fd);
    if (key_fd >= 0)
        (void)close(key_fd);
    (void)unlink(certificate_path);
    (void)unlink(private_key_path);
    return exit_code;
}
