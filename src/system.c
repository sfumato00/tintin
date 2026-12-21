/******************************************************************************
*   This file is part of TinTin++                                             *
*                                                                             *
*   Copyright 2004-2019 Igor van den Hoven                                    *
*                                                                             *
*   TinTin++ is free software; you can redistribute it and/or modify          *
*   it under the terms of the GNU General Public License as published by      *
*   the Free Software Foundation; either version 3 of the License, or         *
*   (at your option) any later version.                                       *
*                                                                             *
*   This program is distributed in the hope that it will be useful,           *
*   but WITHOUT ANY WARRANTY; without even the implied warranty of            *
*   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the             *
*   GNU General Public License for more details.                              *
*                                                                             *
*                                                                             *
*   You should have received a copy of the GNU General Public License         *
*   along with TinTin++.  If not, see https://www.gnu.org/licenses.           *
******************************************************************************/

/******************************************************************************
*               (T)he K(I)cki(N) (T)ickin D(I)kumud Clie(N)t                  *
*                                                                             *
*                     coded by Igor van den Hoven 2007                        *
******************************************************************************/

#include "tintin.h"

#ifdef HAVE_PTY_H
#include <pty.h>
#else
#ifdef HAVE_UTIL_H
#include <util.h>
#endif
#endif
#include <fcntl.h>  
#include <dirent.h>
#include <termios.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <signal.h>

#ifdef TTV3_HAVE_SQLITE3
#include <sqlite3.h>

// ttv3 patch: identifies the build with in-process cached libsqlite3 fast-path
// for pkg_db.tin #SCRIPT sqlite3 calls under TTV3_FAST_SQLITE=1.

__attribute__((used)) static const char ttv3_patch_marker_fast_sqlite[] = "TTV3-PATCH fast-sqlite 2";

#define TTV3_SQL_CACHE_SLOTS 4

typedef struct
{
	char *data;
	size_t len;
	size_t cap;
	int oom;
} ttv3_sql_buf;

static void ttv3_sb_init(ttv3_sql_buf *b)
{
	b->data = NULL;
	b->len  = 0;
	b->cap  = 0;
	b->oom  = 0;
}

static void ttv3_sb_free(ttv3_sql_buf *b)
{
	free(b->data);
	b->data = NULL;
	b->len  = 0;
	b->cap  = 0;
}

static int ttv3_sb_reserve(ttv3_sql_buf *b, size_t extra)
{
	if (b->oom)
	{
		return 0;
	}
	if (b->len + extra + 1 <= b->cap)
	{
		return 1;
	}
	size_t ncap = b->cap ? b->cap * 2 : 256;
	while (ncap < b->len + extra + 1)
	{
		ncap *= 2;
	}
	char *p = realloc(b->data, ncap);
	if (!p)
	{
		b->oom = 1;
		return 0;
	}
	b->data = p;
	b->cap  = ncap;
	return 1;
}

static void ttv3_sb_append(ttv3_sql_buf *b, const char *s, size_t n)
{
	if (n == 0 || !ttv3_sb_reserve(b, n))
	{
		return;
	}
	memcpy(b->data + b->len, s, n);
	b->len += n;
	b->data[b->len] = '\0';
}

static void ttv3_sb_append_c(ttv3_sql_buf *b, char c)
{
	if (!ttv3_sb_reserve(b, 1))
	{
		return;
	}
	b->data[b->len++] = c;
	b->data[b->len]   = '\0';
}

static void ttv3_sb_append_str(ttv3_sql_buf *b, const char *s)
{
	ttv3_sb_append(b, s, strlen(s));
}

typedef struct
{
	sqlite3 *db;
	dev_t dev;
	ino_t ino;
	char path[512];
	char cwd[512];
	unsigned long long lru;
} ttv3_sql_slot;

static ttv3_sql_slot ttv3_sql_cache[TTV3_SQL_CACHE_SLOTS];
static unsigned long long ttv3_sql_lru_clock = 0;
static int ttv3_sql_atexit_registered = 0;
static long long ttv3_sql_stat_hits = 0;
static long long ttv3_sql_stat_misses = 0;
static long long ttv3_sql_stat_fallbacks = 0;
static long long ttv3_sql_stat_evictions = 0;

