#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <foundation/runtime.h>
#include <limits.h>
#include <pwd.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/random.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

void sinty_values_give(fdn_string *result, const char *data, size_t length);
uint64_t sinty_values_buffer_new(uint64_t unit, uint64_t length);
void sinty_values_buffer_append_raw(uint64_t handle, const uint8_t *data, uint64_t length);
uint64_t sinty_values_buffer_length(uint64_t handle);
void *sinty_values_buffer_data(uint64_t handle);

static char *path_of(const fdn_string *value)
{
    return strndup(value->data ? value->data : "", value->length);
}

int64_t sinty_values_time(_Bool wall)
{
    struct timespec now;
    clock_gettime(wall ? CLOCK_REALTIME : CLOCK_MONOTONIC, &now);
    return (int64_t)now.tv_sec * 1000000 + now.tv_nsec / 1000;
}

uint32_t sinty_values_random(void)
{
    uint32_t value = 0;
    while (getrandom(&value, sizeof value, 0) != sizeof value)
        ;
    return value;
}

_Bool sinty_values_environment(const fdn_string *name, fdn_string *result)
{
    char *key = path_of(name);
    const char *value = key ? getenv(key) : NULL;
    if (value)
        sinty_values_give(result, value, strlen(value));
    free(key);
    return value != NULL;
}

void sinty_values_person(int32_t part, fdn_string *result)
{
    struct passwd entry, *found = NULL;
    char room[4096];
    if (getpwuid_r(getuid(), &entry, room, sizeof room, &found) != 0 || !found)
        return;
    const char *value = part == 0 ? found->pw_name : part == 1 ? found->pw_dir : part == 3 ? found->pw_shell : found->pw_gecos;
    if (!value)
        return;
    size_t size = part == 2 ? strcspn(value, ",") : strlen(value);
    sinty_values_give(result, value, size);
}

int32_t sinty_values_remove(const fdn_string *path)
{
    char *name = path_of(path);
    int32_t done = name ? remove(name) : -1;
    free(name);
    return done;
}

static int32_t make_directories(const fdn_string *path, mode_t mode)
{
    char *name = path_of(path);
    int32_t done = 0;
    if (!name)
        return -1;
    for (char *at = name + 1; done == 0; at++) {
        char kept = *at;
        if (kept != '/' && kept != 0)
            continue;
        *at = 0;
        if (*name && mkdir(name, mode) != 0) {
            struct stat info;
            if (stat(name, &info) != 0 || !S_ISDIR(info.st_mode))
                done = -1;
        }
        *at = kept;
        if (kept == 0)
            break;
    }
    free(name);
    return done;
}

int32_t sinty_values_make_directories(const fdn_string *path)
{
    return make_directories(path, 0755);
}

int32_t sinty_values_make_private_directories(const fdn_string *path)
{
    return make_directories(path, 0700);
}

int32_t sinty_values_file_mode(const fdn_string *path)
{
    struct stat info;
    char *name = path_of(path);
    int32_t mode = !name || stat(name, &info) != 0 ? -1 : (int32_t)(info.st_mode & 07777);
    free(name);
    return mode;
}

int32_t sinty_values_file_kind(const fdn_string *path)
{
    struct stat info;
    char *name = path_of(path);
    int32_t kind = !name || stat(name, &info) != 0 ? 0 : S_ISDIR(info.st_mode) ? 2 : S_ISREG(info.st_mode) ? 1 : 3;
    free(name);
    return kind;
}

uint64_t sinty_values_read_file(const fdn_string *path, fdn_string *fault)
{
    char *name = path_of(path);
    int file = name ? open(name, O_RDONLY | O_CLOEXEC) : -1;
    struct stat info;
    int error = errno;
    free(name);
    if (file >= 0 && fstat(file, &info) == 0 && S_ISDIR(info.st_mode)) {
        close(file);
        file = -1;
        error = EISDIR;
    }
    if (file < 0) {
        const char *text = strerror(error);
        sinty_values_give(fault, text, strlen(text));
        return 0;
    }
    uint64_t handle = sinty_values_buffer_new(1, 0);
    uint8_t *room = malloc(1 << 20);
    for (;;) {
        ssize_t got = room ? read(file, room, 1 << 20) : 0;
        if (got < 0 && errno == EINTR)
            continue;
        if (got <= 0)
            break;
        sinty_values_buffer_append_raw(handle, room, (uint64_t)got);
    }
    free(room);
    close(file);
    return handle;
}

static _Bool write_data(int file, uint64_t handle)
{
    const uint8_t *data = sinty_values_buffer_data(handle);
    uint64_t left = sinty_values_buffer_length(handle);
    while (left > 0) {
        ssize_t put = write(file, data, left);
        if (put < 0 && errno == EINTR)
            continue;
        if (put <= 0)
            return 0;
        data += put;
        left -= (uint64_t)put;
    }
    return 1;
}

