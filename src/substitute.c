/******************************************************************************
*   This file is part of TinTin++                                             *
*                                                                             *
*   Copyright 2004-2020 Igor van den Hoven                                    *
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
*   You should have received a copy of the GNU General Public License         *
*   along with TinTin++.  If not, see https://www.gnu.org/licenses.           *
******************************************************************************/

/******************************************************************************
*                               T I N T I N + +                               *
*                                                                             *
*                      coded by Igor van den Hoven 2004                       *
******************************************************************************/

#include "tintin.h"
#include <limits.h>
#include <stdint.h>

// ttv3 patch: identifies the build with bounds-checked and dynamic substitute().

__attribute__((used)) static const char ttv3_patch_marker_sub_bounds[] = "TTV3-PATCH sub-bounds 1";

#define TTV3_SUB_MAX_CAP (INT_MAX / 2)

struct ttv3_sub_out
{
	char **dyn;
	char  *buf;
	size_t len;
	size_t cap;
	int    trunc;
};

static size_t sub_out_reserve(struct ttv3_sub_out *out, size_t add)
{
	size_t avail, need, new_cap;

	if (add == 0)
	{
		return 0;
	}

	if (out->len < out->cap && add <= out->cap - out->len)
	{
		return add;
	}

	if (out->dyn == NULL)
	{
		out->trunc = 1;
		avail = (out->len < out->cap) ? (out->cap - out->len) : 0;
		return avail;
	}

	if (out->len >= TTV3_SUB_MAX_CAP)
	{
		out->trunc = 1;
		return 0;
	}

	if (add > TTV3_SUB_MAX_CAP - out->len)
	{
		out->trunc = 1;
		add = TTV3_SUB_MAX_CAP - out->len;
		if (add == 0)
		{
			return 0;
		}
		if (out->len < out->cap && add <= out->cap - out->len)
		{
			return add;
		}
	}

	need = out->len + add;
	new_cap = out->cap < 64 ? 64 : out->cap;

	while (new_cap < need)
	{
		if (new_cap > TTV3_SUB_MAX_CAP / 2)
		{
			new_cap = TTV3_SUB_MAX_CAP;
			break;
		}
		new_cap *= 2;
	}

	if (new_cap < need)
	{
		new_cap = need;
	}

	if (new_cap > TTV3_SUB_MAX_CAP)
	{
		new_cap = TTV3_SUB_MAX_CAP;
	}

	if (new_cap > out->cap)
	{
		struct str_data *str_ptr = get_str_ptr(*out->dyn);

		str_ptr = str_ptr_realloc(str_ptr, (int) new_cap);

		*out->dyn = get_str_str(str_ptr);
		out->buf  = *out->dyn;
		out->cap  = (size_t) (str_ptr->max - 1);
	}

	avail = (out->len < out->cap) ? (out->cap - out->len) : 0;
	if (add > avail)
	{
		out->trunc = 1;
		return avail;
	}
	return add;
}

static void sub_out_putc(struct ttv3_sub_out *out, char c)
{
	if (sub_out_reserve(out, 1) == 1)
	{
		out->buf[out->len++] = c;
	}
}

static void sub_out_putn(struct ttv3_sub_out *out, const char *s, size_t n)
{
	size_t take;

	if (n == 0 || s == NULL)
	{
		return;
	}

	take = sub_out_reserve(out, n);
	if (take > 0)
	{
		memcpy(out->buf + out->len, s, take);
		out->len += take;
	}
}

static void sub_out_puts(struct ttv3_sub_out *out, const char *s)
{
	if (s != NULL)
	{
		sub_out_putn(out, s, strlen(s));
	}
}

static void sub_out_printf(struct ttv3_sub_out *out, const char *fmt, ...)
{
	char small[128];
	va_list ap, ap2;
	int need;

	va_start(ap, fmt);
	va_copy(ap2, ap);
	need = vsnprintf(small, sizeof(small), fmt, ap);
	va_end(ap);

	if (need < 0)
	{
		va_end(ap2);
		return;
	}

	if ((size_t) need < sizeof(small))
	{
		va_end(ap2);
		sub_out_putn(out, small, (size_t) need);
		return;
	}

	{
		char *big = malloc((size_t) need + 1);

		if (big != NULL)
		{
			vsnprintf(big, (size_t) need + 1, fmt, ap2);
			sub_out_putn(out, big, (size_t) need);
			free(big);
		}
		va_end(ap2);
	}
}

static void sub_out_finish(struct ttv3_sub_out *out)
{
	if (out->buf != NULL)
	{
		out->buf[out->len] = '\0';
	}
	if (out->dyn != NULL)
	{
		*out->dyn = out->buf;
		get_str_ptr(*out->dyn)->len = (int) out->len;
	}
}

static char *sub_extract_var_expr(struct session *ses, char *pti, int i, int brace, char *temp, char *buf, int flags_neol)
{
	size_t tail_len, base_len;

	if (brace == FALSE && pti[i] != '[')
	{
		substitute(ses, temp, buf, flags_neol);
		return &pti[i];
	}

	tail_len = strlen(&pti[i]);
	base_len = brace ? 0 : strlen(temp);

	if (base_len + tail_len < BUFFER_SIZE)
	{
		if (brace == FALSE)
		{
			pti = get_arg_at_brackets(ses, &pti[i], temp + base_len);
		}
		else
		{
			pti = get_arg_in_braces(ses, &pti[i], temp, GET_ONE);
		}

		substitute(ses, temp, buf, flags_neol);
	}
	else
	{
		char *vtmp = str_alloc((int) (base_len + tail_len));

		if (brace == FALSE)
		{
			memcpy(vtmp, temp, base_len);
			vtmp[base_len] = '\0';
			pti = get_arg_at_brackets(ses, &pti[i], vtmp + base_len);
		}
		else
		{
			pti = get_arg_in_braces(ses, &pti[i], vtmp, GET_ONE);
		}

		substitute(ses, vtmp, buf, flags_neol);
		str_free(vtmp);
	}

	return pti;
}

// color subs


char *c256to16_fg[256] =
{
	"\e[22;30m", "\e[22;31m", "\e[22;32m", "\e[22;33m", "\e[22;34m", "\e[22;35m", "\e[22;36m", "\e[22;37m",
	 "\e[1;30m",  "\e[1;31m",  "\e[1;32m",  "\e[1;33m",  "\e[1;34m",  "\e[1;35m",  "\e[1;36m",  "\e[1;37m",

	"\e[22;30m", "\e[22;34m", "\e[22;34m", "\e[22;34m",  "\e[1;34m",  "\e[1;34m",
	"\e[22;32m", "\e[22;36m", "\e[22;36m", "\e[22;34m",  "\e[1;34m",  "\e[1;34m",
	"\e[22;32m", "\e[22;36m", "\e[22;36m", "\e[22;36m",  "\e[1;34m",  "\e[1;34m",
	"\e[22;32m", "\e[22;32m", "\e[22;36m", "\e[22;36m", "\e[22;36m",  "\e[1;36m",
	 "\e[1;32m",  "\e[1;32m",  "\e[1;32m", "\e[22;36m",  "\e[1;36m",  "\e[1;36m",
	 "\e[1;32m",  "\e[1;32m",  "\e[1;32m",  "\e[1;36m",  "\e[1;36m",  "\e[1;36m",

	"\e[22;31m", "\e[22;35m", "\e[22;35m", "\e[22;34m",  "\e[1;34m",  "\e[1;34m",
	"\e[22;33m",  "\e[1;30m", "\e[22;34m", "\e[22;34m",  "\e[1;34m",  "\e[1;34m",
	"\e[22;33m", "\e[22;32m", "\e[22;36m", "\e[22;36m",  "\e[1;34m",  "\e[1;34m",
	"\e[22;32m", "\e[22;32m", "\e[22;36m", "\e[22;36m", "\e[22;36m",  "\e[1;36m",
	 "\e[1;32m",  "\e[1;32m",  "\e[1;32m", "\e[22;36m",  "\e[1;36m",  "\e[1;36m",
	 "\e[1;32m",  "\e[1;32m",  "\e[1;32m",  "\e[1;36m",  "\e[1;36m",  "\e[1;36m",

	"\e[22;31m", "\e[22;35m", "\e[22;35m", "\e[22;35m",  "\e[1;34m",  "\e[1;34m",
	"\e[22;33m", "\e[22;31m", "\e[22;35m", "\e[22;35m",  "\e[1;34m",  "\e[1;34m",
	"\e[22;33m", "\e[22;33m", "\e[22;37m", "\e[22;34m",  "\e[1;34m",  "\e[1;34m",
	"\e[22;33m", "\e[22;33m", "\e[22;32m", "\e[22;36m", "\e[22;36m",  "\e[1;34m",
	 "\e[1;32m",  "\e[1;32m",  "\e[1;32m", "\e[22;36m",  "\e[1;36m",  "\e[1;36m",
	 "\e[1;32m",  "\e[1;32m",  "\e[1;32m",  "\e[1;32m",  "\e[1;36m",  "\e[1;36m",

	"\e[22;31m", "\e[22;31m", "\e[22;35m", "\e[22;35m", "\e[22;35m",  "\e[1;35m",
	"\e[22;31m", "\e[22;31m", "\e[22;35m", "\e[22;35m", "\e[22;35m",  "\e[1;35m",
	"\e[22;33m", "\e[22;33m", "\e[22;31m", "\e[22;35m", "\e[22;35m",  "\e[1;34m",
	"\e[22;33m", "\e[22;33m", "\e[22;33m", "\e[22;37m",  "\e[1;34m",  "\e[1;34m",
	"\e[22;33m", "\e[22;33m", "\e[22;33m",  "\e[1;32m",  "\e[1;36m",  "\e[1;36m",
	 "\e[1;33m",  "\e[1;33m",  "\e[1;32m",  "\e[1;32m",  "\e[1;36m",  "\e[1;36m",

	 "\e[1;31m",  "\e[1;31m",  "\e[1;31m", "\e[22;35m",  "\e[1;35m",  "\e[1;35m",
	 "\e[1;31m",  "\e[1;31m",  "\e[1;31m", "\e[22;35m",  "\e[1;35m",  "\e[1;35m",
	 "\e[1;31m",  "\e[1;31m",  "\e[1;31m", "\e[22;35m",  "\e[1;35m",  "\e[1;35m",
	"\e[22;33m", "\e[22;33m", "\e[22;33m",  "\e[1;31m",  "\e[1;35m",  "\e[1;35m",
	 "\e[1;33m",  "\e[1;33m",  "\e[1;33m",  "\e[1;33m",  "\e[1;37m",  "\e[1;37m",
	 "\e[1;33m",  "\e[1;33m",  "\e[1;33m",  "\e[1;33m",  "\e[1;37m",  "\e[1;37m",

	 "\e[1;31m",  "\e[1;31m",  "\e[1;31m",  "\e[1;35m",  "\e[1;35m",  "\e[1;35m",
	 "\e[1;31m",  "\e[1;31m",  "\e[1;31m",  "\e[1;35m",  "\e[1;35m",  "\e[1;35m",
	 "\e[1;31m",  "\e[1;31m",  "\e[1;31m",  "\e[1;31m",  "\e[1;35m",  "\e[1;35m",
	 "\e[1;33m",  "\e[1;33m",  "\e[1;31m",  "\e[1;31m",  "\e[1;35m",  "\e[1;35m",
	 "\e[1;33m",  "\e[1;33m",  "\e[1;33m",  "\e[1;33m",  "\e[1;37m",  "\e[1;37m",
	 "\e[1;33m",  "\e[1;33m",  "\e[1;33m",  "\e[1;33m",  "\e[1;37m",  "\e[1;37m",

	 "\e[1;30m",  "\e[1;30m",  "\e[1;30m",  "\e[1;30m",  "\e[1;30m",  "\e[1;30m",
	 "\e[1;30m",  "\e[1;30m",  "\e[1;30m",  "\e[1;30m",  "\e[1;30m",  "\e[1;30m",
	"\e[22;37m", "\e[22;37m", "\e[22;37m", "\e[22;37m", "\e[22;37m", "\e[22;37m",
	 "\e[1;37m",  "\e[1;37m",  "\e[1;37m",  "\e[1;37m",  "\e[1;37m",  "\e[1;37m"
};