static void ttv3_sql_slot_close(ttv3_sql_slot *s)
{
	if (s->db)
	{
		sqlite3_close(s->db);
		s->db = NULL;
		ttv3_sql_stat_evictions++;
	}
	s->path[0] = '\0';
	s->cwd[0]  = '\0';
	s->dev     = 0;
	s->ino     = 0;
	s->lru     = 0;
}

static void ttv3_fast_sqlite_flush_all(void)
{
	int i;
	for (i = 0 ; i < TTV3_SQL_CACHE_SLOTS ; i++)
	{
		ttv3_sql_slot_close(&ttv3_sql_cache[i]);
	}
}

static int ttv3_fast_sqlite_enabled(void)
{
	static int cached = -1;

	if (cached < 0)
	{
		if (getenv("TTE_CLOCK_FILE") != NULL || getenv("TTE_PROBE_LOG") != NULL)
		{
			cached = 0;
		}
		else
		{
			const char *v = getenv("TTV3_FAST_SQLITE");
			cached = (v && strcmp(v, "1") == 0) ? 1 : 0;
		}
	}
	return cached;
}

static int ttv3_sql_safe_path_char(unsigned char c)
{
	return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
	       c == '_' || c == '.' || c == '/' || c == '-';
}

static int ttv3_sql_is_space(unsigned char c)
{
	return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v';
}

static int ttv3_sql_starts_kw_ci(const char *s, const char *kw)
{
	size_t i, klen;
	unsigned char next;

	while (*s && ttv3_sql_is_space((unsigned char) *s))
	{
		s++;
	}
	klen = strlen(kw);
	for (i = 0 ; i < klen ; i++)
	{
		unsigned char a = (unsigned char) s[i];
		unsigned char b = (unsigned char) kw[i];
		if (a >= 'a' && a <= 'z')
		{
			a = (unsigned char) (a - 'a' + 'A');
		}
		if (a != b)
		{
			return 0;
		}
	}
	next = (unsigned char) s[klen];
	return next == '\0' || ttv3_sql_is_space(next) || next == ';' || next == '(';
}

static int ttv3_parse_sqlite_cmd(const char *cmd, int *timeout_ms, char *sep, size_t sep_sz,
                                 char *db_path, size_t db_sz, ttv3_sql_buf *sql_out)
{
	static const char prefix[]   = "sqlite3 -bail -cmd '.timeout ";
	static const char sep_flag[] = "-separator '";
	static const char suffix[]   = " 2>&1; echo __ttv3_rc__=$?";
	const char *p = cmd;
	const char *q;
	long t_val = 0;
	size_t dlen = 0;
	int quoted_db = 0;
	int closed = 0;

	if (!p || strncmp(p, prefix, sizeof(prefix) - 1) != 0)
	{
		return 0;
	}
	p += sizeof(prefix) - 1;

	if (*p < '0' || *p > '9')
	{
		return 0;
	}
	while (*p >= '0' && *p <= '9')
	{
		t_val = t_val * 10 + (*p - '0');
		if (t_val > 600000)
		{
			return 0;
		}
		p++;
	}
	if (p[0] != '\'' || p[1] != ' ')
	{
		return 0;
	}
	p += 2;
	*timeout_ms = (int) t_val;

	snprintf(sep, sep_sz, "|");
	if (strncmp(p, sep_flag, sizeof(sep_flag) - 1) == 0)
	{
		size_t slen = 0;
		p += sizeof(sep_flag) - 1;
		while (*p && *p != '\'')
		{
			unsigned char c = (unsigned char) *p;
			if (c < 0x20 || slen + 1 >= sep_sz)
			{
				return 0;
			}
			sep[slen++] = *p++;
		}
		if (slen == 0 || p[0] != '\'' || p[1] != ' ')
		{
			return 0;
		}
		sep[slen] = '\0';
		p += 2;
	}

	if (*p == '\'')
	{
		quoted_db = 1;
		p++;
	}
	while (*p && (quoted_db ? (*p != '\'') : (*p != ' ')))
	{
		unsigned char c = (unsigned char) *p;
		if (!ttv3_sql_safe_path_char(c) || dlen + 1 >= db_sz)
		{
			return 0;
		}
		db_path[dlen++] = *p++;
	}
	if (dlen == 0 || db_path[0] == '-' || db_path[0] == ':')
	{
		return 0;
	}
	db_path[dlen] = '\0';
	if (quoted_db)
	{
		if (*p != '\'')
		{
			return 0;
		}
		p++;
	}
	if (*p != ' ')
	{
		return 0;
	}
	p++;

	if (*p != '\'')
	{
		return 0;
	}
	p++;
	while (*p)
	{
		if (*p == '\'')
		{
			if (p[1] == '"' && p[2] == '\'' && p[3] == '"' && p[4] == '\'')
			{
				ttv3_sb_append_c(sql_out, '\'');
				p += 5;
				continue;
			}
			p++;
			closed = 1;
			break;
		}
		ttv3_sb_append_c(sql_out, *p++);
	}
	if (!closed || sql_out->oom)
	{
		return 0;
	}
	if (strcmp(p, suffix) != 0)
	{
		return 0;
	}

	q = sql_out->data ? sql_out->data : "";
	while (*q && ttv3_sql_is_space((unsigned char) *q))
	{
		q++;
	}
	if (*q == '.')
	{
		return 0;
	}
	return 1;
}

