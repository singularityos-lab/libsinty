#define _GNU_SOURCE
#include "rd_tls.h"

#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <gnutls/crypto.h>
#include <gnutls/gnutls.h>
#include <gnutls/x509.h>

static char *
problem (const char *format, const char *subject, const char *reason)
{
    char *text = NULL;
    if (asprintf (&text, format, subject, reason) < 0)
        abort ();
    return text;
}

static char *
write_datum (const char *path, gnutls_datum_t *datum, int mode)
{
    char *tmp = problem ("%s%s", path, ".tmp");
    char *failure = NULL;
    int fd = open (tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, mode);
    bool ok = fd >= 0 && write (fd, datum->data, datum->size) == (ssize_t) datum->size;
    if (fd >= 0)
        close (fd);
    if (ok)
        ok = rename (tmp, path) == 0;
    if (!ok) {
        failure = problem ("Cannot write %s: %s", path, strerror (errno));
        unlink (tmp);
    }
    free (tmp);
    return failure;
}

char *
rd_tls_generate (const char *cert_path, const char *key_path, const char *common_name)
{
    gnutls_x509_privkey_t key = NULL;
    gnutls_x509_crt_t crt = NULL;
    gnutls_datum_t key_pem = { 0 };
    gnutls_datum_t crt_pem = { 0 };
    uint8_t serial[16];
    char *failure = NULL;
    int ret;
    time_t now = time (NULL);

    if ((ret = gnutls_x509_privkey_init (&key)) < 0 ||
        (ret = gnutls_x509_privkey_generate (key, GNUTLS_PK_ECDSA,
                                             GNUTLS_CURVE_TO_BITS (GNUTLS_ECC_CURVE_SECP256R1), 0)) < 0 ||
        (ret = gnutls_x509_crt_init (&crt)) < 0)
        goto out;

    if ((ret = gnutls_rnd (GNUTLS_RND_NONCE, serial, sizeof (serial))) < 0)
        goto out;
    serial[0] &= 0x7f;

    if ((ret = gnutls_x509_crt_set_version (crt, 3)) < 0 ||
        (ret = gnutls_x509_crt_set_serial (crt, serial, sizeof (serial))) < 0 ||
        (ret = gnutls_x509_crt_set_activation_time (crt, now - 24 * 3600)) < 0 ||
        (ret = gnutls_x509_crt_set_expiration_time (crt, now + (time_t) 10 * 365 * 24 * 3600)) < 0 ||
        (ret = gnutls_x509_crt_set_dn_by_oid (crt, GNUTLS_OID_X520_COMMON_NAME, 0, common_name,
                                              (unsigned) strlen (common_name))) < 0 ||
        (ret = gnutls_x509_crt_set_key (crt, key)) < 0 ||
        (ret = gnutls_x509_crt_set_basic_constraints (crt, 0, -1)) < 0 ||
        (ret = gnutls_x509_crt_set_key_usage (crt, GNUTLS_KEY_DIGITAL_SIGNATURE)) < 0 ||
        (ret = gnutls_x509_crt_set_key_purpose_oid (crt, GNUTLS_KP_TLS_WWW_SERVER, 0)) < 0 ||
        (ret = gnutls_x509_crt_set_subject_alt_name (crt, GNUTLS_SAN_DNSNAME, common_name,
                                                     (unsigned) strlen (common_name), GNUTLS_FSAN_SET)) < 0 ||
        (ret = gnutls_x509_crt_sign2 (crt, crt, key, GNUTLS_DIG_SHA256, 0)) < 0 ||
        (ret = gnutls_x509_privkey_export2 (key, GNUTLS_X509_FMT_PEM, &key_pem)) < 0 ||
        (ret = gnutls_x509_crt_export2 (crt, GNUTLS_X509_FMT_PEM, &crt_pem)) < 0)
        goto out;

    failure = write_datum (key_path, &key_pem, 0600);
    if (failure == NULL)
        failure = write_datum (cert_path, &crt_pem, 0644);
    ret = 0;

out:
    if (ret < 0)
        failure = problem ("%s: %s", "Cannot create the certificate", gnutls_strerror (ret));
    gnutls_free (key_pem.data);
    gnutls_free (crt_pem.data);
    if (crt != NULL)
        gnutls_x509_crt_deinit (crt);
    if (key != NULL)
        gnutls_x509_privkey_deinit (key);
    return failure;
}
