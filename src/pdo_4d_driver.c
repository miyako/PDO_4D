/*
 * PDO_4D - connection handle.
 *
 * Copyright (c) 2026 Keisuke Miyako
 * SPDX-License-Identifier: MIT
 */
#include "pdo_4d_int.h"
#include "php_ini.h"
#include "php_network.h"
#include "zend_exceptions.h"

/* ------------------------------------------------------------------------ */
/* Errors                                                                   */
/* ------------------------------------------------------------------------ */

/* 4D describes most failures as "Failed to execute statement."; the number is
 * what tells them apart. SQLSTATEs are given where the library has none. */
static const struct {
	int code;
	const char *sqlstate;
	const char *detail;
} pdo_4d_known_errors[] = {
	{1101, "42S02", "table does not exist"},
	{1102, NULL, "column does not exist"},
	{1103, NULL, "table is not in the FROM clause"},
	{1104, NULL, "ambiguous column name"},
	{1108, NULL, "incompatible types"},
	{1110, NULL, "wrong number of parameters"},
	{1111, NULL, "incompatible parameter type"},
	{1112, NULL, "unknown function"},
	{1113, NULL, "division by zero"},
	{1124, NULL, "values of different types in one predicate"},
	{1132, NULL, "number of values does not match number of columns"},
	{1134, NULL, "column does not allow NULL"},
	{1136, "42S01", "table already exists"},
	{1203, NULL, "not implemented by 4D"},
	{1214, "22003", "value out of range"},
	{1248, "23000", "duplicate value in a unique column"},
	{1301, NULL, "syntax error or reserved word"},
};

static void free_error(pdo_4d_error *error, bool persistent)
{
	if (error->message) {
		pefree(error->message, persistent);
	}
	error->message = NULL;
	error->code = 0;
}

static pdo_4d_error *error_slot(pdo_dbh_t *dbh, pdo_stmt_t *stmt, bool *persistent)
{
	if (stmt && stmt->driver_data) {
		*persistent = false;
		return &((pdo_4d_stmt *)stmt->driver_data)->error;
	}
	*persistent = dbh->is_persistent;
	return dbh->driver_data ? &((pdo_4d_dbh *)dbh->driver_data)->error : NULL;
}

void pdo_4d_clear_error(pdo_dbh_t *dbh, pdo_stmt_t *stmt)
{
	bool persistent;
	pdo_4d_error *error = error_slot(dbh, stmt, &persistent);

	if (error) {
		free_error(error, persistent);
	}
}

void pdo_4d_set_error(pdo_dbh_t *dbh, pdo_stmt_t *stmt, const char *sqlstate,
	zend_long code, const char *message)
{
	bool persistent;
	pdo_4d_error *error = error_slot(dbh, stmt, &persistent);
	pdo_error_type *state = stmt ? &stmt->error_code : &dbh->error_code;

	strlcpy(*state, sqlstate, sizeof(*state));
	if (error) {
		char *copy = pestrdup(message, persistent);

		free_error(error, persistent);
		error->code = code;
		error->message = copy;
	}
}

/* After these the bytes that follow are not a reply header any more. */
static bool reply_stream_is_lost(FOURD *server)
{
	FOURD_LONG8 code = server->error_code;

	/* -1 is the library's own code: network failures and malformed replies. */
	if (code == -1) {
		return true;
	}
	/* The server refused the request before reading its parameters, and will
	 * take them for the next command. 3005 (unknown statement) is harmless. */
	if (code >= 3000 && code <= 3014 && code != 3005) {
		return true;
	}
	/* A cell carried an error; the rest of the page was left unread. */
	return strncmp(server->error_string, ZEND_STRL("server reported an error for")) == 0;
}

static void drop_connection(FOURD *server)
{
	if (server->connected) {
		fourd_socket_disconnect(server);
	}
}

void pdo_4d_server_error(pdo_dbh_t *dbh, pdo_stmt_t *stmt)
{
	FOURD *server = ((pdo_4d_dbh *)dbh->driver_data)->server;
	const char *sqlstate = server->error_code == -1 ? "08S01" : fourd_sqlstate(server);
	const char *detail = NULL;
	char message[ERROR_STRING_LENGTH + 128];
	size_t i;

	for (i = 0; i < sizeof(pdo_4d_known_errors) / sizeof(pdo_4d_known_errors[0]); i++) {
		if (pdo_4d_known_errors[i].code == server->error_code) {
			detail = pdo_4d_known_errors[i].detail;
			if (pdo_4d_known_errors[i].sqlstate) {
				sqlstate = pdo_4d_known_errors[i].sqlstate;
			}
			break;
		}
	}
	if (detail) {
		snprintf(message, sizeof(message), "%s (%s)", server->error_string, detail);
	} else {
		snprintf(message, sizeof(message), "%s", server->error_string);
	}
	pdo_4d_set_error(dbh, stmt, sqlstate, (zend_long)server->error_code, message);
	if (reply_stream_is_lost(server)) {
		drop_connection(server);
	}
}