static ttv3_sql_slot *ttv3_sql_cache_acquire(const char *db_path, int timeout_ms)
{
	char cwd[512];
	struct stat st;
	int exists, i, victim = -1, rc;
	sqlite3 *db = NULL;
	ttv3_sql_slot *s = NULL;

	if (!getcwd(cwd, sizeof(cwd)))
	{
		return NULL;
	}
	if (strlen(db_path) >= sizeof(s->path) || strlen(cwd) >= sizeof(s->cwd))
	{
		return NULL;
	}
	exists = (stat(db_path, &st) == 0);

	for (i = 0 ; i < TTV3_SQL_CACHE_SLOTS ; i++)
	{
		s = &ttv3_sql_cache[i];
		if (s->db && strcmp(s->path, db_path) == 0 && strcmp(s->cwd, cwd) == 0)
		{
			if (exists && S_ISREG(st.st_mode) && s->dev == st.st_dev && s->ino == st.st_ino)
			{
				s->lru = ++ttv3_sql_lru_clock;
				ttv3_sql_stat_hits++;
				sqlite3_busy_timeout(s->db, timeout_ms);
				return s;
			}
			ttv3_sql_slot_close(s);
		}
	}

	if (exists && !S_ISREG(st.st_mode))
	{
		return NULL;
	}

	for (i = 0 ; i < TTV3_SQL_CACHE_SLOTS ; i++)
	{
		if (!ttv3_sql_cache[i].db)
		{
			victim = i;
			break;
		}
	}
	if (victim < 0)
	{
		victim = 0;
		for (i = 1 ; i < TTV3_SQL_CACHE_SLOTS ; i++)
		{
			if (ttv3_sql_cache[i].lru < ttv3_sql_cache[victim].lru)
			{
				victim = i;
			}
		}
		ttv3_sql_slot_close(&ttv3_sql_cache[victim]);
	}

	rc = sqlite3_open_v2(db_path, &db, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, NULL);
	if (rc != SQLITE_OK || !db)
	{
		if (db)
		{
			sqlite3_close(db);
		}
		return NULL;
	}
	sqlite3_busy_timeout(db, timeout_ms);
	if (stat(db_path, &st) != 0 || !S_ISREG(st.st_mode))
	{
		sqlite3_close(db);
		return NULL;
	}

	if (!ttv3_sql_atexit_registered)
	{
		atexit(ttv3_fast_sqlite_flush_all);
		ttv3_sql_atexit_registered = 1;
	}

	s = &ttv3_sql_cache[victim];
	s->db  = db;
	s->dev = st.st_dev;
	s->ino = st.st_ino;
	snprintf(s->path, sizeof(s->path), "%s", db_path);
	snprintf(s->cwd, sizeof(s->cwd), "%s", cwd);
	s->lru = ++ttv3_sql_lru_clock;
	ttv3_sql_stat_misses++;
	return s;
}

