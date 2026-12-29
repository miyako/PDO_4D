/*
 * PDO_4D - statement handle.
 *
 * The 4D SQL server has no separate "prepare" step: text, parameter types and
 * values travel together on every execution. That leaves room to adapt the
 * request to the values, which 4D requires in two cases.
 *
 *  - It rejects NULL parameters (error 1110), so NULL is written into the SQL.
 *  - It does not convert between text and numbers (error 1108), while PDO
 *    turns everything passed to execute() into text. The original PHP types
 *    are recovered where possible, and if the server still finds a type
 *    incompatible, the statement is sent once more with the values that PDO
 *    leaves ambiguous converted the other way. The check happens before the
 *    statement runs, so nothing is executed twice.
 *
 * Copyright (c) 2026 Keisuke Miyako
 * SPDX-License-Identifier: MIT
 */
#include "pdo_4d_int.h"
#include "ext/standard/html.h"
#include "php_streams.h"

/* ------------------------------------------------------------------------ */
/* Parameter values                                                         */
/* ------------------------------------------------------------------------ */

typedef enum {
	VALUE_NULL, VALUE_BOOL, VALUE_LONG, VALUE_DOUBLE, VALUE_TEXT, VALUE_BLOB
} value_kind;

typedef struct {
	value_kind kind;
	union {
		zend_long lval; /* also VALUE_BOOL */
		double dval;
		zend_string *str; /* owned; UTF-8 for VALUE_TEXT */
	} u;
} value;

typedef struct {
	value first;
	value alternate;
	bool has_alternate;
} parameter;

static void free_value(value *v)
{
	if (v->kind == VALUE_TEXT || v->kind == VALUE_BLOB) {
		zend_string_release(v->u.str);
	}
	v->kind = VALUE_NULL;
}

static void free_parameters(parameter *params, uint32_t count)
{
	uint32_t i;

	for (i = 0; i < count; i++) {
		free_value(&params[i].first);
		free_value(&params[i].alternate);
	}
	if (params) {
		efree(params);
	}
}

static bool statement_failed(pdo_stmt_t *stmt, const char *sqlstate, const char *message)
{
	pdo_4d_set_error(stmt->dbh, stmt, sqlstate, 0, message);
	return false;
}

static bool is_valid_utf8(const zend_string *text)
{
	size_t cursor = 0;
	zend_result status = SUCCESS;

	while (cursor < ZSTR_LEN(text)) {
		if ((unsigned char)ZSTR_VAL(text)[cursor] < 0x80) {
			cursor++;
			continue;
		}
		php_next_utf8_char((const unsigned char *)ZSTR_VAL(text), ZSTR_LEN(text), &cursor, &status);
		if (status != SUCCESS) {
			return false;
		}
	}
	return true;
}

static bool set_text(pdo_stmt_t *stmt, value *v, zend_string *text)
{
	pdo_4d_stmt *S = (pdo_4d_stmt *)stmt->driver_data;
	zend_string *utf8 = pdo_4d_to_utf8(S->charset, text);

	if (!utf8) {
		return false;
	}
	if (!is_valid_utf8(utf8)) {
		zend_string_release(utf8);
		return statement_failed(stmt, "22021", "A text parameter is not valid UTF-8; bind binary data as PDO::PARAM_LOB");
	}
	v->kind = VALUE_TEXT;
	v->u.str = utf8;
	return true;
}

/* A number the way PHP or a person would write it: not " 1", not "007". */
static bool parse_canonical_number(const zend_string *text, value *v)
{
	const char *s = ZSTR_VAL(text);
	size_t length = ZSTR_LEN(text);
	size_t sign = length > 0 && s[0] == '-';

	if (length <= sign || s[sign] < '0' || s[sign] > '9' || s[length - 1] < '0' || s[length - 1] > '9'
			|| (s[sign] == '0' && length > sign + 1 && s[sign + 1] != '.')) {
		return false;
	}
	switch (is_numeric_string(s, length, &v->u.lval, &v->u.dval, false)) {
		case IS_LONG:
			v->kind = VALUE_LONG;
			return true;
		case IS_DOUBLE:
			v->kind = VALUE_DOUBLE;
			return true;
		default:
			return false;
	}
}