char *c256to16_bg[256] =
{
	"\e[22;40m", "\e[22;41m", "\e[22;42m", "\e[22;43m", "\e[22;44m", "\e[22;45m", "\e[22;46m", "\e[22;47m",
	 "\e[1;40m",  "\e[1;41m",  "\e[1;42m",  "\e[1;43m",  "\e[1;44m",  "\e[1;45m",  "\e[1;46m",  "\e[1;47m",

	"\e[22;40m", "\e[22;44m", "\e[22;44m", "\e[22;44m",  "\e[1;44m",  "\e[1;44m",
	"\e[22;42m", "\e[22;46m", "\e[22;46m", "\e[22;44m",  "\e[1;44m",  "\e[1;44m",
	"\e[22;42m", "\e[22;46m", "\e[22;46m", "\e[22;46m",  "\e[1;44m",  "\e[1;44m",
	"\e[22;42m", "\e[22;42m", "\e[22;46m", "\e[22;46m", "\e[22;46m",  "\e[1;46m",
	 "\e[1;42m",  "\e[1;42m",  "\e[1;42m", "\e[22;46m",  "\e[1;46m",  "\e[1;46m",
	 "\e[1;42m",  "\e[1;42m",  "\e[1;42m",  "\e[1;46m",  "\e[1;46m",  "\e[1;46m",

	"\e[22;41m", "\e[22;45m", "\e[22;45m", "\e[22;44m",  "\e[1;44m",  "\e[1;44m",
	"\e[22;43m",  "\e[1;40m", "\e[22;44m", "\e[22;44m",  "\e[1;44m",  "\e[1;44m",
	"\e[22;43m", "\e[22;42m", "\e[22;46m", "\e[22;46m",  "\e[1;44m",  "\e[1;44m",
	"\e[22;42m", "\e[22;42m", "\e[22;46m", "\e[22;46m", "\e[22;46m",  "\e[1;46m",
	 "\e[1;42m",  "\e[1;42m",  "\e[1;42m", "\e[22;46m",  "\e[1;46m",  "\e[1;46m",
	 "\e[1;42m",  "\e[1;42m",  "\e[1;42m",  "\e[1;46m",  "\e[1;46m",  "\e[1;46m",

	"\e[22;41m", "\e[22;45m", "\e[22;45m", "\e[22;45m",  "\e[1;44m",  "\e[1;44m",
	"\e[22;43m", "\e[22;41m", "\e[22;45m", "\e[22;45m",  "\e[1;44m",  "\e[1;44m",
	"\e[22;43m", "\e[22;43m", "\e[22;47m", "\e[22;44m",  "\e[1;44m",  "\e[1;44m",
	"\e[22;43m", "\e[22;43m", "\e[22;42m", "\e[22;46m", "\e[22;46m",  "\e[1;44m",
	 "\e[1;42m",  "\e[1;42m",  "\e[1;42m", "\e[22;46m",  "\e[1;46m",  "\e[1;46m",
	 "\e[1;42m",  "\e[1;42m",  "\e[1;42m",  "\e[1;42m",  "\e[1;46m",  "\e[1;46m",

	"\e[22;41m", "\e[22;41m", "\e[22;45m", "\e[22;45m", "\e[22;45m",  "\e[1;45m",
	"\e[22;41m", "\e[22;41m", "\e[22;45m", "\e[22;45m", "\e[22;45m",  "\e[1;45m",
	"\e[22;43m", "\e[22;43m", "\e[22;41m", "\e[22;45m", "\e[22;45m",  "\e[1;44m",
	"\e[22;43m", "\e[22;43m", "\e[22;43m", "\e[22;47m",  "\e[1;44m",  "\e[1;44m",
	"\e[22;43m", "\e[22;43m", "\e[22;43m",  "\e[1;42m",  "\e[1;46m",  "\e[1;46m",
	 "\e[1;43m",  "\e[1;43m",  "\e[1;42m",  "\e[1;42m",  "\e[1;46m",  "\e[1;46m",

	 "\e[1;41m",  "\e[1;41m",  "\e[1;41m", "\e[22;45m",  "\e[1;45m",  "\e[1;45m",
	 "\e[1;41m",  "\e[1;41m",  "\e[1;41m", "\e[22;45m",  "\e[1;45m",  "\e[1;45m",
	 "\e[1;41m",  "\e[1;41m",  "\e[1;41m", "\e[22;45m",  "\e[1;45m",  "\e[1;45m",
	"\e[22;43m", "\e[22;43m", "\e[22;43m",  "\e[1;41m",  "\e[1;45m",  "\e[1;45m",
	 "\e[1;43m",  "\e[1;43m",  "\e[1;43m",  "\e[1;43m",  "\e[1;47m",  "\e[1;47m",
	 "\e[1;43m",  "\e[1;43m",  "\e[1;43m",  "\e[1;43m",  "\e[1;47m",  "\e[1;47m",

	 "\e[1;41m",  "\e[1;41m",  "\e[1;41m",  "\e[1;45m",  "\e[1;45m",  "\e[1;45m",
	 "\e[1;41m",  "\e[1;41m",  "\e[1;41m",  "\e[1;45m",  "\e[1;45m",  "\e[1;45m",
	 "\e[1;41m",  "\e[1;41m",  "\e[1;41m",  "\e[1;41m",  "\e[1;45m",  "\e[1;45m",
	 "\e[1;43m",  "\e[1;43m",  "\e[1;41m",  "\e[1;41m",  "\e[1;45m",  "\e[1;45m",
	 "\e[1;43m",  "\e[1;43m",  "\e[1;43m",  "\e[1;43m",  "\e[1;47m",  "\e[1;47m",
	 "\e[1;43m",  "\e[1;43m",  "\e[1;43m",  "\e[1;43m",  "\e[1;47m",  "\e[1;47m",

	 "\e[1;40m",  "\e[1;40m",  "\e[1;40m",  "\e[1;40m",  "\e[1;40m",  "\e[1;40m",
	 "\e[1;40m",  "\e[1;40m",  "\e[1;40m",  "\e[1;40m",  "\e[1;40m",  "\e[1;40m",
	"\e[22;47m", "\e[22;47m", "\e[22;47m", "\e[22;47m", "\e[22;47m", "\e[22;47m",
	 "\e[1;47m",  "\e[1;47m",  "\e[1;47m",  "\e[1;47m",  "\e[1;47m",  "\e[1;47m"
};


// input A to F

int c256_val(char chr)
{
	static unsigned char c256_val[256] =
	{
		  0,   0,   0,   0,    0,   0,   0,   0,   0,   0,    0,   0,   0,   0,   0,   0,
		  0,   0,   0,   0,    0,   0,   0,   0,   0,   0,    0,   0,   0,   0,   0,   0,
		  0,   0,   0,   0,    0,   0,   0,   0,   0,   0,    0,   0,   0,   0,   0,   0,
		  0,   0,   0,   0,    0,   0,   0,   0,   0,   0,    0,   0,   0,   0,   0,   0,
		  0,   0,   1,   2,    3,   4,   5,   0,   0,   0,    0,   0,   0,   0,   0,   0,
		  0,   0,   0,   0,    0,   0,   0,   0,   0,   0,    0,   0,   0,   0,   0,   0,
		  0,   0,   1,   2,    3,   4,   5,   0,   0,   0,    0,   0,   0,   0,   0,   0,
		  0,   0,   0,   0,    0,   0,   0,   0,   0,   0,    0,   0,   0,   0,   0,   0,
		  0,   0,   0,   0,    0,   0,   0,   0,   0,   0,    0,   0,   0,   0,   0,   0,
		  0,   0,   0,   0,    0,   0,   0,   0,   0,   0,    0,   0,   0,   0,   0,   0,
		  0,   0,   0,   0,    0,   0,   0,   0,   0,   0,    0,   0,   0,   0,   0,   0,
		  0,   0,   0,   0,    0,   0,   0,   0,   0,   0,    0,   0,   0,   0,   0,   0,
		  0,   0,   0,   0,    0,   0,   0,   0,   0,   0,    0,   0,   0,   0,   0,   0,
		  0,   0,   0,   0,    0,   0,   0,   0,   0,   0,    0,   0,   0,   0,   0,   0,
		  0,   0,   0,   0,    0,   0,   0,   0,   0,   0,    0,   0,   0,   0,   0,   0,
		  0,   0,   0,   0,    0,   0,   0,   0,   0,   0,    0,   0,   0,   0,   0,   0
	};

	return (int) c256_val[(unsigned char) chr];
}

// input 00 to FF

int c4096_val(char chr1, char chr2)
{
	static unsigned char c4096_val[256] =
	{
		  0,   0,   0,   0,    0,   0,   0,   0,   0,   0,    0,   0,   0,   0,   0,   0,
		  0,   0,   0,   0,    0,   0,   0,   0,   0,   0,    0,   0,   0,   0,   0,   0,
		  0,   0,   0,   0,    0,   0,   0,   0,   0,   0,    0,   0,   0,   0,   0,   0,
		  0,   1,   2,   3,    4,   5,   6,   7,   8,   9,    0,   0,   0,   0,   0,   0,
		  0,  10,  11,  12,   13,  14,  15,   0,   0,   0,    0,   0,   0,   0,   0,   0,
		  0,   0,   0,   0,    0,   0,   0,   0,   0,   0,    0,   0,   0,   0,   0,   0,
		  0,  10,  11,  12,   13,  14,  15,   0,   0,   0,    0,   0,   0,   0,   0,   0,
		  0,   0,   0,   0,    0,   0,   0,   0,   0,   0,    0,   0,   0,   0,   0,   0,
		  0,   0,   0,   0,    0,   0,   0,   0,   0,   0,    0,   0,   0,   0,   0,   0,
		  0,   0,   0,   0,    0,   0,   0,   0,   0,   0,    0,   0,   0,   0,   0,   0,
		  0,   0,   0,   0,    0,   0,   0,   0,   0,   0,    0,   0,   0,   0,   0,   0,
		  0,   0,   0,   0,    0,   0,   0,   0,   0,   0,    0,   0,   0,   0,   0,   0,
		  0,   0,   0,   0,    0,   0,   0,   0,   0,   0,    0,   0,   0,   0,   0,   0,
		  0,   0,   0,   0,    0,   0,   0,   0,   0,   0,    0,   0,   0,   0,   0,   0,
		  0,   0,   0,   0,    0,   0,   0,   0,   0,   0,    0,   0,   0,   0,   0,   0,
		  0,   0,   0,   0,    0,   0,   0,   0,   0,   0,    0,   0,   0,   0,   0,   0
	};

	return (int) c4096_val[(unsigned char) chr1] * 16 + c4096_val[(unsigned char) chr2];
}

// input 00 to FF