static int ttv3_try_fast_sqlite(const char *command, char **out_data, size_t *out_len)
{
	int timeout_ms = 5000;
	char sep[16];
	char db_path[512];
	ttv3_sql_buf sql, out;
	ttv3_sql_slot *slot;
	sqlite3 *db;
	size_t sep_len;
	const char *tail;
	int wrote_outside_txn = 0;
	int evict_handle = 0;
	int failed = 0;
	char err_msg[256] = "";

	if (!ttv3_fast_sqlite_enabled())
	{
		return 0;
	}

	ttv3_sb_init(&sql);
	if (!ttv3_parse_sqlite_cmd(command, &timeout_ms, sep, sizeof(sep), db_path, sizeof(db_path), &sql))
	{
		ttv3_sql_stat_fallbacks++;
		ttv3_sb_free(&sql);
		return 0;
	}

	slot = ttv3_sql_cache_acquire(db_path, timeout_ms);
	if (!slot)
	{
		ttv3_sql_stat_fallbacks++;
		ttv3_sb_free(&sql);
		return 0;
	}
	db      = slot->db;
	sep_len = strlen(sep);

	ttv3_sb_init(&out);
	tail = sql.data ? sql.data : "";

	while (*tail)
	{
		sqlite3_stmt *stmt = NULL;
		const char *next_tail = NULL;
		int rc, fin_rc, is_ro, ncols;

		while (*tail && ttv3_sql_is_space((unsigned char) *tail))
		{
			tail++;
		}
		if (!*tail)
		{
			break;
		}

		if (ttv3_sql_starts_kw_ci(tail, "PRAGMA") || ttv3_sql_starts_kw_ci(tail, "ATTACH") ||
		    ttv3_sql_starts_kw_ci(tail, "DETACH") || ttv3_sql_starts_kw_ci(tail, "VACUUM"))
		{
			evict_handle = 1;
		}

		rc = sqlite3_prepare_v2(db, tail, -1, &stmt, &next_tail);
		if (rc != SQLITE_OK)
		{
			snprintf(err_msg, sizeof(err_msg), "Error: %s\n", sqlite3_errmsg(db));
			failed = 1;
			break;
		}
		if (!stmt)
		{
			if (!next_tail || next_tail == tail)
			{
				break;
			}
			tail = next_tail;
			continue;
		}

		is_ro = sqlite3_stmt_readonly(stmt);
		ncols = sqlite3_column_count(stmt);

		for (;;)
		{
			rc = sqlite3_step(stmt);
			if (rc == SQLITE_ROW)
			{
				int c;
				for (c = 0 ; c < ncols ; c++)
				{
					if (c > 0)
					{
						ttv3_sb_append(&out, sep, sep_len);
					}
					if (sqlite3_column_type(stmt, c) != SQLITE_NULL)
					{
						const unsigned char *txt = sqlite3_column_text(stmt, c);
						int nbytes = sqlite3_column_bytes(stmt, c);
						if (txt && nbytes > 0)
						{
							ttv3_sb_append(&out, (const char *) txt, (size_t) nbytes);
						}
					}
				}
				ttv3_sb_append_c(&out, '\n');
				if (out.oom)
				{
					failed = 1;
					break;
				}
			}
			else if (rc == SQLITE_DONE)
			{
				break;
			}
			else
			{
				snprintf(err_msg, sizeof(err_msg), "Error: %s\n", sqlite3_errmsg(db));
				failed = 1;
				break;
			}
		}

		fin_rc = sqlite3_finalize(stmt);
		if (!failed && fin_rc != SQLITE_OK)
		{
			snprintf(err_msg, sizeof(err_msg), "Error: %s\n", sqlite3_errmsg(db));
			failed = 1;
		}
		if (failed)
		{
			break;
		}
		if (!is_ro && sqlite3_get_autocommit(db) != 0)
		{
			wrote_outside_txn = 1;
		}
		if (!next_tail || next_tail == tail)
		{
			break;
		}
		tail = next_tail;
	}

	ttv3_sb_free(&sql);

	if (failed)
	{
		if (!sqlite3_get_autocommit(db))
		{
			sqlite3_exec(db, "ROLLBACK;", NULL, NULL, NULL);
		}
		ttv3_sql_slot_close(slot);
		if (!wrote_outside_txn || out.oom)
		{
			ttv3_sql_stat_fallbacks++;
			ttv3_sb_free(&out);
			return 0;
		}
		if (err_msg[0])
		{
			ttv3_sb_append_str(&out, err_msg);
		}
		ttv3_sb_append_str(&out, "__ttv3_rc__=1\n");
		if (out.oom)
		{
			ttv3_sql_stat_fallbacks++;
			ttv3_sb_free(&out);
			return 0;
		}
		*out_data = out.data;
		*out_len  = out.len;
		return 1;
	}

	if (!sqlite3_get_autocommit(db))
	{
		sqlite3_exec(db, "ROLLBACK;", NULL, NULL, NULL);
		evict_handle = 1;
	}
	if (evict_handle)
	{
		ttv3_sql_slot_close(slot);
	}

	ttv3_sb_append_str(&out, "__ttv3_rc__=0\n");
	if (out.oom)
	{
		ttv3_sql_stat_fallbacks++;
		ttv3_sb_free(&out);
		return 0;
	}
	*out_data = out.data;
	*out_len  = out.len;
	return 1;
}

