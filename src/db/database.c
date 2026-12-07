#include <glib.h>
#include "database.h"

sqlite3 *database_open(const char *path) {
    sqlite3 *db = nullptr;
    if (sqlite3_open(path, &db) != SQLITE_OK) {
        g_warning("Cannot open database: %s", sqlite3_errmsg(db));
        sqlite3_close(db);
        return nullptr;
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
    int rc = sqlite3_step(stmt);
    if (rc == SQLITE_ROW) {
        const char *text = (const char *) sqlite3_column_text(stmt, 0);
        result = text ? g_strdup(text) : nullptr;
    } else if (rc != SQLITE_DONE) {
        g_warning("Query failed: %s", sqlite3_errmsg(db));
    }

    sqlite3_finalize(stmt);
    return result;
}