/* PDO converts the values of execute([...]) to strings before the driver sees
 * them, but the array itself is still an argument of the running call. */
static zval *original_argument(pdo_stmt_t *stmt, const struct pdo_bound_param_data *param)
{
	zend_execute_data *call = EG(current_execute_data);
	zval *arg, *found;
	HashTable *array;

	if (!call || !call->func || call->func->type != ZEND_INTERNAL_FUNCTION
			|| Z_TYPE(call->This) != IS_OBJECT || Z_OBJ(call->This) != &stmt->std
			|| !call->func->common.function_name
			|| !zend_string_equals_literal(call->func->common.function_name, "execute")
			|| ZEND_CALL_NUM_ARGS(call) < 1) {
		return NULL;
	}
	arg = ZEND_CALL_ARG(call, 1);
	ZVAL_DEREF(arg);
	if (Z_TYPE_P(arg) != IS_ARRAY) {
		return NULL;
	}
	array = Z_ARRVAL_P(arg);
	if (!param->name) {
		found = zend_hash_index_find(array, (zend_ulong)param->paramno);
	} else {
		found = zend_hash_find(array, param->name);
		if (!found) { /* PDO added the colon */
			found = zend_hash_str_find(array, ZSTR_VAL(param->name) + 1, ZSTR_LEN(param->name) - 1);
		}
	}
	if (found) {
		ZVAL_DEREF(found);
	}
	return found;
}

static bool read_blob(pdo_stmt_t *stmt, zval *zv, value *v)
{
	if (Z_TYPE_P(zv) == IS_RESOURCE) {
		php_stream *stream;

		php_stream_from_zval_no_verify(stream, zv);
		if (!stream) {
			return statement_failed(stmt, "HY105", "Expected a stream resource");
		}
		v->u.str = php_stream_copy_to_mem(stream, PHP_STREAM_COPY_ALL, 0);
		if (!v->u.str) {
			v->u.str = ZSTR_EMPTY_ALLOC();
		}
	} else {
		v->u.str = zval_try_get_string(zv);
		if (!v->u.str) {
			return false;
		}
	}
	v->kind = VALUE_BLOB;
	return true;
}

static bool read_parameter(pdo_stmt_t *stmt, struct pdo_bound_param_data *bound, parameter *p)
{
	zval *zv = &bound->parameter;
	zval *original;
	zend_string *text;
	bool ok;

	ZVAL_DEREF(zv);
	if (Z_TYPE_P(zv) == IS_NULL) {
		return true;
	}
	switch (PDO_PARAM_TYPE(bound->param_type)) {
		case PDO_PARAM_NULL:
			return true;
		case PDO_PARAM_BOOL:
			p->first.kind = VALUE_BOOL;
			p->first.u.lval = zend_is_true(zv);
			return true;
		case PDO_PARAM_INT:
			p->first.kind = VALUE_LONG;
			p->first.u.lval = zval_get_long(zv);
			return !EG(exception);
		case PDO_PARAM_LOB:
			return read_blob(stmt, zv, &p->first);
		case PDO_PARAM_STMT:
			return statement_failed(stmt, "HYC00", "PDO::PARAM_STMT is not supported");
		default:
			break;
	}

	text = zval_try_get_string(zv);
	if (!text) {
		return false;
	}
	original = original_argument(stmt, bound);
	if (!original) {
		original = zv; /* a variable bound by reference may have changed type */
	}
	switch (Z_TYPE_P(original)) {
		case IS_FALSE:
		case IS_TRUE:
			p->first.kind = VALUE_BOOL;
			p->first.u.lval = Z_TYPE_P(original) == IS_TRUE;
			ok = true;
			break;
		case IS_LONG:
			p->first.kind = VALUE_LONG;
			p->first.u.lval = Z_LVAL_P(original);
			p->has_alternate = ok = set_text(stmt, &p->alternate, text);
			break;
		case IS_DOUBLE:
			p->first.kind = VALUE_DOUBLE;
			p->first.u.dval = Z_DVAL_P(original);
			p->has_alternate = ok = set_text(stmt, &p->alternate, text);
			break;
		default:
			ok = set_text(stmt, &p->first, text);
			p->has_alternate = ok && parse_canonical_number(text, &p->alternate);
	}
	zend_string_release(text);
	return ok;
}