bool pdo_4d_check_connected(pdo_dbh_t *dbh, pdo_stmt_t *stmt)
{
	pdo_4d_dbh *H = (pdo_4d_dbh *)dbh->driver_data;

	if (H->server->connected) {
		return true;
	}
	pdo_4d_set_error(dbh, stmt, "08S01", -1, "The connection to the 4D SQL server was lost");
	return false;
}

void pdo_4d_close_on_server(pdo_4d_dbh *H, FOURD_RESULT *result)
{
	if (result->id_statement == 0 || !H->server->connected) {
		return;
	}
	if (fourd_close_statement(result) != FOURD_OK && reply_stream_is_lost(H->server)) {
		drop_connection(H->server);
	}
	result->id_statement = 0;
}

static void pdo_4d_fetch_error(pdo_dbh_t *dbh, pdo_stmt_t *stmt, zval *info)
{
	bool persistent;
	pdo_4d_error *error = error_slot(dbh, stmt, &persistent);

	if (error && error->message) {
		add_next_index_long(info, error->code);
		add_next_index_string(info, error->message);
	}
}

/* ------------------------------------------------------------------------ */
/* Character sets                                                           */
/* ------------------------------------------------------------------------ */

bool pdo_4d_charset_is_utf8(const char *charset)
{
	return *charset == '\0' || strcasecmp(charset, "utf-8") == 0
		|| strcasecmp(charset, "utf8") == 0 || strcasecmp(charset, "utf8mb4") == 0;
}

/* UTF-8 is handled by the driver. Anything else goes through mbstring, looked
 * up at run time so that it is not a dependency of the extension. */
static zend_string *convert_charset(zend_string *text, const char *to, const char *from)
{
	zval function, result, args[3];
	zend_string *converted = NULL;

	ZVAL_STRING(&function, "mb_convert_encoding");
	ZVAL_STR_COPY(&args[0], text);
	ZVAL_STRING(&args[1], to);
	ZVAL_STRING(&args[2], from);
	ZVAL_UNDEF(&result);
	if (call_user_function(NULL, NULL, &function, &result, 3, args) == SUCCESS
			&& Z_TYPE(result) == IS_STRING && !EG(exception)) {
		converted = zend_string_copy(Z_STR(result));
	} else if (!EG(exception)) {
		zend_throw_error(NULL, "Cannot convert text from %s to %s", from, to);
	}
	zval_ptr_dtor(&result);
	zval_ptr_dtor(&args[0]);
	zval_ptr_dtor(&args[1]);
	zval_ptr_dtor(&args[2]);
	zval_ptr_dtor(&function);
	return converted;
}

bool pdo_4d_charset_check(const char *charset)
{
	zend_string *converted;

	if (!zend_hash_str_exists(CG(function_table), ZEND_STRL("mb_convert_encoding"))) {
		zend_throw_error(NULL, "PDO_4D needs the mbstring extension for charset %s", charset);
		return false;
	}
	converted = convert_charset(ZSTR_EMPTY_ALLOC(), "UTF-8", charset);
	if (!converted) {
		return false;
	}
	zend_string_release(converted);
	return true;
}

zend_string *pdo_4d_to_utf8(const char *charset, zend_string *text)
{
	return charset ? convert_charset(text, "UTF-8", charset) : zend_string_copy(text);
}

zend_string *pdo_4d_from_utf8(const char *charset, zend_string *text)
{
	return charset ? convert_charset(text, charset, "UTF-8") : zend_string_copy(text);
}

/* ------------------------------------------------------------------------ */
/* Handle methods                                                           */
/* ------------------------------------------------------------------------ */

static void pdo_4d_handle_closer(pdo_dbh_t *dbh)
{
	pdo_4d_dbh *H = (pdo_4d_dbh *)dbh->driver_data;

	if (!H) {
		return;
	}
	if (H->server) {
		fourd_free(H->server); /* logs out if still connected */
	}
	if (H->charset) {
		pefree(H->charset, dbh->is_persistent);
	}
	if (H->image_types) {
		pefree(H->image_types, dbh->is_persistent);
	}
	free_error(&H->error, dbh->is_persistent);
	pefree(H, dbh->is_persistent);
	dbh->driver_data = NULL;
}

