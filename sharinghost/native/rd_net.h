#pragma once

#include "base.h"

typedef struct _RdStream RdStream;
typedef struct _RdCredentials RdCredentials;

#define RD_STREAM_CLOSED 0
#define RD_STREAM_AGAIN (-1)
#define RD_STREAM_FAILED (-2)

int rd_net_listen (const char *address, uint16_t port, uint16_t *actual, char **error);
int rd_net_accept (int fd, char **peer);
bool rd_net_is_stream (int fd);

RdCredentials *rd_credentials_new (const char *cert_path, const char *key_path, char **error);
RdCredentials *rd_credentials_from_pem (const char *cert, const char *key, char **error);
void rd_credentials_free (RdCredentials *credentials);
char *rd_credentials_fingerprint (RdCredentials *credentials);

RdStream *rd_stream_new (int fd);
int rd_stream_fd (RdStream *stream);
bool rd_stream_start_tls (RdStream *stream, RdCredentials *credentials);
int rd_stream_handshake (RdStream *stream);
bool rd_stream_wants_write (RdStream *stream);
size_t rd_stream_pending (RdStream *stream);
ssize_t rd_stream_read (RdStream *stream, uint8_t *data, size_t size);
ssize_t rd_stream_write (RdStream *stream, const uint8_t *data, size_t size);
void rd_stream_free (RdStream *stream);
