#pragma once

#include <sqlite3.h>

sqlite3 *database_open(const char *path);

char *database_query(sqlite3 *db, const char *sql);
