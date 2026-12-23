#define _GNU_SOURCE
#include "rd_net.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#include <gnutls/gnutls.h>
#include <gnutls/x509.h>

struct _RdCredentials {
    gnutls_certificate_credentials_t handle;
    unsigned uses;
    char *fingerprint;
};

struct _RdStream {
    int fd;
    gnutls_session_t session;
    RdCredentials *credentials;
    bool ready;
};

static int
listen_failed (int fd, int reason, char **error)
{
    if (fd >= 0)
        close (fd);
    *error = rd_strdup (strerror (reason));
    return -1;
}

static int
listen_on (const struct sockaddr *address, socklen_t size, uint16_t *actual, char **error)
{
    int on = 1;
    int off = 0;
    int fd = socket (address->sa_family, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, IPPROTO_TCP);
    if (fd < 0)
        return listen_failed (fd, errno, error);
    setsockopt (fd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof (on));
    if (address->sa_family == AF_INET6)
        setsockopt (fd, IPPROTO_IPV6, IPV6_V6ONLY, &off, sizeof (off));
    if (bind (fd, address, size) < 0 || listen (fd, 10) < 0)
        return listen_failed (fd, errno, error);
    struct sockaddr_storage bound;
    socklen_t length = sizeof (bound);
    if (getsockname (fd, (struct sockaddr *) &bound, &length) < 0)
        return listen_failed (fd, errno, error);
    *actual = ntohs (bound.ss_family == AF_INET6 ? ((struct sockaddr_in6 *) &bound)->sin6_port
                                                 : ((struct sockaddr_in *) &bound)->sin_port);
    return fd;
}

/// Listens on one address, or on every address when it is empty.
int
rd_net_listen (const char *address, uint16_t port, uint16_t *actual, char **error)
{
    struct sockaddr_in6 six = { .sin6_family = AF_INET6, .sin6_port = htons (port), .sin6_addr = in6addr_any };
    struct sockaddr_in four = { .sin_family = AF_INET, .sin_port = htons (port) };

    *error = NULL;
    *actual = 0;
    if (address[0] != '\0') {
        if (inet_pton (AF_INET, address, &four.sin_addr) == 1)
            return listen_on ((struct sockaddr *) &four, sizeof (four), actual, error);
        if (inet_pton (AF_INET6, address, &six.sin6_addr) == 1)
            return listen_on ((struct sockaddr *) &six, sizeof (six), actual, error);
        *error = rd_strdup ("invalid address");
        return -1;
    }
    int fd = listen_on ((struct sockaddr *) &six, sizeof (six), actual, error);
    if (fd >= 0 || (errno != EAFNOSUPPORT && errno != EADDRNOTAVAIL))
        return fd;
    free (*error);
    *error = NULL;
    four.sin_addr.s_addr = htonl (INADDR_ANY);
    return listen_on ((struct sockaddr *) &four, sizeof (four), actual, error);
}

/// Takes one waiting connection and names the address it comes from.
int
rd_net_accept (int fd, char **peer)
{
    struct sockaddr_storage from;
    socklen_t length = sizeof (from);
    char text[INET6_ADDRSTRLEN] = "unknown";
    int on = 1;

    *peer = NULL;
    int taken = accept4 (fd, (struct sockaddr *) &from, &length, SOCK_CLOEXEC | SOCK_NONBLOCK);
    if (taken < 0)
        return -1;
    if (from.ss_family == AF_INET)
        inet_ntop (AF_INET, &((struct sockaddr_in *) &from)->sin_addr, text, sizeof (text));
    else if (from.ss_family == AF_INET6)
        inet_ntop (AF_INET6, &((struct sockaddr_in6 *) &from)->sin6_addr, text, sizeof (text));
    setsockopt (taken, IPPROTO_TCP, TCP_NODELAY, &on, sizeof (on));
    *peer = rd_strdup (strncmp (text, "::ffff:", 7) == 0 ? text + 7 : text);
    return taken;
}