static bool pdo_4d_handle_preparer(pdo_dbh_t *dbh, zend_string *sql, pdo_stmt_t *stmt,
	zval *driver_options)
{
	pdo_4d_dbh *H = (pdo_4d_dbh *)dbh->driver_data;
	pdo_4d_stmt *S;
	pdo_4d_scan scan;
	zend_string *utf8;

	pdo_4d_clear_error(dbh, NULL);
	if (pdo_attr_lval(driver_options, PDO_ATTR_CURSOR, PDO_CURSOR_FWDONLY) != PDO_CURSOR_FWDONLY) {
		pdo_4d_set_error(dbh, NULL, "HYC00", 0, "Only forward-only cursors are supported");
		return false;
	}
	utf8 = pdo_4d_to_utf8(H->charset, sql);
	if (!utf8) {
		return false;
	}
	pdo_4d_scan_sql(ZSTR_VAL(utf8), ZSTR_LEN(utf8), &scan);
	if (scan.error) {
		pdo_4d_set_error(dbh, NULL, scan.sqlstate, 0, scan.error);
		pdo_4d_scan_free(&scan);
		zend_string_release(utf8);
		return false;
	}

	S = ecalloc(1, sizeof(*S));
	S->H = H;
	S->sql = utf8;
	S->scan = scan;
	S->charset = H->charset ? estrdup(H->charset) : NULL;
	stmt->driver_data = S;
	stmt->methods = &pdo_4d_stmt_methods;
	stmt->supports_placeholders = PDO_PLACEHOLDER_POSITIONAL | PDO_PLACEHOLDER_NAMED;
	return true;
}

static zend_long run_statement(pdo_dbh_t *dbh, pdo_stmt_t *stmt, const char *sql)
{
	pdo_4d_dbh *H = (pdo_4d_dbh *)dbh->driver_data;
	FOURD_RESULT *result;
	zend_long affected = 0;

	if (!pdo_4d_check_connected(dbh, stmt)) {
		return -1;
	}
	result = fourd_query(H->server, sql);
	if (!result) {
		pdo_4d_server_error(dbh, stmt);
		return -1;
	}
	if (result->resultType == UPDATE_COUNT) {
		affected = (zend_long)fourd_affected_rows(H->server);
	}
	pdo_4d_close_on_server(H, result);
	fourd_free_result(result);
	return affected < 0 ? 0 : affected;
}

/* For what the driver does on its own: the error to report is another one. If
 * it fails, the connection goes, and 4D rolls back whatever is open. */
static void send_quietly(pdo_4d_dbh *H, const char *sql)
{
	FOURD_RESULT *result;

	if (!H->server->connected) {
		return;
	}
	result = fourd_query(H->server, sql);
	if (result) {
		pdo_4d_close_on_server(H, result);
		fourd_free_result(result);
	} else {
		drop_connection(H->server);
	}
}

/*
 * When a statement fails, 4D usually rolls back the innermost transaction and
 * ends it without a word. What follows would be stored at once, and ROLLBACK
 * would have nothing left to undo. So a transaction of its own goes around each
 * statement, and an error costs no more than that one.
 *
 * Not every error ends it: a statement that cannot be parsed (1301) does not,
 * and neither does an error in a row, whose number can be the same as that of
 * an error that does. There is no way to ask. But a COMMIT or ROLLBACK too many
 * is harmless, so the doubtful ones are counted and settled with the last.
 *
 * As long as nothing has succeeded there is nothing to lose, and the statement
 * goes without; if it fails, the transaction is started anew.
 *
 * With START TRANSACTION an application can nest transactions itself. There a
 * COMMIT too many would end the outer one, so an error undoes all of them, and
 * nothing is accepted until each has been rolled back.
 *
 * Outside of a transaction, 4D keeps the rows that a statement had changed
 * before it failed. One around the statement prevents that as well.
 */
bool pdo_4d_guard_begin(pdo_dbh_t *dbh, pdo_stmt_t *stmt, pdo_4d_kind kind)
{
	pdo_4d_dbh *H = (pdo_4d_dbh *)dbh->driver_data;

	if (H->undone && kind != PDO_4D_ROLLBACK) {
		pdo_4d_set_error(dbh, stmt, "25P02", 0,
			"An error has undone the nested transactions; roll back each of them first");
		return false;
	}
	switch (kind) {
		case PDO_4D_START:
		case PDO_4D_COMMIT:
		case PDO_4D_ROLLBACK:
			return true;
		default:
			if (H->depth == 0 ? kind == PDO_4D_CHANGES_ROWS : H->depth == 1 && H->has_work) {
				return run_statement(dbh, stmt, "START TRANSACTION") >= 0;
			}
			return true;
	}
}