void ttv3_fast_sqlite_stats(long long *hits, long long *misses, long long *fallbacks, long long *evictions, int *active_slots)
{
	int i, slots = 0;

	for (i = 0 ; i < TTV3_SQL_CACHE_SLOTS ; i++)
	{
		if (ttv3_sql_cache[i].db)
		{
			slots++;
		}
	}

	if (hits)         *hits         = ttv3_sql_stat_hits;
	if (misses)       *misses       = ttv3_sql_stat_misses;
	if (fallbacks)    *fallbacks    = ttv3_sql_stat_fallbacks;
	if (evictions)    *evictions    = ttv3_sql_stat_evictions;
	if (active_slots) *active_slots = slots;
}
#else
static void ttv3_fast_sqlite_flush_all(void) {}

void ttv3_fast_sqlite_stats(long long *hits, long long *misses, long long *fallbacks, long long *evictions, int *active_slots)
{
	if (hits)         *hits         = 0;
	if (misses)       *misses       = 0;
	if (fallbacks)    *fallbacks    = 0;
	if (evictions)    *evictions    = 0;
	if (active_slots) *active_slots = 0;
}
#endif

DO_COMMAND(do_run)
{
	char temp[BUFFER_SIZE];
	int desc, pid;
	struct winsize size;

	char *argv[4] = {"sh", "-c", "", NULL};

	arg = sub_arg_in_braces(ses, arg, arg1, GET_ONE, SUB_VAR|SUB_FUN);
	arg = sub_arg_in_braces(ses, arg, arg2, GET_ALL, SUB_VAR|SUB_FUN);
	arg = sub_arg_in_braces(ses, arg, arg3, GET_ONE, SUB_VAR|SUB_FUN);

	if (*arg1 == 0 || *arg2 == 0)
	{
		show_error(ses, LIST_COMMAND, "#SYNTAX: #RUN <NAME> <SHELL COMMAND>");
		
		return ses;
	}

	size.ws_row = get_scroll_rows(ses);
	size.ws_col = get_scroll_cols(ses);
	size.ws_ypixel = size.ws_row * gtd->screen->char_height;
	size.ws_xpixel = size.ws_col * gtd->screen->char_width;

	ttv3_fast_sqlite_flush_all();

	pid = forkpty(&desc, temp, &gtd->old_terminal, &size);

	switch (pid)
	{
		case -1:
			syserr_printf(ses, "do_run: forkpty");
			break;

		case 0:
			sprintf(temp, "exec %s", arg2);
			argv[2] = temp;
			execv("/bin/sh", argv);
			break;

		default:
/*
			if (fcntl(desc, F_SETFD, FD_CLOEXEC) == -1)
			{
				syserr_printf(ses, "do_run: fcntl");
			}
*/
			sprintf(temp, "{%s} {%d} {%s}", arg2, pid, arg3);
			ses = new_session(ses, arg1, temp, desc, 0);
			break;
	}
	return ses;
}


