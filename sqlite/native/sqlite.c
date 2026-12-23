#define _POSIX_C_SOURCE 200809L
#include <foundation/runtime.h>
#include <sqlite3.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    sqlite3 *db;
    atomic_int refs;
    int borrowed;
} connection;

typedef struct {
    sqlite3_stmt *stmt;
    atomic_int refs;
} statement;

typedef void (*call_function)(uint64_t context, int32_t count, uint64_t values, void *data);
typedef void (*final_function)(uint64_t context, void *data);
typedef void (*destroy_function)(void *data);

typedef struct {
    call_function call;
    void *call_data;
    destroy_function call_destroy;
    call_function step;
    void *step_data;
    destroy_function step_destroy;
    final_function final;
    void *final_data;
    destroy_function final_destroy;
} functions;

static char *native_text(const fdn_string *value)
{
    return strndup(value->data ? value->data : "", value->length);
}

static size_t sequence_length(const unsigned char *at, size_t left)
{
    unsigned char lead = at[0];
    size_t length = lead < 0x80 ? 1 : lead >= 0xC2 && lead < 0xE0 ? 2 : (lead & 0xF0) == 0xE0 ? 3 : lead >= 0xF0 && lead < 0xF5 ? 4 : 0;
    if (length == 0 || length > left)
        return 0;
    for (size_t i = 1; i < length; i++)
        if ((at[i] & 0xC0) != 0x80)
            return 0;
    if ((lead == 0xE0 && at[1] < 0xA0) || (lead == 0xED && at[1] > 0x9F) || (lead == 0xF0 && at[1] < 0x90) ||
        (lead == 0xF4 && at[1] > 0x8F))
        return 0;
    return length;
}

static void copy_result(fdn_string *result, const char *value)
{
    const unsigned char *source = (const unsigned char *)(value ? value : "");
    size_t length = strlen((const char *)source);
    size_t bad = 0;
    for (size_t i = 0; i < length;) {
        size_t step = sequence_length(source + i, length - i);
        bad += step == 0;
        i += step ? step : 1;
    }
    if (bad == 0) {
        fdn_string plain = fdn_string_static((const char *)source, length);
        *result = foundation_runtime_string_copy(&plain);
        return;
    }
    char *made = malloc(length + bad * 2 + 1);
    if (!made)
        return;
    size_t at = 0;
    for (size_t i = 0; i < length;) {
        size_t step = sequence_length(source + i, length - i);
        if (step) {
            memcpy(made + at, source + i, step);
            at += step;
            i += step;
        } else {
            memcpy(made + at, "\xEF\xBF\xBD", 3);
            at += 3;
            i++;
        }
    }
    fdn_string repaired = fdn_string_static(made, at);
    *result = foundation_runtime_string_copy(&repaired);
    free(made);
}

static connection *connection_of(uint64_t handle)
{
    return (connection *)(uintptr_t)handle;
}

static statement *statement_of(uint64_t handle)
{
    return (statement *)(uintptr_t)handle;
}

static sqlite3 *db_of(uint64_t handle)
{
    return handle ? connection_of(handle)->db : NULL;
}

static sqlite3_stmt *stmt_of(uint64_t handle)
{
    return handle ? statement_of(handle)->stmt : NULL;
}

static uint64_t wrap(sqlite3 *db, int borrowed)
{
    connection *made = db ? calloc(1, sizeof *made) : NULL;
    if (!made)
        return 0;
    made->db = db;
    made->borrowed = borrowed;
    atomic_init(&made->refs, 1);
    return (uint64_t)(uintptr_t)made;
}

int32_t sinty_sqlite_open(const fdn_string *path, int32_t flags, const fdn_string *vfs, uint64_t *handle)
{
    char *name = native_text(path);
    char *driver = vfs->length ? native_text(vfs) : NULL;
    sqlite3 *db = NULL;
    int code = sqlite3_open_v2(name ? name : "", &db, flags, driver);
    free(driver);
    free(name);
    *handle = wrap(db, 0);
    return code;
}

void sinty_sqlite_retain(uint64_t handle)
{
    if (handle)
        atomic_fetch_add(&connection_of(handle)->refs, 1);
}

void sinty_sqlite_release(uint64_t handle)
{
    connection *held = connection_of(handle);
    if (!held || atomic_fetch_sub(&held->refs, 1) != 1)
        return;
    if (!held->borrowed)
        sqlite3_close_v2(held->db);
    free(held);
}

