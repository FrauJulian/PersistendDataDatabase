#include <glib.h>
#include "database.h"

static char*
script_sql(const char* script) {
    g_autofree const char* path = g_build_filename("src", "sql_scripts", script, nullptr);
    char* text = nullptr;
    GError* error = nullptr;
    if (!g_file_get_contents(path, &text, nullptr, &error)) {
        g_warning("Cannot read SQL script: %s", error->message);
        g_error_free(error);
        return nullptr;
    }
    return text;
}

static gboolean
run_sql(sqlite3* db, const char* sql) {
    char* error = nullptr;
    if (sqlite3_exec(db, sql, nullptr, nullptr, &error) != SQLITE_OK) {
        g_warning("SQL failed: %s", error);
        sqlite3_free(error);
        return FALSE;
    }
    return TRUE;
}

static gboolean
run_script(sqlite3* db, const char* script) {
    g_autofree const char* sql = script_sql(script);
    return sql && run_sql(db, sql);
}

sqlite3*
database_open(const char* path) {
    sqlite3* db = nullptr;
    if (sqlite3_open(path, &db) != SQLITE_OK) {
        g_warning("Cannot open database: %s", sqlite3_errmsg(db));
        sqlite3_close(db);
        return nullptr;
    }

    if (!run_script(db, "init.sql")) {
        sqlite3_close(db);
        return nullptr;
    }

    if (sqlite3_exec(db, "PRAGMA foreign_keys = ON;", nullptr, nullptr, nullptr) != SQLITE_OK) {
        g_warning("Cannot enable foreign keys: %s", sqlite3_errmsg(db));
        sqlite3_close(db);
        return nullptr;
    }

    return db;
}

sqlite3_stmt*
database_prepare(sqlite3* db, const char* script) {
    g_autofree char* sql = script_sql(script);
    if (!sql) {
        return nullptr;
    }

    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        g_warning("Prepare of %s failed: %s", script, sqlite3_errmsg(db));
        return nullptr;
    }
    return stmt;
}

gboolean
database_run(sqlite3* db, sqlite3_stmt* stmt) {
    if (!stmt) {
        return FALSE;
    }
    const auto status = sqlite3_step(stmt);
    if (status != SQLITE_DONE) {
        g_warning("Statement failed: %s", sqlite3_errmsg(db));
    }
    sqlite3_finalize(stmt);
    return status == SQLITE_DONE;
}

gboolean
database_run_ids(sqlite3* db, const char* script, const gint64 first, const gint64 second) {
    const auto stmt = database_prepare(db, script);
    if (!stmt) {
        return FALSE;
    }
    sqlite3_bind_int64(stmt, 1, first);
    if (sqlite3_bind_parameter_count(stmt) >= 2) {
        sqlite3_bind_int64(stmt, 2, second);
    }
    return database_run(db, stmt);
}

gint64
database_run_returning_id(sqlite3* db, sqlite3_stmt* stmt) {
    if (!stmt) {
        return 0;
    }
    const auto status = sqlite3_step(stmt);
    const auto id = status == SQLITE_ROW ? sqlite3_column_int64(stmt, 0) : 0;
    if (status != SQLITE_ROW && status != SQLITE_DONE) {
        g_warning("Statement failed: %s", sqlite3_errmsg(db));
    }
    sqlite3_finalize(stmt);
    return id;
}

gboolean
database_finish_query(sqlite3* db, sqlite3_stmt* stmt, const int status) {
    if (status != SQLITE_DONE) {
        g_warning("Query failed: %s", sqlite3_errmsg(db));
    }
    sqlite3_finalize(stmt);
    return status == SQLITE_DONE;
}

void
database_bind_text(sqlite3_stmt* stmt, const int index, const char* text) {
    sqlite3_bind_text(stmt, index, text, -1, SQLITE_TRANSIENT);
}

char*
database_column_text(sqlite3_stmt* stmt, const int column) {
    const auto text = (const char*)sqlite3_column_text(stmt, column);
    return text ? g_strdup(text) : nullptr;
}