/* The connection's state is still what it was in pdo_4d_guard_begin(). */
bool pdo_4d_guard_end(pdo_dbh_t *dbh, pdo_stmt_t *stmt, pdo_4d_kind kind, bool ok)
{
	pdo_4d_dbh *H = (pdo_4d_dbh *)dbh->driver_data;

	switch (kind) {
		case PDO_4D_START:
			if (ok && H->depth++ == 0) {
				H->has_work = false;
				H->unsettled = 0;
			}
			return ok;

		case PDO_4D_COMMIT:
		case PDO_4D_ROLLBACK:
			if (!ok || H->depth == 0) {
				return ok;
			}
			if (--H->depth == 0) {
				H->undone = false;
				for (; ok && H->unsettled > 0; H->unsettled--) {
					ok = run_statement(dbh, stmt,
						kind == PDO_4D_COMMIT ? "COMMIT TRANSACTION" : "ROLLBACK TRANSACTION") >= 0;
				}
			} else if (kind == PDO_4D_COMMIT) {
				H->has_work = true; /* that of the inner one */
			}
			return ok;

		default:
			break;
	}
	if (H->depth == 0) {
		if (kind != PDO_4D_CHANGES_ROWS) {
			return ok;
		}
		if (ok) {
			return run_statement(dbh, stmt, "COMMIT TRANSACTION") >= 0;
		}
		send_quietly(H, "ROLLBACK TRANSACTION");
	} else if (H->depth == 1) {
		if (ok) {
			bool nested = H->has_work;

			H->has_work = true;
			return !nested || run_statement(dbh, stmt, "COMMIT TRANSACTION") >= 0;
		}
		H->unsettled++;
		if (!H->has_work) {
			send_quietly(H, "START TRANSACTION");
		}
	} else if (!ok) {
		zend_ulong open = H->depth + H->unsettled;

		for (; open > 0; open--) {
			send_quietly(H, "ROLLBACK TRANSACTION");
		}
		H->unsettled = 0;
		H->undone = true;
	}
	return ok;
}

/* Ends all that is open, whether it was started here or in SQL. */
static bool end_transaction(pdo_dbh_t *dbh, const char *sql)
{
	pdo_4d_dbh *H = (pdo_4d_dbh *)dbh->driver_data;
	zend_ulong open = H->undone ? 0 : (H->depth > 0 ? H->depth : 1) + H->unsettled;

	pdo_4d_clear_error(dbh, NULL);
	for (; open > 0; open--) {
		if (run_statement(dbh, NULL, sql) < 0) {
			return false;
		}
	}
	H->depth = 0;
	H->unsettled = 0;
	H->undone = false;
	return true;
}

static zend_long pdo_4d_handle_doer(pdo_dbh_t *dbh, const zend_string *sql)
{
	pdo_4d_dbh *H = (pdo_4d_dbh *)dbh->driver_data;
	pdo_4d_scan scan;
	zend_string *utf8;
	zend_long affected = -1;

	pdo_4d_clear_error(dbh, NULL);
	utf8 = pdo_4d_to_utf8(H->charset, (zend_string *)sql);
	if (!utf8) {
		return -1;
	}
	pdo_4d_scan_sql(ZSTR_VAL(utf8), ZSTR_LEN(utf8), &scan);
	if (scan.error) {
		pdo_4d_set_error(dbh, NULL, scan.sqlstate, 0, scan.error);
	} else {
		if (pdo_4d_guard_begin(dbh, NULL, scan.kind)) {
			affected = run_statement(dbh, NULL, ZSTR_VAL(utf8));
			if (!pdo_4d_guard_end(dbh, NULL, scan.kind, affected >= 0)) {
				affected = -1;
			}
		}
	}
	pdo_4d_scan_free(&scan);
	zend_string_release(utf8);
	return affected;
}

static zend_string *pdo_4d_handle_quoter(pdo_dbh_t *dbh, const zend_string *unquoted,
	enum pdo_param_type paramtype)
{
	const char *in = ZSTR_VAL(unquoted);
	size_t length = ZSTR_LEN(unquoted);
	size_t quotes = 0, i;
	zend_string *quoted;
	char *out;

	if (PDO_PARAM_TYPE(paramtype) == PDO_PARAM_LOB) {
		static const char digits[] = "0123456789ABCDEF";

		quoted = zend_string_safe_alloc(length, 2, 3, 0);
		out = ZSTR_VAL(quoted);
		*out++ = 'X';
		*out++ = '\'';
		for (i = 0; i < length; i++) {
			*out++ = digits[(unsigned char)in[i] >> 4];
			*out++ = digits[(unsigned char)in[i] & 15];
		}
	} else {
		if (memchr(in, '\0', length)) {
			return NULL; /* has no representation in a 4D SQL literal */
		}
		for (i = 0; i < length; i++) {
			quotes += in[i] == '\'';
		}
		quoted = zend_string_safe_alloc(1, length, quotes + 2, 0);
		out = ZSTR_VAL(quoted);
		*out++ = '\'';
		for (i = 0; i < length; i++) {
			if (in[i] == '\'') {
				*out++ = '\'';
			}
			*out++ = in[i];
		}
	}
	*out++ = '\'';
	*out = '\0';
	return quoted;
}

static bool pdo_4d_handle_begin(pdo_dbh_t *dbh)
{
	pdo_4d_clear_error(dbh, NULL);
	return pdo_4d_guard_end(dbh, NULL, PDO_4D_START, run_statement(dbh, NULL, "START TRANSACTION") >= 0);
}