/// Tells whether a descriptor is a connected stream socket of the network or of this computer.
bool
rd_net_is_stream (int fd)
{
    int type = 0;
    int family = 0;
    socklen_t size = sizeof (type);
    if (getsockopt (fd, SOL_SOCKET, SO_TYPE, &type, &size) < 0 || type != SOCK_STREAM)
        return false;
    size = sizeof (family);
    if (getsockopt (fd, SOL_SOCKET, SO_DOMAIN, &family, &size) < 0)
        return false;
    return family == AF_INET || family == AF_INET6 || family == AF_UNIX;
}

static char *
fingerprint_of (gnutls_certificate_credentials_t handle)
{
    gnutls_x509_crt_t *chain = NULL;
    unsigned count = 0;
    uint8_t digest[32];
    size_t size = sizeof (digest);
    char *text = rd_alloc (sizeof (digest) * 3 + 1);

    if (gnutls_certificate_get_x509_crt (handle, 0, &chain, &count) < 0)
        return text;
    if (count > 0 && gnutls_x509_crt_get_fingerprint (chain[0], GNUTLS_DIG_SHA256, digest, &size) >= 0) {
        for (size_t i = 0; i < size; i++)
            snprintf (text + i * 3, 4, "%02X%s", digest[i], i + 1 < size ? ":" : "");
    }
    for (unsigned i = 0; i < count; i++)
        gnutls_x509_crt_deinit (chain[i]);
    gnutls_free (chain);
    return text;
}

static RdCredentials *
credentials_take (gnutls_certificate_credentials_t handle, int ret, char **error)
{
    if (ret < 0) {
        *error = rd_strdup (gnutls_strerror (ret));
        if (handle != NULL)
            gnutls_certificate_free_credentials (handle);
        return NULL;
    }
    RdCredentials *credentials = rd_new (RdCredentials, 1);
    credentials->handle = handle;
    credentials->uses = 1;
    credentials->fingerprint = fingerprint_of (handle);
    return credentials;
}

RdCredentials *
rd_credentials_new (const char *cert_path, const char *key_path, char **error)
{
    gnutls_certificate_credentials_t handle = NULL;

    *error = NULL;
    int ret = gnutls_certificate_allocate_credentials (&handle);
    if (ret >= 0)
        ret = gnutls_certificate_set_x509_key_file (handle, cert_path, key_path, GNUTLS_X509_FMT_PEM);
    return credentials_take (handle, ret, error);
}

/// Reads a certificate and its key from PEM texts.
RdCredentials *
rd_credentials_from_pem (const char *cert, const char *key, char **error)
{
    gnutls_certificate_credentials_t handle = NULL;
    gnutls_datum_t cert_data = { (unsigned char *) cert, (unsigned int) strlen (cert) };
    gnutls_datum_t key_data = { (unsigned char *) key, (unsigned int) strlen (key) };

    *error = NULL;
    int ret = gnutls_certificate_allocate_credentials (&handle);
    if (ret >= 0)
        ret = gnutls_certificate_set_x509_key_mem (handle, &cert_data, &key_data, GNUTLS_X509_FMT_PEM);
    return credentials_take (handle, ret, error);
}

/// Lets go of the credentials; streams that use them keep them alive.
void
rd_credentials_free (RdCredentials *credentials)
{
    if (credentials == NULL || --credentials->uses > 0)
        return;
    gnutls_certificate_free_credentials (credentials->handle);
    free (credentials->fingerprint);
    free (credentials);
}

char *
rd_credentials_fingerprint (RdCredentials *credentials)
{
    return rd_strdup (credentials->fingerprint);
}

/// Takes over a connected socket.
RdStream *
rd_stream_new (int fd)
{
    int flags = fcntl (fd, F_GETFL);
    if (flags >= 0)
        fcntl (fd, F_SETFL, flags | O_NONBLOCK);
    RdStream *stream = rd_new (RdStream, 1);
    stream->fd = fd;
    return stream;
}

int
rd_stream_fd (RdStream *stream)
{
    return stream->fd;
}

/// Prepares the server side of a TLS session on the socket.
bool
rd_stream_start_tls (RdStream *stream, RdCredentials *credentials)
{
    if (stream->session != NULL)
        return false;
    if (gnutls_init (&stream->session, GNUTLS_SERVER | GNUTLS_NONBLOCK | GNUTLS_NO_SIGNAL) < 0) {
        stream->session = NULL;
        return false;
    }
    credentials->uses++;
    stream->credentials = credentials;
    if (gnutls_set_default_priority (stream->session) < 0 ||
        gnutls_credentials_set (stream->session, GNUTLS_CRD_CERTIFICATE, credentials->handle) < 0)
        return false;
    gnutls_certificate_server_set_request (stream->session, GNUTLS_CERT_IGNORE);
    gnutls_transport_set_int (stream->session, stream->fd);
    return true;
}

