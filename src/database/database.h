#pragma once

#include <glib.h>
#include <sqlite3.h>

sqlite3* database_open(const char* path);

sqlite3_stmt* database_prepare(sqlite3* db, const char* script);

gboolean database_run(sqlite3* db, sqlite3_stmt* stmt);

gboolean database_run_ids(sqlite3* db, const char* script, gint64 first, gint64 second);

gint64 database_run_returning_id(sqlite3* db, sqlite3_stmt* stmt);

gboolean database_finish_query(sqlite3* db, sqlite3_stmt* stmt, int status);

gboolean database_begin(sqlite3* db);

gboolean database_end(sqlite3* db, gboolean success);

void database_bind_text(sqlite3_stmt* stmt, int index, const char* text);

char* database_column_text(sqlite3_stmt* stmt, int column);