uint64_t sinty_sqlite_pointer(uint64_t handle)
{
    return (uint64_t)(uintptr_t)db_of(handle);
}

int32_t sinty_sqlite_exec(uint64_t handle, const fdn_string *sql, fdn_string *message)
{
    char *source = native_text(sql);
    char *failure = NULL;
    int code = sqlite3_exec(db_of(handle), source ? source : "", NULL, NULL, &failure);
    if (failure)
        copy_result(message, failure);
    sqlite3_free(failure);
    free(source);
    return code;
}

int32_t sinty_sqlite_prepare(uint64_t handle, const fdn_string *sql, uint64_t *made, uint64_t *used)
{
    char *source = native_text(sql);
    sqlite3_stmt *stmt = NULL;
    const char *tail = NULL;
    *made = 0;
    *used = 0;
    int code = sqlite3_prepare_v2(db_of(handle), source ? source : "", -1, &stmt, &tail);
    if (tail && source)
        *used = (uint64_t)(tail - source);
    if (stmt) {
        statement *held = calloc(1, sizeof *held);
        if (held) {
            held->stmt = stmt;
            atomic_init(&held->refs, 1);
            *made = (uint64_t)(uintptr_t)held;
        } else {
            sqlite3_finalize(stmt);
            code = SQLITE_NOMEM;
        }
    }
    free(source);
    return code;
}

void sinty_sqlite_errmsg(uint64_t handle, fdn_string *result)
{
    copy_result(result, sqlite3_errmsg(db_of(handle)));
}

void sinty_sqlite_errstr(int32_t code, fdn_string *result)
{
    copy_result(result, sqlite3_errstr(code));
}

int32_t sinty_sqlite_errcode(uint64_t handle, int32_t extended)
{
    return extended ? sqlite3_extended_errcode(db_of(handle)) : sqlite3_errcode(db_of(handle));
}

int32_t sinty_sqlite_number(uint64_t handle, int32_t question, int32_t value)
{
    sqlite3 *db = db_of(handle);
    if (!db)
        return 0;
    switch (question) {
    case 0: return sqlite3_changes(db);
    case 1: return sqlite3_total_changes(db);
    case 2: return sqlite3_get_autocommit(db);
    case 3: return sqlite3_extended_result_codes(db, value);
    case 4: return sqlite3_busy_timeout(db, value);
    case 5: sqlite3_interrupt(db); return 0;
    default: return 0;
    }
}

int64_t sinty_sqlite_last_insert_rowid(uint64_t handle)
{
    return handle ? sqlite3_last_insert_rowid(db_of(handle)) : 0;
}

void sinty_sqlite_version(fdn_string *result)
{
    copy_result(result, sqlite3_libversion());
}

int32_t sinty_sqlite_complete(const fdn_string *sql)
{
    char *source = native_text(sql);
    int complete = source ? sqlite3_complete(source) : 0;
    free(source);
    return complete;
}

void sinty_sqlite_statement_retain(uint64_t handle)
{
    if (handle)
        atomic_fetch_add(&statement_of(handle)->refs, 1);
}

void sinty_sqlite_statement_release(uint64_t handle)
{
    statement *held = statement_of(handle);
    if (!held || atomic_fetch_sub(&held->refs, 1) != 1)
        return;
    sqlite3_finalize(held->stmt);
    free(held);
}

uint64_t sinty_sqlite_statement_connection(uint64_t handle)
{
    return handle ? wrap(sqlite3_db_handle(stmt_of(handle)), 1) : 0;
}

int32_t sinty_sqlite_statement_number(uint64_t handle, int32_t question, int32_t column)
{
    sqlite3_stmt *stmt = stmt_of(handle);
    switch (question) {
    case 0: return sqlite3_step(stmt);
    case 1: return sqlite3_reset(stmt);
    case 2: return sqlite3_clear_bindings(stmt);
    case 3: return sqlite3_column_count(stmt);
    case 4: return sqlite3_data_count(stmt);
    case 5: return sqlite3_bind_parameter_count(stmt);
    case 6: return sqlite3_column_type(stmt, column);
    case 7: return sqlite3_column_bytes(stmt, column);
    case 8: return sqlite3_stmt_readonly(stmt);
    case 9: return sqlite3_bind_null(stmt, column);
    default: return 0;
    }
}