int c4096_to_256_val(char chr1, char chr2)
{
	static unsigned char c4096_to_256[256] =
	{
		  0,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,
		  1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,
		  1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,
		  1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,
		  1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,
		  1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,
		  1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,
		  2,   2,   2,   2,   2,   2,   2,   2,   2,   2,   2,   2,   2,   2,   2,   2,
		  2,   2,   2,   2,   2,   2,   2,   2,   2,   2,   2,   2,   2,   2,   2,   2,
		  3,   3,   3,   3,   3,   3,   3,   3,   3,   3,   3,   3,   3,   3,   3,   3,
		  3,   3,   3,   3,   3,   3,   3,   3,   3,   3,   3,   3,   3,   3,   3,   3,
		  3,   3,   3,   3,   3,   3,   3,   3,   3,   3,   3,   3,   3,   3,   3,   3,
		  4,   4,   4,   4,   4,   4,   4,   4,   4,   4,   4,   4,   4,   4,   4,   4,
		  4,   4,   4,   4,   4,   4,   4,   4,   4,   4,   4,   4,   4,   4,   4,   4,
		  4,   4,   4,   4,   4,   4,   4,   4,   4,   4,   4,   4,   4,   4,   4,   4,
		  5,   5,   5,   5,   5,   5,   5,   5,   5,   5,   5,   5,   5,   5,   5,   5,
	};

	return (int) c4096_to_256[c4096_val(chr1, chr2)];
}

char int_to_hex[16] =
{
	'0', '1', '2', '3', '4', '5', '6', '7', '8', '9', 'A', 'B', 'C', 'D', 'E', 'F'
};

char int_to_256[6] =
{
	'A', 'B', 'C', 'D', 'E', 'F'
};

void c4096_rnd(struct session *ses, char *str)
{
	int r, g, b;

	r = str[0] == '?' ? 1 + generate_rand(ses) % 15 : str[0];
	g = str[1] == '?' ? 1 + generate_rand(ses) % 15 : str[1];
	b = str[2] == '?' ? 1 + generate_rand(ses) % 15 : str[2];

//	printf("debug: %c%c%c\n", int_to_hex[r % 16], int_to_hex[g % 16], int_to_hex[b % 16]);
	sprintf(str, "%c%c%c", int_to_hex[r % 16], int_to_hex[g % 16], int_to_hex[b % 16]);
//	sprintf(str, "%c%c%c", int_to_hex[generate_rand(ses) % 16], int_to_hex[generate_rand(ses) % 16], int_to_hex[generate_rand(ses) % 16]);
}

int is_c32(char chr)
{
	static unsigned char c32_lookup[256] =
	{
		  0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
		  0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
		  0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
		  0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,  '?',
		  0,  'A',  1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,
		  1,   1,   1,   1,   1,   1,   1,   1,   1,   1,  'Z',  0,   0,   0,   0,   0,
		  0,  'a',  1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,
		  1,   1,   1,   1,   1,   1,   1,   1,   1,   1,  'z',  0,   0,   0,   0,   0,
		  0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
		  0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
		  0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
		  0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
		  0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
		  0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
		  0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0
	};

	return (int) c32_lookup[(unsigned char) chr];
}

char *c32_fg_dark[26] =
{
	"<f06b>", "<f00b>", "<f0bb>", "", "<f000>", "", "<f0b0>", "", "", "<f0b6>", "", "<f6b0>", "<fb0b>",
	"", "<fb60>", "<fb06>", "", "<fb00>", "<f888>", "<f860>", "", "<f60b>", "<fbbb>", "", "<fbb0>", ""
};

char *c32_fg_bold[26] =
{
	"<f08f>", "<f00f>", "<f0ff>", "", "<f666>", "", "<f0f0>", "", "", "<f0f8>", "", "<f8f0>", "<ff0f>",
	"", "<ff80>", "<ff08>", "", "<ff00>", "<fddd>", "<fdb0>", "", "<f80f>", "<ffff>", "", "<fff0>", ""
};

int valid_escape(struct session *ses, char *str)
{
	switch (*str)
	{
		case '0':
		case 'a':
		case 'c':
		case 'e':
		case 'f':
		case 'n':
		case 'r':
		case 't':
		case 'x':
		case 'u':
		case 'U':
		case 'v':
		case ';':
		case '$':
		case '@':
		case '*':
		case '&':
		case '\\':
			return TRUE;
	}
	return FALSE;
}

int is_variable(struct session *ses, char *str)
{
	struct listroot *root;
	char temp[BUFFER_SIZE], *ptt;
	int i = 1;

	while (str[i] == str[0])
	{
		i++;
	}

	if (str[i] == DEFAULT_OPEN)
	{
		return TRUE;
	}

	if (str[i] != '_' && !is_alpha(str[i]))
	{
		return FALSE;
	}

	ptt = temp;

	while (is_alnum(str[i]) || str[i] == '_')
	{
		if (ptt - temp < BUFFER_SIZE - 1)
		{
			*ptt++ = str[i];
		}

		i++;
	}
	*ptt = 0;

	root = search_nest_base_ses(ses, temp);

	if (root == NULL)
	{
		return FALSE;
	}

	if (search_node_list(root, temp) == NULL)
	{
		return FALSE;
	}

	return TRUE;
}

int is_function(struct session *ses, char *str)
{
	char temp[BUFFER_SIZE], *ptt;
	int i = 1;

	while (str[i] == str[0])
	{
		i++;
	}

	if (str[i] != '_' && !is_alpha(str[i]))
	{
		return FALSE;
	}

	ptt = temp;

	while (is_alnum(str[i]) || str[i] == '_')
	{
		if (ptt - temp < BUFFER_SIZE - 1)
		{
			*ptt++ = str[i];
		}

		i++;
	}
	*ptt = 0;

	if (str[i] != DEFAULT_OPEN)
	{
		return FALSE;
	}

	if (search_node_list(ses->list[LIST_FUNCTION], temp) == NULL)
	{
		if (find_session(temp) == NULL)
		{
			return FALSE;
		}
	}

	return TRUE;
}



char *fuzzy_char(struct session *ses, char val1, char val2, int mode)
{
	static char out[10][3];
	static int cnt;
	int tmp;

	cnt = (cnt + 1) % 10;

	switch (mode)
	{
		case 8:
			tmp = c256_val(val2) - 1 + generate_rand(ses) % 3;

			tmp = URANGE(0, tmp, 5);

			if (isupper(val2))
			{
				sprintf(out[cnt], "%c", toupper(int_to_256[tmp]));
			}
			else
			{
				sprintf(out[cnt], "%c", tolower(int_to_256[tmp]));
			}
			break;

		case 12:
			tmp = c4096_val(0, val2);

			tmp = tmp - 2 + generate_rand(ses) % 4;

			tmp = URANGE(0, tmp, 15);

			sprintf(out[cnt], "%c", int_to_hex[tmp]);
			break;

		case 24:
			tmp = c4096_val(val1, val2);

			tmp = (tmp - 12 + generate_rand(ses) % 24);

			tmp = URANGE(0, tmp, 255);

			sprintf(out[cnt], "%c%c", int_to_hex[tmp / 16], int_to_hex[tmp % 16]);
			break;

		default:
			tintin_printf2(ses, "dim_char: invalid mode");
			break;
	}
	return out[cnt];
}

char *fuzzy_color_code(struct session *ses, char *in)
{
	static char *pto, out[10][100];
	static int cnt;
	char *pti, buf[100];
	int tmp;

	if (*in == 0 || strlen(in) > 50)
	{
		return "";
	}

	strcpy(buf, in);

	pti = buf;
	cnt = (cnt + 1) % 10;
	pto = out[cnt];

	while (*pti)
	{
		if (pti[0] == '<')
		{
			if (pti[1] == 0 || pti[2] == 0 || pti[3] == 0 || pti[4] == 0)
			{
				return out[cnt];
			}

			if (pti[4] == '>')
			{
				if (is_digit(pti[1]) && is_digit(pti[2]) && is_digit(pti[3]))
				{
					pto += sprintf(pto, "<%c%c%c>", pti[1], pti[2], pti[3]);
				}
				else if (pti[1] >= 'a' && pti[1] <= 'f' && pti[2] >= 'a' && pti[2] <= 'f' && pti[3] >= 'a' && pti[3] <= 'f')
				{
					pto += sprintf(pto, "<%s%s%s>", fuzzy_char(ses, 0, pti[1], 8), fuzzy_char(ses, 0, pti[2], 8), fuzzy_char(ses, 0, pti[3], 8));
				}
				else if (pti[1] >= 'A' && pti[1] <= 'F' && pti[2] >= 'A' && pti[2] <= 'F' && pti[3] >= 'A' && pti[3] <= 'F')
				{
					pto += sprintf(pto, "<%s%s%s>", fuzzy_char(ses, 0, pti[1], 8), fuzzy_char(ses, 0, pti[2], 8), fuzzy_char(ses, 0, pti[3], 8));
				}
				else if ((pti[1] == 'g' || pti[1] == 'G') && is_digit(pti[2]) && is_digit(pti[3]))
				{
					tmp = (pti[2] - '0') * 10 + (pti[3] - '0') - 3 + generate_rand(ses) % 7;

					pto += sprintf(pto, "<%c%02d>", pti[1], URANGE(0, tmp, 23));
				}
				else
				{
					return out[cnt];
				}
				pti += 5;
			}
			else if (toupper((int) pti[1]) == 'F')
			{
				if (is_hex(pti[2]) && is_hex(pti[3]) && is_hex(pti[4]) && pti[5] == '>')
				{
					pto += sprintf(pto, "<F%s%s%s>", fuzzy_char(ses, 0, pti[2], 12), fuzzy_char(ses, 0, pti[3], 12), fuzzy_char(ses, 0, pti[4], 12));

					pti += 6;
				}
				else if ((pti[2] == '?' || pti[3] == '?' || pti[4] == '?') && pti[5] == '>')
				{
					c4096_rnd(ses, &pti[2]);

					pto += sprintf(pto, "<F%c%c%c>", pti[2], pti[3], pti[4]);

					pti += 6;
				}
				else if (is_hex(pti[2]) && is_hex(pti[3]) && is_hex(pti[4]) && is_hex(pti[5]) && is_hex(pti[6]) && is_hex(pti[7]) && pti[8] == '>')
				{
					pto += sprintf(pto, "<F%s%s%s>", fuzzy_char(ses, pti[3], pti[4], 24), fuzzy_char(ses, pti[4], pti[5], 24), fuzzy_char(ses, pti[7], pti[7], 24));

					pti += 9;
				}
				else
				{
					return out[cnt];
				}
			}
			else if (toupper((int) pti[1]) == 'B')
			{
				if (is_hex(pti[2]) && is_hex(pti[3]) && is_hex(pti[4]) && pti[5] == '>')
				{
					pto += sprintf(pto, "<B%s%s%s>", fuzzy_char(ses, 0, pti[2], 12), fuzzy_char(ses, 0, pti[3], 12), fuzzy_char(ses, 0, pti[4], 12));

					pti += 6;
				}
				else if ((pti[2] == '?' || pti[3] == '?' || pti[4] == '?') && pti[5] == '>')
				{
					c4096_rnd(ses, &pti[2]);

					pto += sprintf(pto, "<B%c%c%c>", pti[2], pti[3], pti[4]);

					pti += 6;
				}
				else if (is_hex(pti[2]) && is_hex(pti[3]) && is_hex(pti[4]) && is_hex(pti[5]) && is_hex(pti[6]) && is_hex(pti[7]) && pti[8] == '>')
				{
					pto += sprintf(pto, "<B%s%s%s>", fuzzy_char(ses, pti[2], pti[3], 24), fuzzy_char(ses, pti[4], pti[5], 24), fuzzy_char(ses, pti[6], pti[7], 24));

					pti += 9;
				}
				else
				{
					return out[cnt];
				}
			}
			else
			{
				return out[cnt];
			}
		}
		else
		{
			return out[cnt];
		}
	}
	return out[cnt];
}