static bool pdo_4d_handle_commit(pdo_dbh_t *dbh)
{
	if (!pdo_4d_guard_begin(dbh, NULL, PDO_4D_COMMIT)) {
		return false;
	}
	return end_transaction(dbh, "COMMIT TRANSACTION");
}

static bool pdo_4d_handle_rollback(pdo_dbh_t *dbh)
{
	return end_transaction(dbh, "ROLLBACK TRANSACTION");
}

/* PDO only knows of the transactions that were started through it. */
static bool pdo_4d_handle_in_transaction(pdo_dbh_t *dbh)
{
	return dbh->in_txn || ((pdo_4d_dbh *)dbh->driver_data)->depth > 0;
}

static void apply_read_timeout(pdo_4d_dbh *H)
{
	if (H->server->connected) {
#ifdef PHP_WIN32
		DWORD timeout = (DWORD)(H->read_timeout * 1000);
#else
		struct timeval timeout = {0};
		timeout.tv_sec = (time_t)H->read_timeout;
#endif
		setsockopt(H->server->socket, SOL_SOCKET, SO_RCVTIMEO, (const char *)&timeout, sizeof(timeout));
	}
}

static bool pdo_4d_handle_set_attribute(pdo_dbh_t *dbh, zend_long attr, zval *val)
{
	pdo_4d_dbh *H = (pdo_4d_dbh *)dbh->driver_data;
	zend_long lval;
	bool bval;

	pdo_4d_clear_error(dbh, NULL);
	switch (attr) {
		case PDO_ATTR_EMULATE_PREPARES:
			/* Often switched off on principle; it is never on. */
			return pdo_get_bool_param(&bval, val) && !bval;

		case PDO_4D_ATTR_CHARSET: {
			zend_string *charset = zval_try_get_string(val);
			bool utf8, ok;

			if (!charset) {
				return false;
			}
			utf8 = pdo_4d_charset_is_utf8(ZSTR_VAL(charset));
			ok = utf8 || pdo_4d_charset_check(ZSTR_VAL(charset));
			if (ok) {
				if (H->charset) {
					pefree(H->charset, dbh->is_persistent);
				}
				H->charset = utf8 ? NULL : pestrdup(ZSTR_VAL(charset), dbh->is_persistent);
			}
			zend_string_release(charset);
			return ok;
		}

		case PDO_4D_ATTR_PREFERRED_IMAGE_TYPES: {
			/* Part of the login. PDO passes the constructor's options here
			 * again, so the value in use is accepted. */
			zend_string *types = zval_try_get_string(val);
			bool same;

			if (!types) {
				return false;
			}
			same = strcmp(ZSTR_VAL(types), H->image_types ? H->image_types : "") == 0;
			zend_string_release(types);
			if (!same) {
				pdo_4d_set_error(dbh, NULL, "HYC00", 0,
					"The preferred image types are part of the login; pass them to the constructor");
			}
			return same;
		}

		case PDO_4D_ATTR_READ_TIMEOUT:
			if (!pdo_get_long_param(&lval, val)) {
				return false;
			}
			if (lval < 0 || lval > INT_MAX / 1000) {
				zend_value_error("The read timeout must be between 0 and %d seconds", INT_MAX / 1000);
				return false;
			}
			H->read_timeout = (zend_ulong)lval;
			apply_read_timeout(H);
			return true;

		case PDO_4D_ATTR_PAGE_SIZE:
			if (!pdo_get_long_param(&lval, val)) {
				return false;
			}
			if (lval < 1 || lval > INT_MAX) {
				zend_value_error("The page size must be between 1 and %d rows", INT_MAX);
				return false;
			}
			H->page_size = (zend_ulong)lval;
			fourd_internal(H->server)->options.fetch_page_size = (unsigned int)lval;
			return true;

		case PDO_4D_ATTR_LEGACY_DATETIME:
			if (!pdo_get_bool_param(&bval, val)) {
				return false;
			}
			H->legacy_datetime = bval;
			return true;

		default:
			return false;
	}
}