int32_t sinty_sqlite_parameter_index(uint64_t handle, const fdn_string *name)
{
    char *source = native_text(name);
    int index = source ? sqlite3_bind_parameter_index(stmt_of(handle), source) : 0;
    free(source);
    return index;
}

int32_t sinty_sqlite_statement_text(uint64_t handle, int32_t question, int32_t column, fdn_string *result)
{
    sqlite3_stmt *stmt = stmt_of(handle);
    const char *found = NULL;
    char *made = NULL;
    switch (question) {
    case 0: found = (const char *)sqlite3_column_text(stmt, column); break;
    case 1: found = sqlite3_column_name(stmt, column); break;
#ifndef SQLITE_NO_METADATA
    case 2: found = sqlite3_column_database_name(stmt, column); break;
    case 3: found = sqlite3_column_table_name(stmt, column); break;
    case 4: found = sqlite3_column_origin_name(stmt, column); break;
#endif
    case 5: found = sqlite3_column_decltype(stmt, column); break;
    case 6: found = sqlite3_sql(stmt); break;
    case 7: found = made = sqlite3_expanded_sql(stmt); break;
    case 8: found = sqlite3_bind_parameter_name(stmt, column); break;
    default: break;
    }
    if (found)
        copy_result(result, found);
    sqlite3_free(made);
    return found != NULL;
}

int64_t sinty_sqlite_column_int64(uint64_t handle, int32_t column)
{
    return sqlite3_column_int64(stmt_of(handle), column);
}

int32_t sinty_sqlite_column_int(uint64_t handle, int32_t column)
{
    return sqlite3_column_int(stmt_of(handle), column);
}

double sinty_sqlite_column_double(uint64_t handle, int32_t column)
{
    return sqlite3_column_double(stmt_of(handle), column);
}

const uint8_t *sinty_sqlite_column_blob(uint64_t handle, int32_t column)
{
    return sqlite3_column_blob(stmt_of(handle), column);
}

int32_t sinty_sqlite_bind_int64(uint64_t handle, int32_t index, int64_t value)
{
    return sqlite3_bind_int64(stmt_of(handle), index, value);
}

int32_t sinty_sqlite_bind_double(uint64_t handle, int32_t index, double value)
{
    return sqlite3_bind_double(stmt_of(handle), index, value);
}

int32_t sinty_sqlite_bind_text(uint64_t handle, int32_t index, const fdn_string *value)
{
    return sqlite3_bind_text64(stmt_of(handle), index, value->data ? value->data : "", value->length,
                               SQLITE_TRANSIENT, SQLITE_UTF8);
}

int32_t sinty_sqlite_bind_zeroblob(uint64_t handle, int32_t index, uint64_t length)
{
    return sqlite3_bind_zeroblob64(stmt_of(handle), index, length);
}

uint8_t *sinty_sqlite_buffer(uint64_t length)
{
    return sqlite3_malloc64(length ? length : 1);
}

int32_t sinty_sqlite_bind_blob(uint64_t handle, int32_t index, uint8_t *data, uint64_t length)
{
    return sqlite3_bind_blob64(stmt_of(handle), index, data, length, sqlite3_free);
}

uint64_t sinty_sqlite_functions(void)
{
    return (uint64_t)(uintptr_t)calloc(1, sizeof(functions));
}

void sinty_sqlite_functions_call(uint64_t handle, call_function call, void *data, destroy_function destroy)
{
    functions *held = (functions *)(uintptr_t)handle;
    held->call = call;
    held->call_data = data;
    held->call_destroy = destroy;
}

void sinty_sqlite_functions_step(uint64_t handle, call_function step, void *data, destroy_function destroy)
{
    functions *held = (functions *)(uintptr_t)handle;
    held->step = step;
    held->step_data = data;
    held->step_destroy = destroy;
}

void sinty_sqlite_functions_final(uint64_t handle, final_function final, void *data, destroy_function destroy)
{
    functions *held = (functions *)(uintptr_t)handle;
    held->final = final;
    held->final_data = data;
    held->final_destroy = destroy;
}

static void functions_free(void *data)
{
    functions *held = data;
    if (held->call_destroy)
        held->call_destroy(held->call_data);
    if (held->step_destroy)
        held->step_destroy(held->step_data);
    if (held->final_destroy)
        held->final_destroy(held->final_data);
    free(held);
}