char *dim_char(struct session *ses, char val1, char val2, int mod, int mode)
{
	static char out[10][3];
	static int cnt;
	int tmp;

	cnt = (cnt + 1) % 10;

	switch (mode)
	{
		case 8:
			tmp = c256_val(val2) - mod;

			tmp = URANGE(0, tmp, 5);

			if (isupper(val2))
			{
				sprintf(out[cnt], "%c", toupper(int_to_256[tmp]));
			}
			else
			{
				sprintf(out[cnt], "%c", tolower(int_to_256[tmp]));
			}
			break;

		case 12:
			tmp = c4096_val(0, val2);

			tmp = tmp - mod - generate_rand(ses) % 3;

			tmp = URANGE(0, tmp, 15);

			sprintf(out[cnt], "%c", int_to_hex[tmp]);
			break;

		case 24:
			tmp = c4096_val(val1, val2);

			tmp = tmp - mod - generate_rand(ses) % 2;

			tmp = URANGE(0, tmp, 255);

			sprintf(out[cnt], "%c%c", int_to_hex[tmp / 16], int_to_hex[tmp % 16]);
			break;

		default:
			tintin_printf2(ses, "dim_char: invalid mode");
			break;
	}
	return out[cnt];
}

char *dim_color_code(struct session *ses, char *in, int mod)
{
	static char *pto, out[10][60], buf[60];
	char *pti;
	static int cnt;
	int tmp;

	if (*in == 0 || strlen(in) > 40)
	{
		return "";
	}

	strcpy(buf, in);

	pti = buf;
	cnt = (cnt + 1) % 10;
	pto = out[cnt];

	if (mod < 0)
	{
		strcpy(pto, buf);

		return out[cnt];
	}

	*pto = 0;

	while (*pti)
	{
		if (pti[0] == '<')
		{
			if (pti[1] == 0 || pti[2] == 0 || pti[3] == 0 || pti[4] == 0)
			{
				return out[cnt];
			}

			if (pti[4] == '>')
			{
				if (is_digit(pti[1]) && is_digit(pti[2]) && is_digit(pti[3]))
				{
					pto += sprintf(pto, "<%c%c%c>", pti[1], pti[2], pti[3]);
				}
				else if (pti[1] >= 'a' && pti[1] <= 'f' && pti[2] >= 'a' && pti[2] <= 'f' && pti[3] >= 'a' && pti[3] <= 'f')
				{
					pto += sprintf(pto, "<%s%s%s>", dim_char(ses, 0, pti[1], mod, 8), dim_char(ses, 0, pti[2], mod, 8), dim_char(ses, 0, pti[3], mod, 8));
				}
				else if (pti[1] >= 'A' && pti[1] <= 'F' && pti[2] >= 'A' && pti[2] <= 'F' && pti[3] >= 'A' && pti[3] <= 'F')
				{
					pto += sprintf(pto, "<%s%s%s>", dim_char(ses, 0, pti[1], mod, 8), dim_char(ses, 0, pti[2], mod, 8), dim_char(ses, 0, pti[3], mod, 8));
				}
				else if ((pti[1] == 'g' || pti[1] == 'G') && is_digit(pti[2]) && is_digit(pti[3]))
				{
					tmp = (pti[2] - '0') * 10 + (pti[3] - '0') - mod;

					pto += sprintf(pto, "<%c%02d>", pti[1], URANGE(0, tmp, 23));
				}
				else
				{
					return out[cnt];
				}
				pti += 5;
			}
			else if (toupper((int) pti[1]) == 'F')
			{
				if ((pti[2] == '?' || pti[3] == '?' || pti[4] == '?') && pti[5] == '>')
				{
					c4096_rnd(ses, &pti[2]);
				}

				if (is_hex(pti[2]) && is_hex(pti[3]) && is_hex(pti[4]) && pti[5] == '>')
				{
					pto += sprintf(pto, "<F%s%s%s>", dim_char(ses, 0, pti[2], mod, 12), dim_char(ses, 0, pti[3], mod, 12), dim_char(ses, 0, pti[4], mod, 12));

					pti += 6;
				}
				else if (is_hex(pti[2]) && is_hex(pti[3]) && is_hex(pti[4]) && is_hex(pti[5]) && is_hex(pti[6]) && is_hex(pti[7]) && pti[8] == '>')
				{
					pto += sprintf(pto, "<F%s%s%s>", dim_char(ses, pti[2], pti[3], mod, 24), dim_char(ses, pti[4], pti[5], mod, 24), dim_char(ses, mod, pti[6], pti[7], 24));

					pti += 9;
				}
				else
				{
					return out[cnt];
				}
			}
			else if (toupper((int) pti[1]) == 'B')
			{
				if ((pti[2] == '?' || pti[3] == '?' || pti[4] == '?') && pti[5] == '>')
				{
					c4096_rnd(ses, &pti[2]);
				}

				if (is_hex(pti[2]) && is_hex(pti[3]) && is_hex(pti[4]) && pti[5] == '>')
				{
					pto += sprintf(pto, "<B%s%s%s>", dim_char(ses, 0, pti[2], mod, 12), dim_char(ses, 0, pti[3], mod, 12), dim_char(ses, 0, pti[4], mod, 12));

					pti += 6;
				}
				else if (toupper((int) pti[1]) == 'B' && is_hex(pti[2]) && is_hex(pti[3]) && is_hex(pti[4]) && is_hex(pti[5]) && is_hex(pti[6]) && is_hex(pti[7]) && pti[8] == '>')
				{
					pto += sprintf(pto, "<B%s%s%s>", dim_char(ses, pti[2], pti[3], mod, 24), dim_char(ses, pti[4], pti[5], mod, 24), dim_char(ses, pti[6], pti[7], mod, 24));

					pti += 9;
				}
				else
				{
					return out[cnt];
				}
			}
			else
			{
				return out[cnt];
			}
		}
	}
	return out[cnt];

}

char lit_char(struct session *ses, char max, char val, int mod, int mode)
{
	int tmp;

	switch (mode)
	{
		case 8:
			tmp = val + mod;

			return UMIN(max, tmp);

		case 12:
			tmp = c4096_val(0, val);

			tmp = URANGE(0, tmp + mod, 15);

			return int_to_hex[tmp];
	}
	return val;
}

char *lit_color_code(struct session *ses, char *pti, int mod)
{
	static char fuzzy[10][20];
	static int cnt;
	int tmp;

	cnt = (cnt + 1) % 10;

	if (pti[0] == '<')
	{
		if (pti[1] == 0 || pti[2] == 0 || pti[3] == 0 || pti[4] == 0)
		{
			return "";
		}

		if (pti[4] == '>')
		{
			if (is_digit(pti[1]) && is_digit(pti[2]) && is_digit(pti[3]))
			{
				sprintf(fuzzy[cnt], "<%c%c%c>%.9s", pti[1], pti[2], pti[3], &pti[5]);

				return fuzzy[cnt];
			}

			if (pti[1] >= 'a' && pti[1] <= 'f' && pti[2] >= 'a' && pti[2] <= 'f' && pti[3] >= 'a' && pti[3] <= 'f')
			{
				sprintf(fuzzy[cnt], "<%c%c%c>%.9s", lit_char(ses, 'f', pti[1], mod, 8), lit_char(ses, 'f', pti[2], mod, 8), lit_char(ses, 'f', pti[3], mod, 8), &pti[5]);

				return fuzzy[cnt];
			}

			if (pti[1] >= 'A' && pti[1] <= 'F' && pti[2] >= 'A' && pti[2] <= 'F' && pti[3] >= 'A' && pti[3] <= 'F')
			{
				sprintf(fuzzy[cnt], "<%c%c%c>%.9s", lit_char(ses, 'F', pti[1], mod, 8), lit_char(ses, 'F', pti[2], mod, 8), lit_char(ses, 'F', pti[3], mod, 8), &pti[5]);

				return fuzzy[cnt];
			}
		}

		{
			if (pti[1] == 'g' || pti[1] == 'G')
			{
				if (is_digit(pti[2]) && is_digit(pti[3]))
				{
					tmp = (pti[2] - '0') * 10 + (pti[3] - '0');

					tmp -= mod;

					sprintf(fuzzy[cnt], "<%c%02d>%.9s", pti[1], URANGE(0, tmp, 23), &pti[5]);

					return fuzzy[cnt];
				}
				return "";
			}
		}

		if (pti[5] == 0)
		{
			return "";
		}

		if (toupper((int) pti[1]) == 'F')
		{
			if (is_hex(pti[2]) && is_hex(pti[3]) && is_hex(pti[4]) && pti[5] == '>')
			{
				sprintf(fuzzy[cnt], "<F%c%c%c>%.9s", lit_char(ses, 'F', pti[2], mod, 12), lit_char(ses, 'F', pti[3], mod, 12), lit_char(ses, 'F', pti[4], mod, 12), &pti[6]);

				return fuzzy[cnt];
			}
			else if ((pti[2] == '?' || pti[3] == '?' || pti[4] == '?') && pti[5] == '>')
			{
				sprintf(fuzzy[cnt], "<F%c%c%c>%.9s", pti[2], pti[3], pti[4], &pti[6]);

				c4096_rnd(ses, &fuzzy[cnt][2]);

				return dim_color_code(ses, fuzzy[cnt], mod);
			}
			else if (is_hex(pti[2]) && is_hex(pti[3]) && is_hex(pti[4]) && is_hex(pti[5]) && is_hex(pti[6]) && is_hex(pti[7]) && pti[8] == '>')
			{
				sprintf(fuzzy[cnt], "<F%c%c%c>%.9s", lit_char(ses, 'F', pti[2], mod, 12), lit_char(ses, 'F', pti[4], mod, 12), lit_char(ses, mod, pti[6], 'F', 12), &pti[9]);

				return fuzzy[cnt];
			}
			return "";
		}

		if (toupper((int) pti[1]) == 'B')
		{
			if (is_hex(pti[2]) && is_hex(pti[3]) && is_hex(pti[4]) && pti[5] == '>')
			{
				sprintf(fuzzy[cnt], "<B%c%c%c>%.9s", lit_char(ses, 'F', pti[2], mod, 12), lit_char(ses, 'F', pti[3], mod, 12), lit_char(ses, 'F', pti[4], mod, 12), &pti[6]);

				return fuzzy[cnt];
			}
			if ((pti[2] == '?' || pti[3] == '?' || pti[4] == '?') && pti[5] == '>')
			{
				sprintf(fuzzy[cnt], "<B%c%c%c>%.9s", pti[2], pti[3], pti[4], &pti[6]);

				c4096_rnd(ses, &fuzzy[cnt][2]);

				return dim_color_code(ses, fuzzy[cnt], mod);
			}
			if (is_hex(pti[2]) && is_hex(pti[3]) && is_hex(pti[4]) && is_hex(pti[5]) && is_hex(pti[6]) && is_hex(pti[7]) && pti[8] == '>')
			{
				sprintf(fuzzy[cnt], "<B%c%c%c>%.9s", lit_char(ses, 'F', pti[2], mod, 12), lit_char(ses, 'F', pti[4], mod, 12), lit_char(ses, mod, pti[6], 'F', 12), &pti[9]);

				return fuzzy[cnt];
			}
			return "";
		}
	}
	return "";
}

// color gradient <faa><afa>
// faa fba fca fda fea ffa efa dfa cfa bfa afa

