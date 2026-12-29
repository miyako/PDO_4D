/*
 * PDO_4D - internal declarations.
 *
 * Copyright (c) 2026 Keisuke Miyako
 * SPDX-License-Identifier: MIT
 */
#ifndef PDO_4D_INT_H
#define PDO_4D_INT_H

#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include "php.h"
#include "php_ini.h"
#include "ext/pdo/php_pdo.h"
#include "ext/pdo/php_pdo_driver.h"

/* The library is always compiled in from the pinned submodule, so its private
 * header is as stable as its public one. It is needed for the UTF-16 helpers
 * and to drop a connection whose reply stream can no longer be trusted. */
#include "fourd_int.h"

enum {
	/* The first two keep the values they had in PDO_4D 0.3. */
	PDO_4D_ATTR_CHARSET = PDO_ATTR_DRIVER_SPECIFIC,
	PDO_4D_ATTR_PREFERRED_IMAGE_TYPES,
	PDO_4D_ATTR_PAGE_SIZE,
	PDO_4D_ATTR_READ_TIMEOUT,
	PDO_4D_ATTR_TLS_ACTIVE,
	PDO_4D_ATTR_LEGACY_DATETIME
};

typedef struct {
	zend_long code;
	char *message; /* allocated with the persistence of its owner */
} pdo_4d_error;

typedef struct {
	FOURD *server;
	char *charset; /* NULL for UTF-8 */
	char *image_types; /* NULL for the format each picture is stored in */
	zend_ulong page_size;
	zend_ulong read_timeout; /* seconds, 0 waits forever */
	bool legacy_datetime;
	bool has_work; /* a statement has succeeded in the current transaction */
	zend_ulong unsettled; /* transactions that 4D may or may not have ended */
	pdo_4d_error error;
} pdo_4d_dbh;

/* ---- pdo_4d_sql.c ---- */
typedef struct {
	size_t offset;
	size_t length;
	zend_string *name; /* ":name", or NULL for "?" */
} pdo_4d_placeholder;

typedef struct {
	pdo_4d_placeholder *items;
	uint32_t count;
	bool named;
	const char *error; /* static text, NULL when the statement is usable */
	const char *sqlstate;
} pdo_4d_scan;

void pdo_4d_scan_sql(const char *sql, size_t length, pdo_4d_scan *scan);
void pdo_4d_scan_free(pdo_4d_scan *scan);
/* START, COMMIT or ROLLBACK, after any white space and comments. */
bool pdo_4d_controls_transaction(const char *sql);

/* ---- pdo_4d_driver.c ---- */
typedef struct {
	pdo_4d_dbh *H;
	zend_string *sql; /* UTF-8 */
	pdo_4d_scan scan;
	FOURD_RESULT *result;
	char *charset; /* NULL for UTF-8 */
	bool use_alternates; /* the server preferred the converted values */
	zend_long affected;
	pdo_4d_error error;
} pdo_4d_stmt;

extern const pdo_driver_t pdo_4d_driver;
extern const struct pdo_stmt_methods pdo_4d_stmt_methods;

void pdo_4d_clear_error(pdo_dbh_t *dbh, pdo_stmt_t *stmt);
void pdo_4d_set_error(pdo_dbh_t *dbh, pdo_stmt_t *stmt, const char *sqlstate,
	zend_long code, const char *message);
/* Record the library's last error and close the connection if it is unusable. */
void pdo_4d_server_error(pdo_dbh_t *dbh, pdo_stmt_t *stmt);
bool pdo_4d_check_connected(pdo_dbh_t *dbh, pdo_stmt_t *stmt);
/* Release the statement on the server; the buffered rows stay readable. */
void pdo_4d_close_on_server(pdo_4d_dbh *H, FOURD_RESULT *result);

/* Go around every statement; see the comment in pdo_4d_driver.c. The statement
 * must not be sent if the first fails, and has failed if the second does. */
typedef enum { PDO_4D_GUARD_NONE, PDO_4D_GUARD_FIRST, PDO_4D_GUARD_NESTED } pdo_4d_guard;
bool pdo_4d_guard_begin(pdo_dbh_t *dbh, pdo_stmt_t *stmt, const char *sql, pdo_4d_guard *guard);
bool pdo_4d_guard_end(pdo_dbh_t *dbh, pdo_stmt_t *stmt, pdo_4d_guard guard, bool ok);

bool pdo_4d_charset_is_utf8(const char *charset);
bool pdo_4d_charset_check(const char *charset);
/* Both return a new reference, or NULL with an exception pending. */
zend_string *pdo_4d_to_utf8(const char *charset, zend_string *text);
zend_string *pdo_4d_from_utf8(const char *charset, zend_string *text);

#endif /* PDO_4D_INT_H */