static parameter *read_parameters(pdo_stmt_t *stmt)
{
	pdo_4d_stmt *S = (pdo_4d_stmt *)stmt->driver_data;
	parameter *params = ecalloc(S->scan.count, sizeof(*params));
	uint32_t i, j;

	for (i = 0; i < S->scan.count; i++) {
		zend_string *name = S->scan.items[i].name;
		struct pdo_bound_param_data *bound = NULL;

		/* A stream can only be read once, so a repeated name is copied. */
		for (j = 0; name && j < i; j++) {
			if (zend_string_equals(name, S->scan.items[j].name)) {
				break;
			}
		}
		if (name && j < i) {
			params[i] = params[j];
			if (params[i].first.kind >= VALUE_TEXT) {
				zend_string_addref(params[i].first.u.str);
			}
			if (params[i].alternate.kind >= VALUE_TEXT) {
				zend_string_addref(params[i].alternate.u.str);
			}
			continue;
		}
		if (stmt->bound_params) {
			bound = name ? zend_hash_find_ptr(stmt->bound_params, name)
				: zend_hash_index_find_ptr(stmt->bound_params, i);
		}
		if (!bound) {
			statement_failed(stmt, "HY093", "Not all parameters of the statement were bound");
		}
		if (!bound || !read_parameter(stmt, bound, &params[i])) {
			free_parameters(params, S->scan.count);
			return NULL;
		}
	}
	return params;
}

/* ------------------------------------------------------------------------ */
/* Sending                                                                  */
/* ------------------------------------------------------------------------ */

static bool bind_value(FOURD_STATEMENT *request, unsigned int index, const value *v)
{
	switch (v->kind) {
		case VALUE_BOOL: {
			FOURD_BOOLEAN b = v->u.lval ? 1 : 0;
			return fourd_bind_param(request, index, VK_BOOLEAN, &b) == FOURD_OK;
		}
		case VALUE_LONG:
			if (v->u.lval >= INT32_MIN && v->u.lval <= INT32_MAX) {
				FOURD_LONG l = (FOURD_LONG)v->u.lval;
				return fourd_bind_param(request, index, VK_LONG, &l) == FOURD_OK;
			} else {
				FOURD_LONG8 l = (FOURD_LONG8)v->u.lval;
				return fourd_bind_param(request, index, VK_LONG8, &l) == FOURD_OK;
			}
		case VALUE_DOUBLE: {
			FOURD_REAL d = v->u.dval;
			return fourd_bind_param(request, index, VK_REAL, &d) == FOURD_OK;
		}
		case VALUE_TEXT: {
			FOURD_STRING s;
			bool ok;

			if (ZSTR_LEN(v->u.str) > INT32_MAX / 2 || fourd_utf8_to_utf16le(
					(const unsigned char *)ZSTR_VAL(v->u.str), ZSTR_LEN(v->u.str), &s.data, &s.length) != 0) {
				return false;
			}
			ok = fourd_bind_param(request, index, VK_STRING, &s) == FOURD_OK;
			free(s.data);
			return ok;
		}
		case VALUE_BLOB: {
			FOURD_BLOB b;

			if (ZSTR_LEN(v->u.str) > INT32_MAX) {
				return false;
			}
			b.length = (int32_t)ZSTR_LEN(v->u.str);
			b.data = ZSTR_VAL(v->u.str);
			return fourd_bind_param(request, index, VK_BLOB, &b) == FOURD_OK;
		}
		default:
			return false;
	}
}

static void close_result(pdo_4d_stmt *S)
{
	if (S->result) {
		pdo_4d_close_on_server(S->H, S->result);
		fourd_free_result(S->result);
		S->result = NULL;
	}
}