DO_COMMAND(do_script)
{
	char *cptr, buf[BUFFER_SIZE], tmp[BUFFER_SIZE];
	FILE *script;
	int index;

	arg = sub_arg_in_braces(ses, arg, arg1, GET_ONE, SUB_VAR|SUB_FUN);
	arg = sub_arg_in_braces(ses, arg, arg2, GET_ALL, SUB_VAR|SUB_FUN);

	if (*arg1 == 0)
	{
		show_error(ses, LIST_COMMAND, "#SYNTAX: #SCRIPT <VARIABLE> <SHELL COMMAND>");
	}
	else if (*arg2 == 0)
	{
		ttv3_fast_sqlite_flush_all();

		script = popen(arg1, "r");

		if (script)
		{
			while (fgets(buf, BUFFER_SIZE - 1, script))
			{
				cptr = strchr(buf, '\n');

				if (cptr)
				{
					*cptr = 0;
				}

				ses = script_driver(ses, LIST_COMMAND, NULL, buf);
			}

			pclose(script);
			ttv3_poll_pending_fatal();
		}
		else
		{
			syserr_printf(ses, "do_script: popen 1");
		}
	}
	else
	{
		index = 1;

#ifdef TTV3_HAVE_SQLITE3
		{
			char *fast_out = NULL;
			size_t fast_len = 0;

			if (ttv3_try_fast_sqlite(arg2, &fast_out, &fast_len))
			{
				size_t pos = 0;

				set_nest_node_ses(ses, arg1, "");

				while (pos < fast_len)
				{
					size_t rem = fast_len - pos;
					const char *nl = memchr(fast_out + pos, '\n', rem);
					size_t line_len = nl ? (size_t) (nl - (fast_out + pos)) : rem;
					size_t chunk_max = BUFFER_SIZE - 2;
					size_t take = line_len > chunk_max ? chunk_max : line_len;

					memcpy(buf, fast_out + pos, take);
					buf[take] = 0;

					substitute(ses, buf, tmp, SUB_SEC);

					add_nest_node_ses(ses, arg1, "{%d}{%s}", index++, tmp);

					pos += take;
					if (nl && take == line_len)
					{
						pos++;
					}
				}

				free(fast_out);
				refresh_session_terminal(ses);
				return ses;
			}
		}
#endif

		ttv3_fast_sqlite_flush_all();

		script = popen(arg2, "r");

		if (script)
		{
			set_nest_node_ses(ses, arg1, "");

			while (fgets(buf, BUFFER_SIZE - 1, script))
			{
				cptr = strchr(buf, '\n');

				if (cptr)
				{
					*cptr = 0;
				}

				substitute(ses, buf, tmp, SUB_SEC);

				add_nest_node_ses(ses, arg1, "{%d}{%s}", index++, tmp);
			}

			pclose(script);
			ttv3_poll_pending_fatal();
		}
		else
		{
			syserr_printf(ses, "do_script: popen 2");
		}
	}
	refresh_session_terminal(ses);

	return ses;
}


DO_COMMAND(do_suspend)
{
	if (!strcmp(gtd->system->os, "WINTIN++"))
	{
		show_error(gtd->ses, LIST_COMMAND, "#ERROR: #SUSPEND / ctrl-z is not supported for WinTin++.");

		return ses;
	}
	print_stdout(0, 0, "\e[?1049l\e[r\e[%d;%dH", gtd->screen->rows, 1);

	fflush(NULL);

	reset_terminal(gtd->ses);

	kill(0, SIGSTOP);

	init_terminal(gtd->ses);

	dirty_screen(gtd->ses);

	tintin_printf(gtd->ses, "#RETURNING BACK TO TINTIN++.");

	return ses;
}

// use #run + waitpid() ?