int color_gradient(char *pti, int min, int max)
{
	char buf[6];
	int lvl, cap;

	if (strlen(pti) < 10)
	{
		return 0;
	}

	if (pti[0] == '<' && pti[4] == '>' && pti[5] == '<' && pti[9] == '>')
	{
		if (pti[1] == 'g' && pti[2] >= '0' && pti[2] <= '2' && pti[3] >= '0' && pti[3] <= '9')
		{
			if (pti[6] == 'g' && pti[7] >= '0' && pti[7] <= '2' && pti[8] >= '0' && pti[8] <= '9')
			{
				int bot = (pti[2] - '0') * 10 + pti[3] - '0';
				int top = (pti[7] - '0') * 10 + pti[8] - '0';

				cap = bot + (top - bot) * min / max;

				if (cap < 0 || cap > 23)
				{
					return 0;
				}
				pti[7] = '0' + cap / 10;
				pti[8] = '0' + cap % 10;

				return 1;
			}
		}
				
		if (pti[1] >= 'a' && pti[1] <= 'f' && pti[2] >= 'a' && pti[2] <= 'f' && pti[3] >= 'a' && pti[3] <= 'f')
		{
			if (pti[6] >= 'a' && pti[6] <= 'f' && pti[7] >= 'a' && pti[7] <= 'f' && pti[8] >= 'a' && pti[8] <= 'f')
			{
				buf[1] = pti[1];
				buf[2] = pti[2];
				buf[3] = pti[3];

				for (cap = lvl = 0 ; cap < 50 ; cap++)
				{
//					printf("cap %2d lvl %d <%c%c%c>\n",cap,lvl,buf[1],buf[2],buf[3]);

					if (lvl == 0)
					{
						if (buf[1] > 'a' && buf[1] < 'f')
						{
							buf[1]++;
							continue;
						}
						if (buf[2] > 'a' && buf[2] < 'f')
						{
							buf[2]++;
							continue;
						}
						if (buf[3] > 'a' && buf[3] < 'f')
						{
							buf[3]++;
							continue;
						}
						lvl++;
					}

					if (lvl == 1)
					{
						if (pti[6] > 'a' && buf[1] < 'f')
						{
							buf[1]++;
							continue;
						}
						if (pti[7] > 'a' && buf[2] < 'f')
						{
							buf[2]++;
							continue;
						}
						if (pti[8] > 'a' && buf[3] < 'f')
						{
							buf[3]++;
							continue;
						}
						lvl++;
					}
					
					if (buf[1] > 'a' && pti[6] < buf[1])
					{
						buf[1]--;
						continue;
					}

					if (buf[2] > 'a' && pti[7] < buf[2])
					{
						buf[2]--;
						continue;
					}

					if (buf[3] > 'a' && pti[8] < buf[3])
					{
						buf[3]--;
						continue;
					}
					break;
				}
				cap = cap * min / max;

				buf[1] = pti[1];
				buf[2] = pti[2];
				buf[3] = pti[3];

				for (min = lvl = 0 ; min < cap ; min++)
				{
					if (lvl == 0)
					{
						if (buf[1] > 'a' && buf[1] < 'f')
						{
							buf[1]++;
							continue;
						}
						if (buf[2] > 'a' && buf[2] < 'f')
						{
							buf[2]++;
							continue;
						}
						if (buf[3] > 'a' && buf[3] < 'f')
						{
							buf[3]++;
							continue;
						}
						lvl++;
					}

					if (lvl == 1)
					{
						if (pti[6] > 'a' && buf[1] < 'f')
						{
							buf[1]++;
							continue;
						}
						if (pti[7] > 'a' && buf[2] < 'f')
						{
							buf[2]++;
							continue;
						}
						if (pti[8] > 'a' && buf[3] < 'f')
						{
							buf[3]++;
							continue;
						}
						lvl++;
					}
					
					if (pti[6] < buf[1])
					{
						buf[1]--;
						continue;
					}
					if (pti[7] < buf[2])
					{
						buf[2]--;
						continue;
					}
					if (pti[8] < buf[3])
					{
						buf[3]--;
						continue;
					}
					break;
				}

				pti[6] = buf[1];
				pti[7] = buf[2];
				pti[8] = buf[3];

				return 1;
			}
		}
	}
	return 0;
}


