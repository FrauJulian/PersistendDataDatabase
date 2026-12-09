#include <glib.h>
#include "database.h"

static void database_initialize(sqlite3 *db) {
    char *sql = nullptr;
    GError *error = nullptr;
    if (!g_file_get_contents("src/sql_scripts/init.sql", &sql, nullptr, &error)) {
        g_warning("Cannot read schema: %s", error->message);
        g_error_free(error);
        return;
    }

    char *errmsg = nullptr;
    if (sqlite3_exec(db, sql, nullptr, nullptr, &errmsg) != SQLITE_OK) {
        g_warning("Schema failed: %s", errmsg);
        sqlite3_free(errmsg);
    }
    g_free(sql);
}

sqlite3 *database_open(const char *path) {
    const bool existed = g_file_test(path, G_FILE_TEST_EXISTS);

    sqlite3 *db = nullptr;
    if (sqlite3_open(path, &db) != SQLITE_OK) {
        g_warning("Cannot open database: %s", sqlite3_errmsg(db));
        sqlite3_close(db);
        return nullptr;
    }

    if (sqlite3_exec(db, "PRAGMA foreign_keys = ON;", nullptr, nullptr, nullptr) != SQLITE_OK) {
        g_warning("Cannot enable foreign keys: %s", sqlite3_errmsg(db));
        sqlite3_close(db);
        return nullptr;
    }

    if (!existed) {
        database_initialize(db);
    }

    return db;
}

char *database_query(sqlite3 *db, const char *sql) {
    sqlite3_stmt *stmt = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        g_warning("Query failed: %s", sqlite3_errmsg(db));
        return nullptr;
    }

    char *result = nullptr;
    const int rc = sqlite3_step(stmt);
    if (rc == SQLITE_ROW) {
        const auto text = (const char *) sqlite3_column_text(stmt, 0);
        result = text ? g_strdup(text) : nullptr;
    } else if (rc != SQLITE_DONE) {
        g_warning("Query failed: %s", sqlite3_errmsg(db));
    }

    sqlite3_finalize(stmt);
    return result;
}