static int pdo_4d_handle_get_attribute(pdo_dbh_t *dbh, zend_long attr, zval *val)
{
	pdo_4d_dbh *H = (pdo_4d_dbh *)dbh->driver_data;

	switch (attr) {
		case PDO_ATTR_CLIENT_VERSION:
			ZVAL_STRING(val, "lib4d_sql " FOURD_VERSION_STRING);
			return 1;
		case PDO_ATTR_CONNECTION_STATUS:
			ZVAL_STRING(val, H->server->connected ? "Connected" : "Disconnected");
			return 1;
		case PDO_ATTR_EMULATE_PREPARES:
			ZVAL_FALSE(val);
			return 1;
		case PDO_ATTR_AUTOCOMMIT:
			ZVAL_BOOL(val, !pdo_4d_handle_in_transaction(dbh));
			return 1;
		case PDO_4D_ATTR_CHARSET:
			ZVAL_STRING(val, H->charset ? H->charset : "UTF-8");
			return 1;
		case PDO_4D_ATTR_PREFERRED_IMAGE_TYPES:
			ZVAL_STRING(val, H->image_types ? H->image_types : "");
			return 1;
		case PDO_4D_ATTR_PAGE_SIZE:
			ZVAL_LONG(val, (zend_long)H->page_size);
			return 1;
		case PDO_4D_ATTR_READ_TIMEOUT:
			ZVAL_LONG(val, (zend_long)H->read_timeout);
			return 1;
		case PDO_4D_ATTR_TLS_ACTIVE:
			ZVAL_BOOL(val, fourd_is_tls_active(H->server));
			return 1;
		case PDO_4D_ATTR_LEGACY_DATETIME:
			ZVAL_BOOL(val, H->legacy_datetime);
			return 1;
		default:
			return 0;
	}
}

static zend_result pdo_4d_handle_check_liveness(pdo_dbh_t *dbh)
{
	pdo_4d_dbh *H = (pdo_4d_dbh *)dbh->driver_data;

	/* The server only ever answers, so an idle connection has nothing to
	 * read. If it does, it was closed or has lost its place. */
	if (!H->server->connected || php_pollfd_for_ms(H->server->socket, PHP_POLLREADABLE, 0) != 0) {
		return FAILURE;
	}
	return SUCCESS;
}

static const struct pdo_dbh_methods pdo_4d_dbh_methods = {
	.closer = pdo_4d_handle_closer,
	.preparer = pdo_4d_handle_preparer,
	.doer = pdo_4d_handle_doer,
	.quoter = pdo_4d_handle_quoter,
	.begin = pdo_4d_handle_begin,
	.commit = pdo_4d_handle_commit,
	.rollback = pdo_4d_handle_rollback,
	.set_attribute = pdo_4d_handle_set_attribute,
	.fetch_err = pdo_4d_fetch_error,
	.get_attribute = pdo_4d_handle_get_attribute,
	.check_liveness = pdo_4d_handle_check_liveness,
	.in_transaction = pdo_4d_handle_in_transaction,
};

/* ------------------------------------------------------------------------ */
/* Connecting                                                               */
/* ------------------------------------------------------------------------ */

enum {
	DSN_HOST, DSN_PORT, DSN_DBNAME, DSN_CHARSET, DSN_USER, DSN_PASSWORD,
	DSN_CONNECT_TIMEOUT, DSN_READ_TIMEOUT, DSN_PAGE_SIZE, DSN_IMAGE_TYPES,
	DSN_SSLMODE, DSN_SSL_CA, DSN_SSL_CERT, DSN_SSL_KEY, DSN_SSL_HOSTNAME,
	DSN_COUNT
};

static bool connect_failed(pdo_dbh_t *dbh, const char *sqlstate, zend_long code, const char *message)
{
	char *copy = estrdup(message);

	if (code < 0) {
		code = 0; /* the library's -1 says nothing, and PDO would make it 4294967295 */
	}
	strlcpy(dbh->error_code, sqlstate, sizeof(dbh->error_code));
	pdo_throw_exception((unsigned int)code, copy, &dbh->error_code);
	efree(copy);
	return false;
}

static bool parse_number(pdo_dbh_t *dbh, const char *name, const char *text, zend_long min,
	zend_long max, zend_ulong *number)
{
	zend_long value;
	double ignored;
	char message[128];

	if (is_numeric_string(text, strlen(text), &value, &ignored, false) == IS_LONG
			&& value >= min && value <= max) {
		*number = (zend_ulong)value;
		return true;
	}
	snprintf(message, sizeof(message), "Invalid %s in the DSN: expected a number from " ZEND_LONG_FMT " to " ZEND_LONG_FMT,
		name, min, max);
	return connect_failed(dbh, "HY000", 0, message);
}

static bool parse_sslmode(const char *text, FOURD_TLS_MODE *mode)
{
	static const struct {
		const char *name;
		FOURD_TLS_MODE mode;
	} modes[] = {
		{"disabled", FOURD_TLS_DISABLED}, {"disable", FOURD_TLS_DISABLED},
		{"preferred", FOURD_TLS_PREFERRED}, {"prefer", FOURD_TLS_PREFERRED},
		{"required", FOURD_TLS_REQUIRED}, {"require", FOURD_TLS_REQUIRED},
		{"verify_ca", FOURD_TLS_VERIFY_CA}, {"verify-ca", FOURD_TLS_VERIFY_CA},
		{"verify_full", FOURD_TLS_VERIFY_FULL}, {"verify-full", FOURD_TLS_VERIFY_FULL},
	};
	size_t i;

	for (i = 0; i < sizeof(modes) / sizeof(modes[0]); i++) {
		if (strcasecmp(text, modes[i].name) == 0) {
			*mode = modes[i].mode;
			return true;
		}
	}
	return false;
}