static bool send_statement(pdo_stmt_t *stmt, const parameter *params, bool alternates)
{
	pdo_4d_stmt *S = (pdo_4d_stmt *)stmt->driver_data;
	FOURD_STATEMENT *request;
	zend_string *sql = zend_string_alloc(ZSTR_LEN(S->sql) + (size_t)S->scan.count * 4, 0);
	const char *in = ZSTR_VAL(S->sql);
	char *out = ZSTR_VAL(sql);
	size_t done = 0;
	unsigned int bound = 0;
	uint32_t i;
	bool ok = true;
	pdo_4d_guard guard;

#define VALUE_OF(i) (alternates && params[i].has_alternate ? &params[i].alternate : &params[i].first)
	for (i = 0; i < S->scan.count; i++) {
		const pdo_4d_placeholder *item = &S->scan.items[i];

		memcpy(out, in + done, item->offset - done);
		out += item->offset - done;
		done = item->offset + item->length;
		if (VALUE_OF(i)->kind == VALUE_NULL) {
			memcpy(out, "NULL", 4);
			out += 4;
		} else {
			*out++ = '?';
		}
	}
	memcpy(out, in + done, ZSTR_LEN(S->sql) - done + 1);

	request = fourd_prepare_statement(S->H->server, ZSTR_VAL(sql));
	for (i = 0; request && ok && i < S->scan.count; i++) {
		if (VALUE_OF(i)->kind != VALUE_NULL) {
			ok = bind_value(request, bound++, VALUE_OF(i));
		}
	}
#undef VALUE_OF
	if (!request || !ok) {
		fourd_free_statement(request);
		zend_string_release(sql);
		return statement_failed(stmt, "HY000", "A parameter value is too large");
	}
	ok = pdo_4d_guard_begin(stmt->dbh, stmt, ZSTR_VAL(sql), &guard);
	zend_string_release(sql);
	if (ok) {
		S->result = fourd_exec_statement(request);
		if (S->result) {
			S->affected = (zend_long)fourd_affected_rows(S->H->server);
		} else {
			pdo_4d_server_error(stmt->dbh, stmt);
		}
		ok = pdo_4d_guard_end(stmt->dbh, stmt, guard, S->result != NULL);
		if (!ok) {
			close_result(S);
		}
	}
	fourd_free_statement(request);
	return ok;
}

static bool is_type_error(zend_long code)
{
	return code == 1108 || code == 1111 || code == 1124;
}

/* ------------------------------------------------------------------------ */
/* Statement methods                                                        */
/* ------------------------------------------------------------------------ */

static bool all_rows_buffered(const FOURD_RESULT *result)
{
	return result->first_row + result->row_count_sent >= result->row_count;
}

/* During garbage collection the connection can be freed before its statements. */
static bool connection_is_alive(const pdo_stmt_t *stmt)
{
#if PHP_VERSION_ID >= 80500
	return php_pdo_stmt_valid_db_obj_handle(stmt);
#else
	return !Z_ISUNDEF(stmt->database_object_handle)
		&& IS_OBJ_VALID(EG(objects_store).object_buckets[Z_OBJ_HANDLE(stmt->database_object_handle)])
		&& !(OBJ_FLAGS(Z_OBJ(stmt->database_object_handle)) & IS_OBJ_FREE_CALLED);
#endif
}

static int pdo_4d_stmt_dtor(pdo_stmt_t *stmt)
{
	pdo_4d_stmt *S = (pdo_4d_stmt *)stmt->driver_data;

	if (!S) {
		return 1;
	}
	if (S->result) {
		if (connection_is_alive(stmt)) {
			pdo_4d_close_on_server(S->H, S->result);
		}
		fourd_free_result(S->result);
	}
	pdo_4d_scan_free(&S->scan);
	zend_string_release(S->sql);
	if (S->charset) {
		efree(S->charset);
	}
	pdo_4d_clear_error(stmt->dbh, stmt);
	efree(S);
	stmt->driver_data = NULL;
	return 1;
}