static int substitute_core(struct session *ses, char *string, struct ttv3_sub_out *out, int flags)
{
	struct listnode *node;
	struct listroot *root;
	struct session *sesptr;
	char *temp = NULL, *buf = NULL, *pti, *ptt, *str;
	char *pte, old[12] = { 0 };
	int i, skip, cnt, escape = FALSE, flags_neol = flags;
	size_t start_len = out->len;

	push_call("substitute_core(%p,%p,%p,%d)",ses,string,out,flags);

	pti = string;

	DEL_BIT(flags_neol, SUB_EOL|SUB_LNF);

	while (TRUE)
	{
		if (HAS_BIT(ses->charset, CHARSET_FLAG_EUC) && is_euc_head(ses, pti) && pti[1] != '\0')
		{
			sub_out_putc(out, *pti++);
			sub_out_putc(out, *pti++);
			continue;
		}

		switch (*pti)
		{
			case '\0':
				if (HAS_BIT(flags, SUB_EOL))
				{
					if (HAS_BIT(ses->telopts, TELOPT_FLAG_CR|TELOPT_FLAG_LF))
					{
						if (HAS_BIT(ses->telopts, TELOPT_FLAG_CR))
						{
							sub_out_putc(out, '\r');
						}
						if (HAS_BIT(ses->telopts, TELOPT_FLAG_LF))
						{
							sub_out_putc(out, '\n');
						}
						if (HAS_BIT(ses->telopts, TELOPT_FLAG_NUL))
						{
							sub_out_putc(out, '\0');
						}
					}
					else if (HAS_BIT(ses->flags, SES_FLAG_RUN))
					{
						sub_out_putc(out, '\r');
					}
					else
					{
						sub_out_putc(out, '\r');
						sub_out_putc(out, '\n');
					}
				}

				if (HAS_BIT(flags, SUB_LNF))
				{
					sub_out_putc(out, '\n');
				}

				sub_out_finish(out);

				pop_call();
				return (int) (out->len - start_len);

			case '@':
				if (HAS_BIT(flags, SUB_FUN) && !HAS_BIT(ses->list[LIST_FUNCTION]->flags, LIST_FLAG_IGNORE))
				{
					char *farg, *fbuf, *ftmp, *fbody;

					i = 1;
					escape = FALSE;
					sesptr = NULL;

					if (!temp)
					{
						temp = str_alloc_stack(0);
					}

					while (pti[i] == '@')
					{
						escape = TRUE;

						i++;
					}

					if (pti[i] == DEFAULT_OPEN)
					{
						i = sub_arg_in_braces(ses, &pti[i], temp, GET_ONE, flags_neol) - pti;
					}
					else
					{
						for (ptt = temp ; is_alnum(pti[i]) || pti[i] == '_' ; i++)
						{
							if (ptt - temp < BUFFER_SIZE - 1)
							{
								*ptt++ = pti[i];
							}
						}
						*ptt = 0;
					}

					if (pti[i] != DEFAULT_OPEN)
					{
						while (*pti == '@')
						{
							sub_out_putc(out, *pti++);
						}
						continue;
					}

					node = search_node_list(ses->list[LIST_FUNCTION], temp);

					if (node == NULL)
					{
						sesptr = find_session(temp);
					}

					if (sesptr == NULL && node == NULL)
					{
						show_debug(ses, LIST_FUNCTION, NULL, COLOR_DEBUG "#DEBUG: UNDEFINED FUNCTION " COLOR_BRACE "{" COLOR_STRING "%s" COLOR_BRACE "}", temp);

						while (*pti == '@')
						{
							sub_out_putc(out, *pti++);
						}
						continue;
					}

					if (escape)
					{
						pti++;

						while (*pti == '@')
						{
							sub_out_putc(out, *pti++);
						}
						continue;
					}

					farg = str_alloc((int) strlen(&pti[i]));

					pti = get_arg_in_braces(ses, &pti[i], farg, GET_ONE);

					if (sesptr)
					{
						substitute_core(sesptr, farg, out, flags_neol);

						str_free(farg);

						continue;
					}

					fbuf = str_dup("");

					substitute_str(ses, farg, &fbuf, flags_neol);

					str_free(farg);

					show_debug(ses, LIST_FUNCTION, node, COLOR_DEBUG "#DEBUG FUNCTION " COLOR_BRACE "{" COLOR_STRING "%s" COLOR_BRACE "}", node->arg1);

					RESTRING(gtd->vars[0], fbuf);

					ftmp = str_alloc((int) strlen(fbuf));
					pte = fbuf;

					for (i = 1 ; i < 100 ; i++)
					{
						gtd->varc = i;

						if (*pte == 0)
						{
							while (i < 100)
							{
								*gtd->vars[i++] = 0;
							}
							break;
						}

						pte = get_arg_in_braces(ses, pte, ftmp, GET_ALL);

						RESTRING(gtd->vars[i], ftmp);

						if (*pte == COMMAND_SEPARATOR)
						{
							pte++;
						}
					}

					str_free(ftmp);
					str_free(fbuf);

					fbody = str_dup("");

					substitute_str(ses, node->arg2, &fbody, SUB_ARG);

					if (node->shots && --node->shots == 0)
					{
						delete_node_list(ses, LIST_FUNCTION, node);
					}

					script_driver(ses, LIST_FUNCTION, node, fbody);

					str_free(fbody);

					node = search_nest_node_ses(ses, "result");

					if (node)
					{
						if (node->root)
						{
							str = str_dup("");

							show_nest_node(node, &str, TRUE);

							substitute_core(ses, str, out, flags_neol);

							str_free(str);
						}
						else
						{
							// sub color codes

							substitute_core(ses, node->arg2, out, flags_neol);
						}
					}
					else
					{
						sub_out_puts(out, "$result");
					}
				}
				else
				{
					if (HAS_BIT(flags, SUB_SEC) && !HAS_BIT(flags, SUB_ARG) && is_function(ses, pti))
					{
						sub_out_putc(out, '\\');
					}
					sub_out_putc(out, *pti++);
				}
				break;

			case '*':
				if (HAS_BIT(flags, SUB_VAR) && !HAS_BIT(ses->list[LIST_VARIABLE]->flags, LIST_FLAG_IGNORE) && is_variable(ses, pti))
				{
					int brace = FALSE;
					i = 1;
					escape = FALSE;

					if (!temp)
					{
						temp = str_alloc_stack(0);
					}
					if (!buf)
					{
						buf = str_alloc_stack(0);
					}

					while (pti[i] == '*')
					{
						escape = TRUE;

						i++;
					}

					if (pti[i] == DEFAULT_OPEN)
					{
						brace = TRUE;

						sub_arg_in_braces(ses, &pti[i], buf, GET_ONE, flags_neol);

						get_arg_to_brackets(ses, buf, temp);
					}
					else
					{
						ptt = temp;

						while (is_alnum(pti[i]) || pti[i] == '_')
						{
							if (ptt - temp < BUFFER_SIZE - 1)
							{
								*ptt++ = pti[i];
							}

							i++;
						}
						*ptt = 0;
					}

					if (*temp)
					{
						root = search_nest_base_ses(ses, temp);

						if (root)
						{
							node = search_node_list(root, temp);
						}
						else
						{
							root = ses->list[LIST_VARIABLE];
							node = NULL;
						}
					}
					else
					{
						root = ses->list[LIST_VARIABLE];
						node = NULL;
					}

					if (brace == FALSE && node == NULL)
					{
						while (*pti == '*')
						{
							sub_out_putc(out, *pti++);
						}
						continue;
					}

					if (escape)
					{
						pti++;

						while (*pti == '*')
						{
							sub_out_putc(out, *pti++);
						}
						continue;
					}

					pti = sub_extract_var_expr(ses, pti, i, brace, temp, buf, flags_neol);

					str = str_dup("");

					get_nest_node_key(root, buf, &str, brace);

					substitute_core(ses, str, out, flags_neol - SUB_VAR);

					str_free(str);
				}
				else
				{
					if (HAS_BIT(flags, SUB_SEC) && !HAS_BIT(flags, SUB_ARG) && is_variable(ses, pti))
					{
						sub_out_putc(out, '\\');
					}
					sub_out_putc(out, *pti++);
				}
				break;

			case '$':
				if (HAS_BIT(flags, SUB_VAR) && !HAS_BIT(ses->list[LIST_VARIABLE]->flags, LIST_FLAG_IGNORE) && is_variable(ses, pti))
				{
					int brace = FALSE;
					i = 1;
					escape = FALSE;

					if (!temp)
					{
						temp = str_alloc_stack(0);
					}
					if (!buf)
					{
						buf = str_alloc_stack(0);
					}

					while (pti[i] == '$')
					{
						escape = TRUE;

						i++;
					}

					if (pti[i] == DEFAULT_OPEN)
					{
						brace = TRUE;

						sub_arg_in_braces(ses, &pti[i], buf, GET_ONE, flags_neol);

						get_arg_to_brackets(ses, buf, temp);
					}
					else
					{
						ptt = temp;

						while (is_alnum(pti[i]) || pti[i] == '_')
						{
							if (ptt - temp < BUFFER_SIZE - 1)
							{
								*ptt++ = pti[i];
							}

							i++;
						}
						*ptt = 0;
					}

					if (*temp)
					{
						root = search_nest_base_ses(ses, temp);

						if (root)
						{
							node = search_node_list(root, temp);
						}
						else
						{
							root = ses->list[LIST_VARIABLE];
							node = NULL;
						}
					}
					else
					{
						root = ses->list[LIST_VARIABLE];
						node = NULL;
					}

					if (brace == FALSE && node == NULL)
					{
						while (*pti == '$')
						{
							sub_out_putc(out, *pti++);
						}
						continue;
					}

					if (escape)
					{
						pti++;

						while (*pti == '$')
						{
							sub_out_putc(out, *pti++);
						}
						continue;
					}

					pti = sub_extract_var_expr(ses, pti, i, brace, temp, buf, flags_neol);

					str = str_dup("");

					get_nest_node_val(root, buf, &str, brace);

					substitute_core(ses, str, out, flags_neol - SUB_VAR);

					str_free(str);
				}
				else
				{
					if (HAS_BIT(flags, SUB_SEC) && !HAS_BIT(flags, SUB_ARG) && is_variable(ses, pti))
					{
						sub_out_putc(out, '\\');
					}
					sub_out_putc(out, *pti++);
				}
				break;

			case '&':
				if (HAS_BIT(flags, SUB_CMD) && (is_digit(pti[1]) || pti[1] == '&'))
				{
					if (pti[1] == '&')
					{
						while (pti[1] == '&')
						{
							sub_out_putc(out, *pti++);
						}
						if (is_digit(pti[1]))
						{
							pti++;
						}
						else
						{
							sub_out_putc(out, *pti++);
						}
					}
					else
					{
						i = is_digit(pti[2]) ? (pti[1] - '0') * 10 + pti[2] - '0' : pti[1] - '0';

						sub_out_puts(out, gtd->cmds[i]);
						pti += is_digit(pti[2]) ? 3 : 2;
					}
				}
				else if (HAS_BIT(flags, SUB_VAR) && !HAS_BIT(ses->list[LIST_VARIABLE]->flags, LIST_FLAG_IGNORE) && is_variable(ses, pti))
				{
					int brace = FALSE;
					i = 1;
					escape = FALSE;

					if (!temp)
					{
						temp = str_alloc_stack(0);
					}
					if (!buf)
					{
						buf = str_alloc_stack(0);
					}

					while (pti[i] == '&')
					{
						escape = TRUE;

						i++;
					}

					if (pti[i] == DEFAULT_OPEN)
					{
						brace = TRUE;

						sub_arg_in_braces(ses, &pti[i], buf, GET_ONE, flags_neol);

						get_arg_to_brackets(ses, buf, temp);
					}
					else
					{
						ptt = temp;

						while (is_alnum(pti[i]) || pti[i] == '_')
						{
							if (ptt - temp < BUFFER_SIZE - 1)
							{
								*ptt++ = pti[i];
							}

							i++;
						}
						*ptt = 0;
					}

					if (*temp)
					{
						root = search_nest_base_ses(ses, temp);

						if (root)
						{
							node = search_node_list(root, temp);
						}
						else
						{
							root = ses->list[LIST_VARIABLE];
							node = NULL;
						}
					}
					else
					{
						root = ses->list[LIST_VARIABLE];
						node = NULL;
					}

					if (brace == FALSE && node == NULL)
					{
						while (*pti == '&')
						{
							sub_out_putc(out, *pti++);
						}
						continue;
					}

					if (escape)
					{
						pti++;

						while (*pti == '&')
						{
							sub_out_putc(out, *pti++);
						}
						continue;
					}

					pti = sub_extract_var_expr(ses, pti, i, brace, temp, buf, flags_neol);

					str = str_dup("");

					get_nest_index(root, buf, &str, brace);

					substitute_core(ses, str, out, flags_neol - SUB_VAR);

					str_free(str);
				}
				else
				{
					if (HAS_BIT(flags, SUB_SEC) && !HAS_BIT(flags, SUB_ARG) && is_variable(ses, pti))
					{
						sub_out_putc(out, '\\');
					}
					sub_out_putc(out, *pti++);
				}
				break;

			case '%':
				if (HAS_BIT(flags, SUB_ARG) && (is_digit(pti[1]) || pti[1] == '%'))
				{
					if (pti[1] == '%')
					{
						while (pti[1] == '%')
						{
							sub_out_putc(out, *pti++);
						}
						if (is_digit(pti[1]))
						{
							pti++;
						}
						else
						{
							sub_out_putc(out, *pti++);
						}
					}
					else
					{
						i = is_digit(pti[2]) ? (pti[1] - '0') * 10 + pti[2] - '0' : pti[1] - '0';

						ptt = gtd->vars[i];

						while (*ptt)
						{
							if (HAS_BIT(ses->charset, CHARSET_FLAG_EUC) && is_euc_head(ses, ptt) && ptt[1] != '\0')
							{
								sub_out_putc(out, *ptt++);
								sub_out_putc(out, *ptt++);
								continue;
							}

							if (HAS_BIT(flags, SUB_SEC))
							{
								switch (*ptt)
								{
									case '\e':
										skip = find_secure_color_code(ptt);

										if (skip)
										{
											sub_out_putn(out, ptt, strnlen(ptt, (size_t) skip));
											ptt += skip - 1;
										}
										else
										{
											sub_out_putc(out, *ptt);
										}
										break;

									case '\\':
										sub_out_putn(out, "\\\\", 2);
										break;

									case '{':
										sub_out_putn(out, "\\x7B", 4);
										break;

									case '}':
										sub_out_putn(out, "\\x7D", 4);
										break;

									case '$':
									case '&':
									case '*':
										if (is_variable(ses, ptt))
										{
											sub_out_putc(out, '\\');
											sub_out_putc(out, *ptt);
										}
										else
										{
											sub_out_putc(out, *ptt);
										}
										break;

									case '@':
										if (is_function(ses, ptt))
										{
											sub_out_putc(out, '\\');
											sub_out_putc(out, *ptt);
										}
										else
										{
											sub_out_putc(out, *ptt);
										}
										break;

									case COMMAND_SEPARATOR:
										sub_out_putc(out, '\\');
										sub_out_putc(out, COMMAND_SEPARATOR);
										break;

									default:
										sub_out_putc(out, *ptt);
										break;
								}
								ptt++;
							}
							else if (HAS_BIT(flags, SUB_BRA))
							{
								switch (*ptt)
								{
									case '{':
										sub_out_putn(out, "\\x7B", 4);
										break;

									case '}':
										sub_out_putn(out, "\\x7D", 4);
										break;

									default:
										sub_out_putc(out, *ptt);
										break;
								}
								ptt++;
							}
							else
							{
								sub_out_putc(out, *ptt++);
							}
						}
						pti += is_digit(pti[2]) ? 3 : 2;
					}
				}
				else if (pti[1] == '*') // avoid %*variable triggers
				{
					sub_out_putc(out, *pti++);
					sub_out_putc(out, *pti++);
				}
				else
				{
					sub_out_putc(out, *pti++);
				}
				break;

			case '<':
				if (HAS_BIT(flags, SUB_COL))
				{
					if (old[0] && !strncmp(old, pti, strlen(old)))
					{
						pti += strlen(old);
					}
					else if (pti[1] && pti[2] && pti[3] && pti[4] == '>')
					{
						if (is_digit(pti[1]) && is_digit(pti[2]) && is_digit(pti[3]))
						{
							if (pti[1] == '9' && pti[2] == '0' && pti[3] == '0')
							{
								sub_out_puts(out, gtd->color_reset);
							}
							else if (pti[1] != '8' || pti[2] != '8' || pti[3] != '8')
							{
								char cbuf[32];
								char *cp = cbuf;

								*cp++ = ASCII_ESC;
								*cp++ = '[';

								switch (pti[1])
								{
									case '2':
										*cp++ = '2';
										*cp++ = '2';
										*cp++ = ';';
										break;
									case '8':
										break;
									default:
										*cp++ = pti[1];
										*cp++ = ';';
										break;
								}
								switch (pti[2])
								{
									case '8':
										break;
									default:
										*cp++ = '3';
										*cp++ = pti[2];
										*cp++ = ';';
										break;
								}
								switch (pti[3])
								{
									case '8':
										break;
									default:
										*cp++ = '4';
										*cp++ = pti[3];
										*cp++ = ';';
										break;
								}
								cp--;
								*cp++ = 'm';
								sub_out_putn(out, cbuf, (size_t) (cp - cbuf));
							}
							pti += sprintf(old, "<%c%c%c>", pti[1], pti[2], pti[3]);
						}
						else if (pti[1] >= 'a' && pti[1] <= 'f' && pti[2] >= 'a' && pti[2] <= 'f' && pti[3] >= 'a' && pti[3] <= 'f' && pti[4] == '>')
						{
							cnt = 16 + (pti[1] - 'a') * 36 + (pti[2] - 'a') * 6 + (pti[3] - 'a');

							if (ses->color >= 256)
							{
								sub_out_printf(out, "\e[22;38;5;%dm", cnt);
							}
							else if (ses->color == 16)
							{
								sub_out_puts(out, c256to16_fg[cnt]);
							}
							pti += sprintf(old, "<%c%c%c>", pti[1], pti[2], pti[3]);
						}
						else if (pti[1] >= 'A' && pti[1] <= 'F' && pti[2] >= 'A' && pti[2] <= 'F' && pti[3] >= 'A' && pti[3] <= 'F' && pti[4] == '>')
						{
							cnt = 16 + (pti[1] - 'A') * 36 + (pti[2] - 'A') * 6 + (pti[3] - 'A');

							if (ses->color >= 256)
							{
								sub_out_printf(out, "\e[48;5;%dm", cnt);
							}
							else if (ses->color == 16)
							{
								sub_out_puts(out, c256to16_bg[cnt]);
							}
							pti += sprintf(old, "<%c%c%c>", pti[1], pti[2], pti[3]);
						}
						else if (pti[1] == 'g' && is_digit(pti[2]) && is_digit(pti[3]) && pti[4] == '>')
						{
							cnt = 232 + (pti[2] - '0') * 10 + (pti[3] - '0');

							if (ses->color >= 256)
							{
								sub_out_printf(out, "\e[22;38;5;%dm", cnt);
							}
							else if (ses->color == 16)
							{
								sub_out_puts(out, c256to16_fg[URANGE(0, cnt, 255)]);
							}
							pti += sprintf(old, "<g%c%c>", pti[2], pti[3]);
						}
						else if (pti[1] == 'G' && is_digit(pti[2]) && is_digit(pti[3]) && pti[4] == '>')
						{
							cnt = 232 + (pti[2] - '0') * 10 + (pti[3] - '0');

							if (ses->color >= 256)
							{
								sub_out_printf(out, "\e[48;5;%dm", cnt);
							}
							else if (ses->color == 16)
							{
								sub_out_puts(out, c256to16_bg[URANGE(0, cnt, 255)]);
							}
							pti += sprintf(old, "<G%c%c>", pti[2], pti[3]);
						}
						else
						{
							sub_out_putc(out, *pti++);
						}
					}
					else if (toupper((int) pti[1]) == 'F' && is_hex(pti[2]) && is_hex(pti[3]) && is_hex(pti[4]) && pti[5] == '>')
					{
						if (ses->color == 4096)
						{
							sub_out_printf(out, "\e[38;2;%d;%d;%dm", c4096_val(pti[2], pti[2]), c4096_val(pti[3], pti[3]), c4096_val(pti[4], pti[4]));
						}
						else if (ses->color == 256)
						{
							sub_out_printf(out, "\033[38;5;%dm",  16 + c4096_to_256_val(pti[2], pti[2]) * 36 + c4096_to_256_val(pti[3], pti[3]) * 6 + c4096_to_256_val(pti[4], pti[4]));
						}
						else if (ses->color == 16)
						{
							sub_out_puts(out, c256to16_fg[16 + c4096_to_256_val(pti[2], pti[2]) * 36 + c4096_to_256_val(pti[3], pti[3]) * 6 + c4096_to_256_val(pti[4], pti[4])]);
						}
						pti += sprintf(old, "<F%c%c%c>", pti[2], pti[3], pti[4]);
					}
					else if (toupper((int) pti[1]) == 'F' && pti[2] && pti[3] && pti[4] && (pti[2] == '?' || pti[3] == '?' || pti[4] == '?') && pti[5] == '>')
					{
						c4096_rnd(ses, &pti[2]);

						if (ses->color == 4096)
						{
							sub_out_printf(out, "\e[38;2;%d;%d;%dm", c4096_val(pti[2], pti[2]), c4096_val(pti[3], pti[3]), c4096_val(pti[4], pti[4]));
						}
						else if (ses->color == 256)
						{
							sub_out_printf(out, "\033[38;5;%dm",  16 + c4096_to_256_val(pti[2], pti[2]) * 36 + c4096_to_256_val(pti[3], pti[3]) * 6 + c4096_to_256_val(pti[4], pti[4]));
						}
						else if (ses->color == 16)
						{
							sub_out_puts(out, c256to16_fg[16 + c4096_to_256_val(pti[2], pti[2]) * 36 + c4096_to_256_val(pti[3], pti[3]) * 6 + c4096_to_256_val(pti[4], pti[4])]);
						}
						pti += sprintf(old, "<F%c%c%c>", pti[2], pti[3], pti[4]);
					}
					else if (toupper((int) pti[1]) == 'F' && is_hex(pti[2]) && is_hex(pti[3]) && is_hex(pti[4]) && is_hex(pti[5]) && is_hex(pti[6]) && is_hex(pti[7]) && pti[8] == '>')
					{
						if (ses->color == 4096)
						{
							sub_out_printf(out, "\e[38;2;%d;%d;%dm", c4096_val(pti[2], pti[3]), c4096_val(pti[4], pti[5]), c4096_val(pti[6], pti[7]));
						}
						else if (ses->color == 256)
						{
							sub_out_printf(out, "\033[38;5;%dm",  16 + c4096_to_256_val(pti[2], pti[3]) * 36 + c4096_to_256_val(pti[4], pti[5]) * 6 + c4096_to_256_val(pti[6], pti[7]));
						}
						else if (ses->color == 16)
						{
							sub_out_puts(out, c256to16_fg[16 + c4096_to_256_val(pti[2], pti[3]) * 36 + c4096_to_256_val(pti[4], pti[5]) * 6 + c4096_to_256_val(pti[6], pti[7])]);
						}
						pti += sprintf(old, "<F%c%c%c%c%c%c>", pti[2], pti[3], pti[4], pti[5], pti[6], pti[7]);
					}
					else if (toupper((int) pti[1]) == 'B' && is_hex(pti[2]) && is_hex(pti[3]) && is_hex(pti[4]) && pti[5] == '>')
					{
						if (ses->color == 4096)
						{
							sub_out_printf(out, "\e[48;2;%d;%d;%dm", c4096_val(pti[2], pti[2]), c4096_val(pti[3], pti[3]), c4096_val(pti[4], pti[4]));
						}
						else if (ses->color == 256)
						{
							sub_out_printf(out, "\033[48;5;%dm",  16 + c4096_to_256_val(pti[2], pti[2]) * 36 + c4096_to_256_val(pti[3], pti[3]) * 6 + c4096_to_256_val(pti[4], pti[4]));
						}
						else if (ses->color == 16)
						{
							sub_out_puts(out, c256to16_bg[16 + c4096_to_256_val(pti[2], pti[2]) * 36 + c4096_to_256_val(pti[3], pti[3]) * 6 + c4096_to_256_val(pti[4], pti[4])]);
						}
						pti += sprintf(old, "<B%c%c%c>", pti[2], pti[3], pti[4]);
					}
					else if (toupper((int) pti[1]) == 'B' && pti[2] && pti[3] && pti[4] && (pti[2] == '?' || pti[3] == '?' || pti[4] == '?') && pti[5] == '>')
					{
						c4096_rnd(ses, &pti[2]);

						if (ses->color == 4096)
						{
							sub_out_printf(out, "\e[48;2;%d;%d;%dm", c4096_val(pti[2], pti[2]), c4096_val(pti[3], pti[3]), c4096_val(pti[4], pti[4]));
						}
						else if (ses->color == 256)
						{
							sub_out_printf(out, "\033[48;5;%dm",  16 + c4096_to_256_val(pti[2], pti[2]) * 36 + c4096_to_256_val(pti[3], pti[3]) * 6 + c4096_to_256_val(pti[4], pti[4]));
						}
						else if (ses->color == 16)
						{
							sub_out_puts(out, c256to16_bg[16 + c4096_to_256_val(pti[2], pti[2]) * 36 + c4096_to_256_val(pti[3], pti[3]) * 6 + c4096_to_256_val(pti[4], pti[4])]);
						}
						pti += sprintf(old, "<F%c%c%c>", pti[2], pti[3], pti[4]);
					}
					else if (toupper((int) pti[1]) == 'B' && is_hex(pti[2]) && is_hex(pti[3]) && is_hex(pti[4]) && is_hex(pti[5]) && is_hex(pti[6]) && is_hex(pti[7]) && pti[8] == '>')
					{
						if (ses->color == 4096)
						{
							sub_out_printf(out, "\e[48;2;%d;%d;%dm", c4096_val(pti[2], pti[3]), c4096_val(pti[4], pti[5]), c4096_val(pti[6], pti[7]));
						}
						else if (ses->color == 256)
						{
							sub_out_printf(out, "\033[48;5;%dm",  16 + c4096_to_256_val(pti[2], pti[3]) * 36 + c4096_to_256_val(pti[4], pti[5]) * 6 + c4096_to_256_val(pti[6], pti[7]));
						}
						else if (ses->color == 16)
						{
							sub_out_puts(out, c256to16_bg[16 + c4096_to_256_val(pti[2], pti[3]) * 36 + c4096_to_256_val(pti[4], pti[5]) * 6 + c4096_to_256_val(pti[6], pti[7])]);
						}
						pti += sprintf(old, "<B%c%c%c%c%c%c>", pti[2], pti[3], pti[4], pti[5], pti[6], pti[7]);
					}
					else
					{
						sub_out_putc(out, *pti++);
					}
				}
				else
				{
					sub_out_putc(out, *pti++);
				}
				break;

			case '\\':
				if (HAS_BIT(flags, SUB_ESC))
				{
					char ubuf[8];
					int ulen;

					pti++;

					switch (*pti)
					{
						case 'a':
							sub_out_putc(out, '\a');
							break;
						case 'b':
							sub_out_putc(out, '\b');
							break;
						case 'c':
							if (pti[1])
							{
								pti++;
								sub_out_putc(out, *pti % 32);
							}
							break;
						case 'e':
							sub_out_putc(out, '\e');
							break;
						case 'f':
							sub_out_putc(out, '\f');
							break;
						case 'n':
							sub_out_putc(out, '\n');
							break;
						case 'r':
							sub_out_putc(out, '\r');
							break;
						case 't':
							sub_out_putc(out, '\t');
							break;
						case 'x':
							if (pti[1] && pti[2])
							{
								sub_out_putc(out, (char) hex_number_8bit(pti + 1));
								pti += 2;
							}
							break;

						case 'u':
							if (pti[1] == '{')
							{
								if (pti[2] && pti[3] && pti[4])
								{
									if (pti[4] == '}')
									{
										ulen = unicode_8_bit(pti + 2, ubuf);
										sub_out_putn(out, ubuf, (size_t) ulen);
										pti += 4;
									}
									else if (pti[5] == '}')
									{
										ulen = unicode_12_bit(pti + 2, ubuf);
										sub_out_putn(out, ubuf, (size_t) ulen);
										pti += 5;
									}
									else if (pti[5] && pti[6])
									{
										if (pti[6] == '}')
										{
											ulen = unicode_16_bit(pti + 2, ubuf);
											sub_out_putn(out, ubuf, (size_t) ulen);
											pti += 6;
										}
										else if (pti[7] == '}')
										{
											ulen = unicode_20_bit(pti + 2, ubuf);
											sub_out_putn(out, ubuf, (size_t) ulen);
											pti += 7;
										}
										else if (pti[7] && pti[8] == '}')
										{
											ulen = unicode_21_bit(pti + 2, ubuf);
											sub_out_putn(out, ubuf, (size_t) ulen);
											pti += 8;
										}
									}
								}
							}
							else if (pti[1] && pti[2] && pti[3] && pti[4])
							{
								ulen = unicode_16_bit(pti + 1, ubuf);
								sub_out_putn(out, ubuf, (size_t) ulen);
								pti += 4;
							}
							break;

						case 'U':
							if (pti[1] && pti[2] && pti[3] && pti[4] && pti[5] && pti[6])
							{
								ulen = unicode_21_bit(pti + 1, ubuf);
								sub_out_putn(out, ubuf, (size_t) ulen);
								pti += 6;
							}
							break;

						case 'v':
							sub_out_putc(out, '\v');
							break;

						case '0':
							if (pti[1] == 0)
							{
								sub_out_putc(out, 0);
								DEL_BIT(flags, SUB_EOL);
								DEL_BIT(flags, SUB_LNF);
							}
							else if (pti[1] && pti[2])
							{
								sub_out_putc(out, (char) oct_number(pti + 1));
								pti += 2;
							}
							break;

						case '\0':
							DEL_BIT(flags, SUB_EOL);
							DEL_BIT(flags, SUB_LNF);
							continue;

						case ';':
						case '$':
						case '&':
						case '*':
						case '@':
						case '\\':
							sub_out_putc(out, *pti);
							break;

						default:
							if (HAS_BIT(flags, SUB_LIT))
							{
								pti--;
								sub_out_putc(out, *pti);
							}
							else
							{
								sub_out_putc(out, *pti);
							}
							break;
					}
					pti++;
				}
				else if (HAS_BIT(flags, SUB_SEC) && !HAS_BIT(flags, SUB_ARG))
				{
					sub_out_putc(out, '\\');
					sub_out_putc(out, *pti++);
				}
				else if (HAS_BIT(flags, SUB_LIT))
				{
					sub_out_putc(out, *pti++);
				}
				else
				{
					sub_out_putc(out, *pti++);

					if (*pti)
					{
						sub_out_putc(out, *pti++);
					}
				}
				break;

			case '\n':
				old[0] = 0;
				sub_out_putc(out, *pti++);
				break;

			case ASCII_ESC:
				if (HAS_BIT(flags, SUB_COL) && ses->color == 0)
				{
					skip = find_color_code(pti);

					if (skip)
					{
						pti += skip;
					}
					else
					{
						sub_out_putc(out, *pti++);
					}
				}
				else if (HAS_BIT(flags, SUB_SEC) && !HAS_BIT(flags, SUB_ARG))
				{
					skip = find_secure_color_code(pti);

					if (skip)
					{
						sub_out_putn(out, pti, strnlen(pti, (size_t) skip));
						pti += skip;
					}
					else
					{
						sub_out_putc(out, *pti++);
					}
				}
				else
				{
					if (HAS_BIT(flags, SUB_COL))
					{
						old[0] = 0;
					}
					sub_out_putc(out, *pti++);
				}
				break;

			case COMMAND_SEPARATOR:
				if (HAS_BIT(flags, SUB_SEC) && !HAS_BIT(flags, SUB_ARG))
				{
					sub_out_putc(out, '\\');
					sub_out_putc(out, *pti++);
				}
				else
				{
					sub_out_putc(out, *pti++);
				}
				break;

			case '{':
			case '}':
				if (HAS_BIT(flags, SUB_SEC|SUB_BRA) && !HAS_BIT(flags, SUB_ARG))
				{
					switch (*pti)
					{
						case '{':
							sub_out_putn(out, "\\x7B", 4);
							break;

						case '}':
							sub_out_putn(out, "\\x7D", 4);
							break;
					}
					pti++;
				}
				else
				{
					sub_out_putc(out, *pti++);
				}
				break;

			default:
				sub_out_putc(out, *pti++);
				break;
		}
	}
	pop_call();
	return 0;
}