static _Bool write_whole(const fdn_string *path, uint64_t handle, _Bool secret, fdn_string *fault)
{
    char *name = path_of(path), *draft = NULL, *target = name ? realpath(name, NULL) : NULL;
    const char *goal = target ? target : name;
    struct stat info;
    int known = goal && stat(goal, &info) == 0;
    int file = goal && asprintf(&draft, "%s.XXXXXX", goal) >= 0 ? mkostemp(draft, O_CLOEXEC) : -1;
    _Bool good = file >= 0 && write_data(file, handle);
    if (good) {
        mode_t mask = umask(0);
        umask(mask);
        good = fchmod(file, secret ? 0600 : known ? info.st_mode & 07777 : 0666 & ~mask) == 0 && fsync(file) == 0;
    }
    int error = errno;
    if (file >= 0)
        close(file);
    if (good && rename(draft, goal) != 0) {
        good = 0;
        error = errno;
    }
    if (!good) {
        const char *text = strerror(error);
        sinty_values_give(fault, text, strlen(text));
        if (file >= 0)
            unlink(draft);
    }
    free(draft);
    free(target);
    free(name);
    return good;
}

_Bool sinty_values_write_file(const fdn_string *path, uint64_t handle, fdn_string *fault)
{
    return write_whole(path, handle, 0, fault);
}

static _Bool only_the_place_refuses(int error)
{
    return error == EACCES || error == EPERM || error == EROFS || error == EBUSY || error == EXDEV || error == ENAMETOOLONG;
}

static int replace_beside(const char *goal, const struct stat *info, uint64_t handle)
{
    char *draft = NULL;
    int file = asprintf(&draft, "%s.XXXXXX", goal) >= 0 ? mkostemp(draft, O_CLOEXEC) : -1;
    if (file < 0) {
        int error = errno;
        free(draft);
        return error;
    }
    struct stat made;
    int error = fstat(file, &made) == 0 ? 0 : errno;
    if (!error && (made.st_uid != info->st_uid || made.st_gid != info->st_gid) && fchown(file, info->st_uid, info->st_gid) != 0)
        error = errno;
    if (!error && (fchmod(file, info->st_mode & 07777) != 0 || !write_data(file, handle) || fsync(file) != 0))
        error = errno ? errno : EIO;
    close(file);
    if (!error && rename(draft, goal) != 0)
        error = errno;
    if (error)
        unlink(draft);
    free(draft);
    return error;
}

static int replace_in_place(int file, uint64_t handle)
{
    if (ftruncate(file, 0) == 0 && write_data(file, handle) && fsync(file) == 0)
        return 0;
    return errno ? errno : EIO;
}

_Bool sinty_values_replace_file(const fdn_string *path, uint64_t handle, fdn_string *fault)
{
    char *name = path_of(path), *target = name ? realpath(name, NULL) : NULL;
    if (!target) {
        free(name);
        return write_whole(path, handle, 0, fault);
    }
    struct stat info;
    int file = open(target, O_WRONLY | O_CLOEXEC | O_NONBLOCK);
    int error = file >= 0 && fstat(file, &info) == 0 ? 0 : errno;
    if (!error && !S_ISREG(info.st_mode))
        error = EINVAL;
    if (!error) {
        error = info.st_nlink > 1 ? EPERM : replace_beside(target, &info, handle);
        if (only_the_place_refuses(error))
            error = replace_in_place(file, handle);
    }
    if (file >= 0)
        close(file);
    if (error) {
        const char *text = strerror(error);
        sinty_values_give(fault, text, strlen(text));
    }
    free(target);
    free(name);
    return !error;
}

_Bool sinty_values_write_private_file(const fdn_string *path, uint64_t handle, fdn_string *fault)
{
    return write_whole(path, handle, 1, fault);
}

int64_t sinty_values_long_of_ulong(uint64_t value)
{
    return (int64_t)value;
}

uint64_t sinty_values_ulong_of_long(int64_t value)
{
    return (uint64_t)value;
}

double sinty_values_real_of_long(int64_t value)
{
    return (double)value;
}

double sinty_values_real_of_ulong(uint64_t value)
{
    return (double)value;
}

int64_t sinty_values_long_of_real(double value)
{
    if (value != value)
        return INT64_MIN;
    if (value >= 9223372036854775808.0)
        return INT64_MAX;
    if (value <= -9223372036854775808.0)
        return INT64_MIN;
    return (int64_t)value;
}

_Bool sinty_values_executable(const fdn_string *path)
{
    char *name = path_of(path);
    _Bool found = name && access(name, X_OK) == 0;
    free(name);
    return found;
}

int32_t sinty_values_rename(const fdn_string *from, const fdn_string *to)
{
    char *a = path_of(from), *b = path_of(to);
    int32_t done = a && b ? rename(a, b) : -1;
    free(a);
    free(b);
    return done;
}

_Bool sinty_values_list(const fdn_string *path, fdn_string *names, fdn_string *fault)
{
    char *name = path_of(path), *all = NULL;
    size_t size = 0;
    struct dirent **entries = NULL;
    int count = name ? scandir(name, &entries, NULL, alphasort) : -1;
    int error = errno;
    free(name);
    if (count < 0) {
        const char *text = strerror(error);
        sinty_values_give(fault, text, strlen(text));
        return 0;
    }
    FILE *out = open_memstream(&all, &size);
    _Bool started = 0;
    for (int i = 0; i < count; i++) {
        const char *entry = entries[i]->d_name;
        if (out && strcmp(entry, ".") != 0 && strcmp(entry, "..") != 0) {
            fprintf(out, "%s%s", started ? "/" : "", entry);
            started = 1;
        }
        free(entries[i]);
    }
    free(entries);
    if (out) {
        fclose(out);
        sinty_values_give(names, all, size);
    }
    free(all);
    return 1;
}