static int pdo_4d_stmt_execute(pdo_stmt_t *stmt)
{
	pdo_4d_stmt *S = (pdo_4d_stmt *)stmt->driver_data;
	parameter *params = NULL;
	bool can_convert = false;
	bool ok;
	uint32_t i;

	close_result(S);
	pdo_4d_clear_error(stmt->dbh, stmt);
	if (!pdo_4d_check_connected(stmt->dbh, stmt)) {
		return 0;
	}
	if (S->scan.count > 0) {
		params = read_parameters(stmt);
		if (!params) {
			return 0;
		}
		for (i = 0; i < S->scan.count; i++) {
			can_convert = can_convert || params[i].has_alternate;
		}
	}
	ok = send_statement(stmt, params, S->use_alternates);
	if (!ok && can_convert && is_type_error(S->error.code)) {
		ok = send_statement(stmt, params, !S->use_alternates);
		if (ok) {
			/* Start with what worked if the statement is executed again. */
			S->use_alternates = !S->use_alternates;
			strcpy(stmt->error_code, PDO_ERR_NONE);
			pdo_4d_clear_error(stmt->dbh, stmt);
		}
	}
	free_parameters(params, S->scan.count);
	if (!ok) {
		return 0;
	}

	if (S->result->resultType == RESULT_SET) {
		stmt->row_count = (zend_long)fourd_num_rows(S->result);
		php_pdo_stmt_set_column_count(stmt, fourd_num_columns(S->result));
		if (all_rows_buffered(S->result)) {
			pdo_4d_close_on_server(S->H, S->result);
		}
	} else {
		stmt->row_count = S->affected;
		php_pdo_stmt_set_column_count(stmt, 0);
		close_result(S);
	}
	return 1;
}

static int pdo_4d_stmt_fetch(pdo_stmt_t *stmt, enum pdo_fetch_orientation ori, zend_long offset)
{
	pdo_4d_stmt *S = (pdo_4d_stmt *)stmt->driver_data;

	if (!S->result) {
		return 0;
	}
	if (ori != PDO_FETCH_ORI_NEXT) {
		statement_failed(stmt, "HYC00", "Only forward-only cursors are supported");
		return 0;
	}
	switch (fourd_next_row(S->result)) {
		case 1:
			if (all_rows_buffered(S->result)) {
				pdo_4d_close_on_server(S->H, S->result);
			}
			return 1;
		case 0:
			return 0;
		default:
			if (pdo_4d_check_connected(stmt->dbh, stmt)) {
				pdo_4d_server_error(stmt->dbh, stmt);
			}
			return 0;
	}
}

static enum pdo_param_type param_type_of(FOURD_TYPE type)
{
	switch (type) {
		case VK_BOOLEAN:
			return PDO_PARAM_BOOL;
		case VK_BYTE:
		case VK_WORD:
		case VK_LONG:
		case VK_LONG8:
			return PDO_PARAM_INT;
		case VK_BLOB:
		case VK_IMAGE:
		case VK_BLOB_OBJ:
			return PDO_PARAM_LOB;
		default:
			return PDO_PARAM_STR;
	}
}

static int pdo_4d_stmt_describe(pdo_stmt_t *stmt, int colno)
{
	pdo_4d_stmt *S = (pdo_4d_stmt *)stmt->driver_data;
	struct pdo_column_data *column = &stmt->columns[colno];
	const char *name;
	zend_string *utf8;

	if (!S->result || colno >= fourd_num_columns(S->result)) {
		return 0;
	}
	name = fourd_get_column_name(S->result, (unsigned int)colno);
	utf8 = zend_string_init(name, strlen(name), 0);
	column->name = pdo_4d_from_utf8(S->charset, utf8);
	zend_string_release(utf8);
	column->maxlen = -1;
	column->precision = 0;
	return column->name != NULL;
}

static void format_time(char *buffer, size_t size, int64_t milliseconds)
{
	uint64_t ms = milliseconds < 0 ? 0 - (uint64_t)milliseconds : (uint64_t)milliseconds;
	int length = snprintf(buffer, size, "%s%02" PRIu64 ":%02u:%02u", milliseconds < 0 ? "-" : "",
		ms / 3600000, (unsigned int)(ms / 60000 % 60), (unsigned int)(ms / 1000 % 60));

	if (ms % 1000 && length > 0 && (size_t)length < size) {
		snprintf(buffer + length, size - (size_t)length, ".%03u", (unsigned int)(ms % 1000));
	}
}