/*
DO_COMMAND(do_system)
{
	char arg1[BUFFER_SIZE], arg2[BUFFER_SIZE], temp[BUFFER_SIZE], buffer[BUFFER_SIZE];
	int desc, pid;
	struct winsize size;
	char *argv[4] = {"sh", "-c", "", NULL};
	int filedes[2];

	arg = sub_arg_in_braces(ses, arg, arg1, GET_ALL, SUB_VAR|SUB_FUN);

	if (*arg1 == 0)
	{
		show_error(ses, LIST_COMMAND, "#SYNTAX: #SYSTEM {SHELL COMMAND}");
		
		return ses;
	}

	size.ws_row = get_scroll_rows(ses);
	size.ws_col = get_scroll_cols(ses);
	size.ws_ypixel = size.ws_row * gtd->screen->char_height;
	size.ws_xpixel = size.ws_col * gtd->screen->char_width;

	if (pipe(filedes) == -1)
	{
		perror("pipe");

		return ses;
	}

	pid = fork();

	switch (pid)
	{
		case -1:
			syserr_printf(ses, "do_system: forkpty");
			break;

		case 0:
			while ((dup2(filedes[1], STDOUT_FILENO) == -1) && (errno == EINTR)) {}
			close(filedes[1]);
			close(filedes[0]);

			sprintf(temp, "exec %s", arg1);
			argv[2] = temp;
			execv("/bin/sh", argv);
			perror("execv");
			break;

		default:
			close(filedes[1]);

			while (TRUE)
			{
				ssize_t count = read(filedes[0], buffer, sizeof(buffer));

				if (count == -1)
				{
					if (errno == EINTR)
					{
						continue;
					}
					else
					{
						perror("read");
					}
					return ses;
				}
				else if (count == 0)
				{
					break;
				}
				else
				{
					tintin_printf2(ses, "%s", buffer);
				}
			}
			close(filedes[0]);
			wait(0);
			break;
	}
	return ses;
}
*/

DO_COMMAND(do_system)
{
	sub_arg_in_braces(ses, arg, arg1, GET_ALL, SUB_VAR|SUB_FUN);

	if (*arg1 == 0)
	{
		show_error(ses, LIST_COMMAND, "#SYNTAX: #SYSTEM <COMMAND>");
		
		return ses;
	}

	show_message(ses, LIST_COMMAND, "#SYSTEM: EXECUTING {%s}.", arg1);

	if (!HAS_BIT(gtd->ses->flags, SES_FLAG_READMUD) && IS_SPLIT(gtd->ses))
	{
		save_pos(gtd->ses);

		goto_pos(gtd->ses, gtd->ses->split->bot_row, 1);
	}

	ttv3_fast_sqlite_flush_all();

	if (system(arg1) == -1)
	{
		syserr_printf(ses, "do_system: system:");
	}

	if (!HAS_BIT(gtd->ses->flags, SES_FLAG_READMUD) && IS_SPLIT(gtd->ses))
	{
		restore_pos(gtd->ses);
	}

	refresh_session_terminal(gtd->ses);

	ttv3_poll_pending_fatal();

	return ses;
}


DO_COMMAND(do_textin)
{
	FILE *fp;
	char buffer[BUFFER_SIZE], *cptr;

	arg = sub_arg_in_braces(ses, arg, arg1, GET_ONE, SUB_VAR|SUB_FUN);
	arg = get_arg_in_braces(ses, arg, arg2, GET_ALL);

	if ((fp = fopen(arg1, "r")) == NULL)
	{
		show_error(ses, LIST_COMMAND, "#ERROR: #TEXTIN {%s}: FILE NOT FOUND.", arg1);
		
		return ses;
	}

	while (fgets(buffer, BUFFER_SIZE - 1, fp))
	{
		cptr = strchr(buffer, '\n');

		if (cptr)
		{
			*cptr = 0;
		}

		write_mud(ses, buffer, SUB_EOL);

		if (*arg2)
		{
			usleep((long long) (get_number(ses, arg2) * 1000000));
		}
	}
	fclose(fp);

	show_message(ses, LIST_COMMAND, "#TEXTIN {%s}: FILE READ.", arg1);

	return ses;
}