int substitute_n(struct session *ses, char *string, char *result, size_t max_size, int flags)
{
	struct ttv3_sub_out out;
	char *alias_buf = NULL;
	int alias_heap = 0;
	size_t cap;
	int len;

	if (result == NULL || max_size == 0)
	{
		return 0;
	}

	if (string == NULL)
	{
		result[0] = '\0';
		return 0;
	}

	cap = (max_size - 1 > TTV3_SUB_MAX_CAP) ? TTV3_SUB_MAX_CAP : (max_size - 1);

	push_call("substitute_n(%p,%p,%p,%zu,%d)",ses,string,result,max_size,flags);

	if (string == result || ((uintptr_t) string > (uintptr_t) result && (uintptr_t) string - (uintptr_t) result < max_size))
	{
		if (max_size <= BUFFER_SIZE)
		{
			alias_buf = str_alloc_stack(0);
		}
		else
		{
			alias_buf = str_alloc((int) cap);
			alias_heap = 1;
		}
	}

	out.dyn    = NULL;
	out.buf    = alias_buf ? alias_buf : result;
	out.len    = 0;
	out.cap    = cap;
	out.trunc  = 0;
	out.buf[0] = '\0';

	len = substitute_core(ses, string, &out, flags);

	sub_out_finish(&out);

	if (alias_buf)
	{
		memcpy(result, alias_buf, out.len + 1);

		if (alias_heap)
		{
			str_free(alias_buf);
		}
	}

	pop_call();
	return len;
}

