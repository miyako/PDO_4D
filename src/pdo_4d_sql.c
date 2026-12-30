/*
 * PDO_4D - finds the placeholders in a 4D SQL statement.
 *
 * PDO has a scanner of its own, but it does not know 4D's [bracketed names],
 * and before PHP 8.4 it treats a backslash as an escape character, which 4D
 * does not. A driver that supports both placeholder styles natively may do the
 * work itself, on every PHP version alike.
 *
 * Copyright (c) 2026 Keisuke Miyako
 * SPDX-License-Identifier: MIT
 */
#include "pdo_4d_int.h"

static bool is_name_char(char c)
{
	return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
}

static void add_placeholder(pdo_4d_scan *scan, const char *sql, size_t offset, size_t length)
{
	pdo_4d_placeholder *item;
	bool named = sql[offset] == ':';

	if (scan->count > 0 && scan->named != named) {
		scan->error = "Named and positional parameters cannot be mixed";
		scan->sqlstate = "HY093";
		return;
	}
	scan->named = named;
	if ((scan->count & 7) == 0) {
		scan->items = safe_erealloc(scan->items, scan->count + 8, sizeof(*scan->items), 0);
	}
	item = &scan->items[scan->count++];
	item->offset = offset;
	item->length = length;
	item->name = named ? zend_string_init(sql + offset, length, 0) : NULL;
}

/* Returns the offset just past the text that starts at `i` and ends with
 * `end`, or the end of the statement if it is not terminated. */
static size_t skip_past(const char *sql, size_t length, size_t i, const char *end)
{
	const char *found = i < length ? zend_memnstr(sql + i, end, strlen(end), sql + length) : NULL;

	return found ? (size_t)(found - sql) + strlen(end) : length;
}

static bool is_word(const char *sql, size_t length, const char *word)
{
	return length == strlen(word) && strncasecmp(sql, word, length) == 0;
}

/* Called for each word outside of literals, names in brackets and comments. */
static void classify(pdo_4d_scan *scan, bool first, bool *insert, const char *word, size_t length)
{
	if (first) {
		*insert = is_word(word, length, "INSERT");
		if (is_word(word, length, "START")) {
			scan->kind = PDO_4D_START;
		} else if (is_word(word, length, "COMMIT")) {
			scan->kind = PDO_4D_COMMIT;
		} else if (is_word(word, length, "ROLLBACK")) {
			scan->kind = PDO_4D_ROLLBACK;
		} else if (is_word(word, length, "UPDATE") || is_word(word, length, "DELETE")) {
			scan->kind = PDO_4D_CHANGES_ROWS;
		}
	} else if (*insert && is_word(word, length, "SELECT")) {
		scan->kind = PDO_4D_CHANGES_ROWS;
	}
}

void pdo_4d_scan_sql(const char *sql, size_t length, pdo_4d_scan *scan)
{
	bool terminated = false; /* a ';' was seen */
	bool first = true, insert = false;
	int depth = 0; /* of parentheses */
	size_t i = 0;

	memset(scan, 0, sizeof(*scan));
	if (memchr(sql, '\0', length)) {
		scan->error = "SQL statement contains a NUL byte";
		scan->sqlstate = "42000";
		return;
	}
	while (i < length && !scan->error) {
		char c = sql[i];
		char next = i + 1 < length ? sql[i + 1] : '\0';

		if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
			i++;
			continue;
		}
		if (c == '-' && next == '-') {
			i = skip_past(sql, length, i + 2, "\n");
			continue;
		}
		if (c == '/' && next == '*') {
			i = skip_past(sql, length, i + 2, "*/");
			continue;
		}
		if (c == ';') {
			terminated = true;
			i++;
			continue;
		}
		if (terminated) {
			/* The server runs all of them, but the client library can only
			 * decode a reply that describes one. */
			scan->error = "4D SQL statements must be executed one at a time";
			scan->sqlstate = "HYC00";
			return;
		}
		switch (c) {
			case '\'':
			case '"': {
				/* A doubled quote simply starts another literal. */
				char quote[2] = {c, '\0'};
				i = skip_past(sql, length, i + 1, quote);
				break;
			}
			case '[':
				i = skip_past(sql, length, i + 1, "]");
				break;
			case '?':
				add_placeholder(scan, sql, i, 1);
				i++;
				break;
			case ':': {
				size_t end = i + 1;

				while (end < length && is_name_char(sql[end])) {
					end++;
				}
				if (end > i + 1) {
					add_placeholder(scan, sql, i, end - i);
				}
				i = end;
				break;
			}
			case '(':
				depth++;
				i++;
				break;
			case ')':
				depth--;
				i++;
				break;
			case ',':
				if (insert && depth == 0) { /* VALUES (...), (...) */
					scan->kind = PDO_4D_CHANGES_ROWS;
				}
				i++;
				break;
			default:
				if (is_name_char(c)) {
					size_t end = i + 1;

					while (end < length && is_name_char(sql[end])) {
						end++;
					}
					classify(scan, first, &insert, sql + i, end - i);
					i = end;
				} else {
					i++;
				}
		}
		first = false;
	}
}

void pdo_4d_scan_free(pdo_4d_scan *scan)
{
	uint32_t i;

	for (i = 0; i < scan->count; i++) {
		if (scan->items[i].name) {
			zend_string_release(scan->items[i].name);
		}
	}
	if (scan->items) {
		efree(scan->items);
	}
	memset(scan, 0, sizeof(*scan));
}