static void on_call(sqlite3_context *context, int count, sqlite3_value **values)
{
    functions *held = sqlite3_user_data(context);
    held->call((uint64_t)(uintptr_t)context, count, (uint64_t)(uintptr_t)values, held->call_data);
}

static void on_step(sqlite3_context *context, int count, sqlite3_value **values)
{
    functions *held = sqlite3_user_data(context);
    held->step((uint64_t)(uintptr_t)context, count, (uint64_t)(uintptr_t)values, held->step_data);
}

static void on_final(sqlite3_context *context)
{
    functions *held = sqlite3_user_data(context);
    held->final((uint64_t)(uintptr_t)context, held->final_data);
}

int32_t sinty_sqlite_create_function(uint64_t handle, const fdn_string *name, int32_t arguments, int32_t flags,
                                     uint64_t made)
{
    functions *held = (functions *)(uintptr_t)made;
    char *word = native_text(name);
    int code = sqlite3_create_function_v2(db_of(handle), word ? word : "", arguments, flags, held,
                                          held->call ? on_call : NULL, held->step ? on_step : NULL,
                                          held->final ? on_final : NULL, functions_free);
    free(word);
    return code;
}

static sqlite3_value *value_of(uint64_t values, int32_t index)
{
    return ((sqlite3_value **)(uintptr_t)values)[index];
}

int32_t sinty_sqlite_value_type(uint64_t values, int32_t index)
{
    return sqlite3_value_type(value_of(values, index));
}

int64_t sinty_sqlite_value_int64(uint64_t values, int32_t index)
{
    return sqlite3_value_int64(value_of(values, index));
}

double sinty_sqlite_value_double(uint64_t values, int32_t index)
{
    return sqlite3_value_double(value_of(values, index));
}

int32_t sinty_sqlite_value_text(uint64_t values, int32_t index, fdn_string *result)
{
    const char *found = (const char *)sqlite3_value_text(value_of(values, index));
    if (found)
        copy_result(result, found);
    return found != NULL;
}

const uint8_t *sinty_sqlite_value_blob(uint64_t values, int32_t index)
{
    return sqlite3_value_blob(value_of(values, index));
}

int32_t sinty_sqlite_value_bytes(uint64_t values, int32_t index)
{
    return sqlite3_value_bytes(value_of(values, index));
}

static sqlite3_context *context_of(uint64_t handle)
{
    return (sqlite3_context *)(uintptr_t)handle;
}

void sinty_sqlite_result_int64(uint64_t context, int64_t value)
{
    sqlite3_result_int64(context_of(context), value);
}

void sinty_sqlite_result_double(uint64_t context, double value)
{
    sqlite3_result_double(context_of(context), value);
}

void sinty_sqlite_result_null(uint64_t context)
{
    sqlite3_result_null(context_of(context));
}

void sinty_sqlite_result_text(uint64_t context, const fdn_string *value)
{
    sqlite3_result_text64(context_of(context), value->data ? value->data : "", value->length, SQLITE_TRANSIENT,
                          SQLITE_UTF8);
}

void sinty_sqlite_result_blob(uint64_t context, uint8_t *data, uint64_t length)
{
    sqlite3_result_blob64(context_of(context), data, length, sqlite3_free);
}

void sinty_sqlite_result_error(uint64_t context, const fdn_string *message, int32_t code)
{
    char *source = native_text(message);
    sqlite3_result_error(context_of(context), source ? source : "", -1);
    free(source);
    if (code != SQLITE_ERROR)
        sqlite3_result_error_code(context_of(context), code);
}

void sinty_sqlite_result_value(uint64_t context, uint64_t values, int32_t index)
{
    sqlite3_result_value(context_of(context), value_of(values, index));
}

uint64_t sinty_sqlite_context_connection(uint64_t context)
{
    return wrap(sqlite3_context_db_handle(context_of(context)), 1);
}

int64_t sinty_sqlite_aggregate(uint64_t context, int32_t create)
{
    static atomic_llong last;
    int64_t *slot = sqlite3_aggregate_context(context_of(context), create ? (int)sizeof *slot : 0);
    if (!slot)
        return 0;
    if (*slot == 0 && create)
        *slot = atomic_fetch_add(&last, 1) + 1;
    return *slot;
}