/* fourd_connect_ex() cannot tell the server which picture formats to send: it
 * always asks for JPEG, and 4D then returns every other picture as NULL. */
static int open_connection(pdo_4d_dbh *H, const char *host, unsigned int port, const char *user,
	const char *password, const FOURD_OPTIONS *options)
{
	FOURD *server = H->server;
	FOURD_INTERNAL *internal = fourd_internal(server);
	int status;

	internal->options = *options;
	internal->port = port;
	internal->host = strdup(host);
	internal->tls_hostname = options->tls_hostname ? strdup(options->tls_hostname) : NULL;
	snprintf(internal->protocol_version, sizeof(internal->protocol_version), "13.0");
	internal->options.protocol_version = internal->protocol_version;

	status = fourd_socket_connect(server, host, port, options->connect_timeout_ms);
	if (status == FOURD_OK && options->tls_mode != FOURD_TLS_DISABLED) {
		status = fourd_tls_start(server, options->tls_mode);
		if (status != FOURD_OK && options->tls_mode == FOURD_TLS_PREFERRED) {
			fourd_socket_disconnect(server);
			status = fourd_socket_connect(server, host, port, options->connect_timeout_ms);
			if (status == FOURD_OK) {
				server->tls_active = 0;
				fourd_set_error(server, 0, "");
			}
		}
	}
	if (status == FOURD_OK) {
		status = fourd_protocol_login(server, user, password, H->image_types ? H->image_types : "");
	}
	if (status != FOURD_OK) {
		fourd_socket_disconnect(server);
	}
	/* These point into the DSN, which is about to be freed. */
	internal->options.tls_ca_file = internal->options.tls_cert_file = NULL;
	internal->options.tls_key_file = internal->options.tls_hostname = NULL;
	return status;
}

