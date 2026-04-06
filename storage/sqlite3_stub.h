#pragma once
// Minimal SQLite3 declarations for the Latency Forensics Engine.
// The actual implementation comes from libsqlite3.so.0 at link time.
#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

typedef struct sqlite3 sqlite3;
typedef struct sqlite3_stmt sqlite3_stmt;
typedef long long sqlite3_int64;

#define SQLITE_OK   0
#define SQLITE_ROW  100
#define SQLITE_DONE 101

// SQLITE_TRANSIENT is a destructor callback sentinel meaning "copy the string now"
typedef void (*sqlite3_destructor_type)(void*);
#define SQLITE_TRANSIENT ((sqlite3_destructor_type)(-1))

int  sqlite3_open(const char* filename, sqlite3** ppDb);
int  sqlite3_close(sqlite3* db);
int  sqlite3_exec(sqlite3* db, const char* sql,
                  int(*cb)(void*,int,char**,char**), void* arg, char** errmsg);
void sqlite3_free(void* ptr);
int  sqlite3_prepare_v2(sqlite3* db, const char* sql, int nByte,
                        sqlite3_stmt** ppStmt, const char** pzTail);
int  sqlite3_step(sqlite3_stmt* pStmt);
int  sqlite3_finalize(sqlite3_stmt* pStmt);
int  sqlite3_bind_int(sqlite3_stmt*, int, int);
int  sqlite3_bind_int64(sqlite3_stmt*, int, sqlite3_int64);
int  sqlite3_bind_double(sqlite3_stmt*, int, double);
int  sqlite3_bind_text(sqlite3_stmt*, int, const char*, int n, sqlite3_destructor_type);
sqlite3_int64 sqlite3_last_insert_rowid(sqlite3* db);
const char* sqlite3_errmsg(sqlite3* db);
int  sqlite3_column_int(sqlite3_stmt*, int iCol);
sqlite3_int64 sqlite3_column_int64(sqlite3_stmt*, int iCol);
double sqlite3_column_double(sqlite3_stmt*, int iCol);
const unsigned char* sqlite3_column_text(sqlite3_stmt*, int iCol);

#ifdef __cplusplus
}
#endif