static void get_datetime(const pdo_4d_dbh *H, const FOURD_TIMESTAMP *ts, zval *result)
{
	char buffer[80], time[48];
	int year = ts->year;
	unsigned int month = (unsigned char)ts->mounth;
	unsigned int day = (unsigned char)ts->day;

	if (H->legacy_datetime) {
		snprintf(buffer, sizeof(buffer), "%04d/%02u/%02u %02u:%02u:%02u.%03u", year, month, day,
			ts->milli / 3600000, ts->milli / 60000 % 60, ts->milli / 1000 % 60, ts->milli % 1000);
	} else if (ts->milli == 0) {
		snprintf(buffer, sizeof(buffer), "%04d-%02u-%02u", year, month, day);
	} else {
		format_time(time, sizeof(time), ts->milli);
		snprintf(buffer, sizeof(buffer), "%04d-%02u-%02u %s", year, month, day, time);
	}
	ZVAL_STRING(result, buffer);
}

static int pdo_4d_stmt_get_col(pdo_stmt_t *stmt, int colno, zval *result, enum pdo_param_type *type)
{
	pdo_4d_stmt *S = (pdo_4d_stmt *)stmt->driver_data;
	unsigned int column = (unsigned int)colno;
	const void *cell;

	if (!S->result) {
		return 0;
	}
	cell = fourd_field(S->result, column);
	if (!cell) {
		ZVAL_NULL(result);
		return 1;
	}
	switch (fourd_get_column_type(S->result, column)) {
		case VK_BOOLEAN:
			ZVAL_BOOL(result, *(const FOURD_BOOLEAN *)cell != 0);
			return 1;
		case VK_BYTE:
		case VK_WORD:
			ZVAL_LONG(result, *(const FOURD_WORD *)cell);
			return 1;
		case VK_LONG:
			ZVAL_LONG(result, *(const FOURD_LONG *)cell);
			return 1;
		case VK_LONG8: {
			FOURD_LONG8 number = *(const FOURD_LONG8 *)cell;
#if SIZEOF_ZEND_LONG >= 8
			ZVAL_LONG(result, number);
#else
			char buffer[32];

			snprintf(buffer, sizeof(buffer), "%" PRId64, number);
			ZVAL_STRING(result, buffer);
#endif
			return 1;
		}
		case VK_REAL:
			ZVAL_DOUBLE(result, *(const FOURD_REAL *)cell);
			return 1;
		case VK_TIME:
		case VK_TIMESTAMP:
			get_datetime(S->H, cell, result);
			return 1;
		case VK_DURATION: {
			char buffer[48];

			if (S->H->legacy_datetime) {
				snprintf(buffer, sizeof(buffer), "%" PRId64, *(const FOURD_DURATION *)cell);
			} else {
				format_time(buffer, sizeof(buffer), *(const FOURD_DURATION *)cell);
			}
			ZVAL_STRING(result, buffer);
			return 1;
		}
		case VK_STRING:
		case VK_TEXT: {
			const FOURD_STRING *text = cell;
			zend_string *utf8, *converted;
			char *bytes;
			int length;

			if (fourd_utf16le_to_utf8(text->data, (size_t)text->length, &bytes, &length) != 0) {
				return 0;
			}
			utf8 = zend_string_init(bytes, (size_t)length, 0);
			free(bytes);
			converted = pdo_4d_from_utf8(S->charset, utf8);
			zend_string_release(utf8);
			if (!converted) {
				return 0;
			}
			ZVAL_STR(result, converted);
			return 1;
		}
		case VK_BLOB:
		case VK_IMAGE:
		case VK_BLOB_OBJ: {
			const FOURD_BLOB *blob = cell;

			ZVAL_STRINGL(result, blob->data, (size_t)blob->length);
			return 1;
		}
		default:
			statement_failed(stmt, "HYC00", "Columns of type VK_FLOAT are not supported; CAST them to REAL or VARCHAR");
			return 0;
	}
}