static bool set_image_types(pdo_dbh_t *dbh, pdo_4d_dbh *H, const char *types)
{
	if (types[strspn(types, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 .-+/")] != '\0') {
		return connect_failed(dbh, "HY000", 0,
			"Invalid preferred image types: expected names separated by spaces, such as \"png jpg\"");
	}
	H->image_types = *types ? pestrdup(types, dbh->is_persistent) : NULL;
	return true;
}

/* A thread-safe PHP has a working directory of its own, which OpenSSL does not
 * know about. */
static const char *absolute_path(const char *path, char *buffer)
{
	return path && *path ? expand_filepath(path, buffer) : NULL;
}

static bool connect_with(pdo_dbh_t *dbh, pdo_4d_dbh *H, struct pdo_data_src_parser *vars,
	zval *driver_options)
{
	FOURD_OPTIONS options;
	zend_ulong port, timeout;
	zend_long seconds;
	const char *user = dbh->username ? dbh->username : vars[DSN_USER].optval;
	const char *password = dbh->password ? dbh->password : vars[DSN_PASSWORD].optval;
	const char *ca = vars[DSN_SSL_CA].optval;
	const char *cert = vars[DSN_SSL_CERT].optval;
	const char *key = vars[DSN_SSL_KEY].optval;
	char ca_path[MAXPATHLEN], cert_path[MAXPATHLEN], key_path[MAXPATHLEN];
	zend_string *image_types;
	bool valid;
	int i;

	fourd_options_init(&options);
	if (!parse_number(dbh, "port", vars[DSN_PORT].optval, 1, 65535, &port)
			|| !parse_number(dbh, "connect_timeout", vars[DSN_CONNECT_TIMEOUT].optval, 1, INT_MAX / 1000, &timeout)
			|| !parse_number(dbh, "read_timeout", vars[DSN_READ_TIMEOUT].optval, 0, INT_MAX / 1000, &H->read_timeout)
			|| !parse_number(dbh, "page_size", vars[DSN_PAGE_SIZE].optval, 1, INT_MAX, &H->page_size)) {
		return false;
	}

	/* Constructor options win over the DSN. */
	seconds = pdo_attr_lval(driver_options, PDO_ATTR_TIMEOUT, (zend_long)timeout);
	if (seconds < 1 || seconds > INT_MAX / 1000) {
		return connect_failed(dbh, "HY000", 0, "PDO::ATTR_TIMEOUT must be a positive number of seconds");
	}
	H->read_timeout = (zend_ulong)MAX(0, MIN(INT_MAX / 1000,
		pdo_attr_lval(driver_options, PDO_4D_ATTR_READ_TIMEOUT, (zend_long)H->read_timeout)));
	H->page_size = (zend_ulong)MAX(1, MIN(INT_MAX,
		pdo_attr_lval(driver_options, PDO_4D_ATTR_PAGE_SIZE, (zend_long)H->page_size)));

	if (!parse_sslmode(vars[DSN_SSLMODE].optval, &options.tls_mode)) {
		return connect_failed(dbh, "HY000", 0,
			"Invalid sslmode in the DSN: expected disabled, preferred, required, verify_ca or verify_full");
	}
	if (!*ca) {
		ca = zend_ini_string("openssl.cafile", sizeof("openssl.cafile") - 1, 0); /* same default as PHP's own streams */
	}
	if (*cert && !*key) {
		key = cert;
	}
	if (options.tls_mode != FOURD_TLS_DISABLED) {
		options.tls_ca_file = absolute_path(ca, ca_path);
		options.tls_cert_file = absolute_path(cert, cert_path);
		options.tls_key_file = *cert ? absolute_path(key, key_path) : NULL;
		if ((options.tls_ca_file && php_check_open_basedir(options.tls_ca_file))
				|| (options.tls_cert_file && php_check_open_basedir(options.tls_cert_file))
				|| (options.tls_key_file && php_check_open_basedir(options.tls_key_file))) {
			return connect_failed(dbh, "HY000", 0, "A certificate file is outside open_basedir");
		}
	}
	options.tls_hostname = *vars[DSN_SSL_HOSTNAME].optval ? vars[DSN_SSL_HOSTNAME].optval : NULL;
	options.connect_timeout_ms = (unsigned int)seconds * 1000;
	options.fetch_page_size = (unsigned int)H->page_size;

	if (!pdo_4d_charset_is_utf8(vars[DSN_CHARSET].optval)) {
		if (!pdo_4d_charset_check(vars[DSN_CHARSET].optval)) {
			return false;
		}
		H->charset = pestrdup(vars[DSN_CHARSET].optval, dbh->is_persistent);
	}

	image_types = pdo_attr_strval(driver_options, PDO_4D_ATTR_PREFERRED_IMAGE_TYPES, NULL);
	valid = set_image_types(dbh, H, image_types ? ZSTR_VAL(image_types) : vars[DSN_IMAGE_TYPES].optval);
	if (image_types) {
		zend_string_release(image_types);
	}
	if (!valid) {
		return false;
	}

	H->server = fourd_init();
	if (!H->server) {
		return connect_failed(dbh, "HY001", 0, "Cannot initialize the 4D SQL client library");
	}
	i = open_connection(H, vars[DSN_HOST].optval, (unsigned int)port, user, password, &options);
	if (i != FOURD_OK) {
		/* The server answers a bad login with its "ambiguous alias" number. */
		const char *sqlstate = H->server->error_code == 1105 ? "28000" : "08001";

		return connect_failed(dbh, sqlstate, (zend_long)H->server->error_code, H->server->error_string);
	}
	apply_read_timeout(H);
	return true;
}

static int pdo_4d_handle_factory(pdo_dbh_t *dbh, zval *driver_options)
{
	char default_timeout[MAX_LENGTH_OF_LONG + 1];
	struct pdo_data_src_parser vars[DSN_COUNT] = {
		{"host", "localhost", 0},
		{"port", "19812", 0},
		{"dbname", "", 0}, /* accepted and ignored: a server has one database */
		{"charset", "UTF-8", 0},
		{"user", "", 0},
		{"password", "", 0},
		{"connect_timeout", default_timeout, 0},
		{"read_timeout", "0", 0},
		{"page_size", "100", 0},
		{"image_types", "", 0},
		{"sslmode", "disabled", 0},
		{"ssl_ca", "", 0},
		{"ssl_cert", "", 0},
		{"ssl_key", "", 0},
		{"ssl_hostname", "", 0},
	};
	zend_long timeout = zend_ini_long("pdo_4d.timeout", sizeof("pdo_4d.timeout") - 1, 0);
	pdo_4d_dbh *H = pecalloc(1, sizeof(*H), dbh->is_persistent);
	bool connected;
	int i;

	snprintf(default_timeout, sizeof(default_timeout), ZEND_LONG_FMT, timeout > 0 ? timeout : 30);
	php_pdo_parse_data_source(dbh->data_source, dbh->data_source_len, vars, DSN_COUNT);

	dbh->driver_data = H;
	connected = connect_with(dbh, H, vars, driver_options);
	for (i = 0; i < DSN_COUNT; i++) {
		if (vars[i].freeme) {
			ZEND_SECURE_ZERO(vars[i].optval, strlen(vars[i].optval));
			efree(vars[i].optval);
		}
	}
	/* Set even on failure: PDO frees the handle through its closer. */
	dbh->methods = &pdo_4d_dbh_methods;
	dbh->alloc_own_columns = 1;
	dbh->max_escaped_char_length = 2;
	return connected;
}

const pdo_driver_t pdo_4d_driver = {
	PDO_DRIVER_HEADER(4D),
	pdo_4d_handle_factory
};