/// Moves the handshake on; 1 when it is done.
int
rd_stream_handshake (RdStream *stream)
{
    int ret;
    do {
        ret = gnutls_handshake (stream->session);
    } while (ret == GNUTLS_E_INTERRUPTED || (ret < 0 && ret != GNUTLS_E_AGAIN && gnutls_error_is_fatal (ret) == 0));
    if (ret == GNUTLS_E_AGAIN)
        return RD_STREAM_AGAIN;
    if (ret < 0)
        return RD_STREAM_FAILED;
    stream->ready = true;
    return 1;
}

/// Tells whether an unfinished TLS operation waits for room to write.
bool
rd_stream_wants_write (RdStream *stream)
{
    return stream->session != NULL && gnutls_record_get_direction (stream->session) == 1;
}

/// Returns how many bytes can be read without waiting for the socket.
size_t
rd_stream_pending (RdStream *stream)
{
    return stream->session != NULL ? gnutls_record_check_pending (stream->session) : 0;
}

ssize_t
rd_stream_read (RdStream *stream, uint8_t *data, size_t size)
{
    if (stream->session == NULL) {
        ssize_t got;
        do {
            got = recv (stream->fd, data, size, 0);
        } while (got < 0 && errno == EINTR);
        if (got >= 0)
            return got;
        return errno == EAGAIN || errno == EWOULDBLOCK ? RD_STREAM_AGAIN : RD_STREAM_FAILED;
    }
    ssize_t got;
    do {
        got = gnutls_record_recv (stream->session, data, size);
    } while (got == GNUTLS_E_INTERRUPTED || got == GNUTLS_E_WARNING_ALERT_RECEIVED);
    if (got >= 0)
        return got;
    if (got == GNUTLS_E_AGAIN)
        return RD_STREAM_AGAIN;
    return got == GNUTLS_E_PREMATURE_TERMINATION ? RD_STREAM_CLOSED : RD_STREAM_FAILED;
}

/// Writes some bytes; after RD_STREAM_AGAIN the same bytes have to be offered again.
ssize_t
rd_stream_write (RdStream *stream, const uint8_t *data, size_t size)
{
    if (stream->session == NULL) {
        ssize_t sent;
        do {
            sent = send (stream->fd, data, size, MSG_NOSIGNAL);
        } while (sent < 0 && errno == EINTR);
        if (sent >= 0)
            return sent;
        return errno == EAGAIN || errno == EWOULDBLOCK ? RD_STREAM_AGAIN : RD_STREAM_FAILED;
    }
    ssize_t sent;
    do {
        sent = gnutls_record_send (stream->session, data, size);
    } while (sent == GNUTLS_E_INTERRUPTED);
    if (sent >= 0)
        return sent;
    return sent == GNUTLS_E_AGAIN ? RD_STREAM_AGAIN : RD_STREAM_FAILED;
}

/// Says goodbye and closes the socket.
void
rd_stream_free (RdStream *stream)
{
    if (stream == NULL)
        return;
    if (stream->session != NULL) {
        if (stream->ready)
            gnutls_bye (stream->session, GNUTLS_SHUT_WR);
        gnutls_deinit (stream->session);
    }
    rd_credentials_free (stream->credentials);
    close (stream->fd);
    free (stream);
}

int
rd_file_open (const char *path, uint64_t *size)
{
    struct stat info;
    int fd = open (path, O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return -1;
    if (fstat (fd, &info) != 0 || !S_ISREG (info.st_mode)) {
        close (fd);
        return -1;
    }
    *size = (uint64_t) info.st_size;
    return fd;
}

ssize_t
rd_file_read (int fd, uint8_t *data, size_t size, uint64_t offset)
{
    ssize_t taken;
    do
        taken = pread (fd, data, size, (off_t) offset);
    while (taken < 0 && errno == EINTR);
    return taken;
}