static int pdo_4d_stmt_param_hook(pdo_stmt_t *stmt, struct pdo_bound_param_data *param,
	enum pdo_param_event event_type)
{
	pdo_4d_stmt *S = (pdo_4d_stmt *)stmt->driver_data;
	uint32_t i;

	/* Everything else happens in execute, where the whole set is known. */
	if (event_type != PDO_PARAM_EVT_NORMALIZE || !param->is_param) {
		return 1;
	}
	if (!param->name) {
		if (!S->scan.named && param->paramno >= 0 && (zend_ulong)param->paramno < S->scan.count) {
			return 1;
		}
	} else {
		for (i = 0; S->scan.named && i < S->scan.count; i++) {
			if (zend_string_equals(S->scan.items[i].name, param->name)) {
				return 1;
			}
		}
	}
	statement_failed(stmt, "HY093", "The statement has no such parameter");
	return 0;
}

static int pdo_4d_stmt_set_attribute(pdo_stmt_t *stmt, zend_long attr, zval *val)
{
	pdo_4d_stmt *S = (pdo_4d_stmt *)stmt->driver_data;
	zend_string *charset;
	bool utf8, ok;

	if (attr != PDO_4D_ATTR_CHARSET) {
		return 0;
	}
	charset = zval_try_get_string(val);
	if (!charset) {
		return 0;
	}
	utf8 = pdo_4d_charset_is_utf8(ZSTR_VAL(charset));
	ok = utf8 || pdo_4d_charset_check(ZSTR_VAL(charset));
	if (ok) {
		if (S->charset) {
			efree(S->charset);
		}
		S->charset = utf8 ? NULL : estrdup(ZSTR_VAL(charset));
	}
	zend_string_release(charset);
	return ok;
}

static int pdo_4d_stmt_get_attribute(pdo_stmt_t *stmt, zend_long attr, zval *val)
{
	pdo_4d_stmt *S = (pdo_4d_stmt *)stmt->driver_data;

	if (attr != PDO_4D_ATTR_CHARSET) {
		return 0;
	}
	ZVAL_STRING(val, S->charset ? S->charset : "UTF-8");
	return 1;
}

static int pdo_4d_stmt_column_meta(pdo_stmt_t *stmt, zend_long colno, zval *return_value)
{
	pdo_4d_stmt *S = (pdo_4d_stmt *)stmt->driver_data;
	FOURD_TYPE type;
	zval flags;

	if (!S->result || colno < 0 || colno >= fourd_num_columns(S->result)) {
		return FAILURE;
	}
	type = fourd_get_column_type(S->result, (unsigned int)colno);
	array_init(return_value);
	array_init(&flags);
	if (param_type_of(type) == PDO_PARAM_LOB) {
		add_next_index_string(&flags, "blob");
	}
	add_assoc_string(return_value, "native_type", (char *)stringFromType(type));
	add_assoc_long(return_value, "pdo_type", param_type_of(type));
	add_assoc_zval(return_value, "flags", &flags);
	return SUCCESS;
}

static int pdo_4d_stmt_cursor_closer(pdo_stmt_t *stmt)
{
	close_result((pdo_4d_stmt *)stmt->driver_data);
	return 1;
}

const struct pdo_stmt_methods pdo_4d_stmt_methods = {
	.dtor = pdo_4d_stmt_dtor,
	.executer = pdo_4d_stmt_execute,
	.fetcher = pdo_4d_stmt_fetch,
	.describer = pdo_4d_stmt_describe,
	.get_col = pdo_4d_stmt_get_col,
	.param_hook = pdo_4d_stmt_param_hook,
	.set_attribute = pdo_4d_stmt_set_attribute,
	.get_attribute = pdo_4d_stmt_get_attribute,
	.get_column_meta = pdo_4d_stmt_column_meta,
	.cursor_closer = pdo_4d_stmt_cursor_closer,
};