int substitute_str(struct session *ses, char *string, char **result, int flags)
{
	struct ttv3_sub_out out;
	struct str_data *str_ptr;
	int len;

	if (result == NULL || *result == NULL)
	{
		return 0;
	}

	if (string == NULL)
	{
		str_cpy(result, "");
		return 0;
	}

	str_ptr = get_str_ptr(*result);

	if (string == *result || (str_ptr->max > 0 && (uintptr_t) string > (uintptr_t) *result && (uintptr_t) string - (uintptr_t) *result < (size_t) str_ptr->max))
	{
		char *tmp = str_dup("");

		len = substitute_str(ses, string, &tmp, flags);

		str_ptr = get_str_ptr(*result);

		if (str_ptr->max <= len)
		{
			str_ptr = str_ptr_realloc(str_ptr, len);
			*result = get_str_str(str_ptr);
		}

		memcpy(*result, tmp, (size_t) len + 1);
		str_ptr->len = len;

		str_free(tmp);
		return len;
	}

	push_call("substitute_str(%p,%p,%p,%d)",ses,string,result,flags);

	out.dyn   = result;
	out.buf   = *result;
	out.len   = 0;
	out.cap   = str_ptr->max > 0 ? (size_t) (str_ptr->max - 1) : 0;
	out.trunc = 0;

	if (str_ptr->max > 0)
	{
		out.buf[0] = '\0';
	}

	len = substitute_core(ses, string, &out, flags);

	sub_out_finish(&out);

	pop_call();
	return len;
}

int substitute(struct session *ses, char *string, char *result, int flags)
{
	return substitute_n(ses, string, result, BUFFER_SIZE, flags);
}

int is_tintin_code(char *pti)
{
	switch (*pti)
	{
		case '<':
			return is_color_code(pti);

		case '\\':
			return find_escaped_color_code(pti);

		case '\e':
			return skip_vt102_codes(pti);
	}
	return 0;
}

int is_color_code(char *pti)
{
	if (pti[0] == '<')
	{
		if (pti[1] == 0 || pti[2] == 0 || pti[3] == 0 || pti[4] == 0)
		{
			return 0;
		}

		if (pti[4] == '>')
		{
			if (is_hex(pti[1]) && is_hex(pti[2]) && is_hex(pti[3]))
			{
				return 5;
			}

			if (pti[1] == 'g' || pti[1] == 'G')
			{
				if (is_digit(pti[2]) && is_digit(pti[3]))
				{
					return 5;
				}
			}
			return 0;
		}

		if (pti[5] == 0)
		{
			return 0;
		}

		if (toupper((int) pti[1]) == 'F' || toupper((int) pti[1]) == 'B')
		{
			if (is_hex(pti[2]) && is_hex(pti[3]) && is_hex(pti[4]) && pti[5] == '>')
			{
				return 6;
			}
			else if ((pti[2] == '?' || pti[3] == '?' || pti[4] == '?') && pti[5] == '>')
			{
				return 6;
			}
			else if (is_hex(pti[2]) && is_hex(pti[3]) && is_hex(pti[4]) && is_hex(pti[5]) && is_hex(pti[6]) && is_hex(pti[7]) && pti[8] == '>')
			{
				return 9;
			}
			return 0;
		}
	}
	return 0;
}

int is_color_name(char *string)
{
	int cnt, skip;

	while (*string)
	{
		switch (*string)
		{
			case ' ':
			case ';':
			case ',':
				string++;
				continue;

			case '<':
				skip = is_color_code(string);

				if (skip == 0)
				{
					return FALSE;
				}
				string += skip;
				continue;

			case '\\':
				skip = find_escaped_color_code(string);

				if (skip == 0)
				{
					return FALSE;
				}
				string += skip;
				continue;

			case '\e':
				skip = find_color_code(string);

				if (skip == 0)
				{
					return FALSE;
				}
				string += skip;
				continue;
		}

		if (is_alpha(*string))
		{
			for (cnt = 0 ; *color_table[cnt].name ; cnt++)
			{
				if (!strncmp(color_table[cnt].name, string, color_table[cnt].len))
				{
					break;
				}
			}

			if (*color_table[cnt].name == 0)
			{
				for (cnt = 0 ; *color_table[cnt].name ; cnt++)
				{
					if (!strncasecmp(color_table[cnt].name, string, color_table[cnt].len))
					{
						break;
					}
				}

				if (*color_table[cnt].name == 0)
				{
					return FALSE;
				}
			}
			string += strlen(color_table[cnt].name);
		}
		else
		{
			return FALSE;
		}
	}
	return TRUE;
}

// get any color, don't sub.

int translate_color_names(struct session *ses, char *string, char *result)
{
	int cnt, skip;

	*result = 0;

	while (*string)
	{
		switch (*string)
		{
			case ' ':
			case ';':
			case ',':
				string++;
				continue;

			case '<':
				skip = is_color_code(string);

				if (skip == 0)
				{
					return FALSE;
				}
				result += sprintf(result, "%.*s", skip, string);

				string += skip;
				continue;

			case '\\':
				skip = find_escaped_color_code(string);

				if (skip == 0)
				{
					return FALSE;
				}
				result += sprintf(result, "%.*s", skip, string);

				string += skip;
				continue;

			case '\e':
				skip = find_color_code(string);

				if (skip == 0)
				{
					return FALSE;
				}
				result += sprintf(result, "%.*s", skip, string);

				string += skip;
				continue;
		}

		if (is_alpha(*string))
		{
			for (cnt = 0 ; *color_table[cnt].name ; cnt++)
			{
				if (!strncmp(color_table[cnt].name, string, color_table[cnt].len))
				{
					result += sprintf(result, "%s", color_table[cnt].code);

					break;
				}
			}

			if (*color_table[cnt].name == 0)
			{
				for (cnt = 0 ; *color_table[cnt].name ; cnt++)
				{
					if (!strncasecmp(color_table[cnt].name, string, color_table[cnt].len))
					{
						result += sprintf(result, "%s", color_table[cnt].code);

						break;
					}
				}

				if (*color_table[cnt].name == 0)
				{
					return FALSE;
				}
			}
			string += strlen(color_table[cnt].name);
		}
		else
		{
			return FALSE;
		}
	}
	return TRUE;
}

// get any color, sub

int get_color_names(struct session *ses, char *string, char *result)
{
	int cnt, skip;

	*result = 0;

	while (*string)
	{
		switch (*string)
		{
			case ' ':
			case ';':
			case ',':
				string++;
				continue;

			case '<':
				skip = is_color_code(string);

				if (skip == 0)
				{
					return FALSE;
				}
				string += sprintf(result, "%.*s", skip, string);

				result += substitute(ses, result, result, SUB_COL);

				continue;
			
			case '\\':
				skip = find_escaped_color_code(string);

				if (skip == 0)
				{
					string++;
					if (*string)
					{
						*result++ = *string++;
					}
				}
				string += sprintf(result, "%.*s", skip, string);

				result += substitute(ses, result, result, SUB_ESC);

				continue;

			case '\e':
				skip = find_color_code(string);

				if (skip == 0)
				{
					return FALSE;
				}
				result += sprintf(result, "%.*s", skip, string);

				string += skip;

				continue;
		}

		if (is_alpha(*string))
		{
			for (cnt = 0 ; *color_table[cnt].name ; cnt++)
			{
				if (!strncmp(color_table[cnt].name, string, color_table[cnt].len))
				{
					substitute(ses, color_table[cnt].code, result, SUB_COL);

					result += strlen(result);

					break;
				}
			}

			if (*color_table[cnt].name == 0)
			{
				for (cnt = 0 ; *color_table[cnt].name ; cnt++)
				{
					if (!strncasecmp(color_table[cnt].name, string, color_table[cnt].len))
					{
						substitute(ses, color_table[cnt].code, result, SUB_COL);

						result += strlen(result);

						break;
					}
				}

				if (*color_table[cnt].name == 0)
				{
					return FALSE;
				}
			}
			string += strlen(color_table[cnt].name);
		}
		else
		{
			return FALSE;
		}
	}
	*result = 0;

	return TRUE;
}
