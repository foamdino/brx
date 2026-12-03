/* SPDX-License-Identifier: 0BSD */
/* brx — make an architecture report for a C project from its #include lines.
 *
 *   brx <src_dir> <template.html> <config.js> <report.html>
 *
 * Scans every .c/.h directly in <src_dir>, treats "name.c" + "name.h" as one
 * module, and records which other modules each one pulls in with
 * #include "other.h": from its header (h) and/or from its .c (c). The report
 * is a copy of <template.html> with two regions filled in:
 *
 *   /\* BEGIN GENERATED: brx ... *\/ ... /\* END GENERATED: brx *\/
 *       the data, as a JavaScript `const BRX = {...};` object (format 1,
 *       see DESIGN.md);
 *   /\* BEGIN CONFIG: brx ... *\/ ... /\* END CONFIG: brx *\/
 *       <config.js>, copied as it is.
 *
 * The template is only read. Output is sorted and carries no timestamp or
 * path, so the same tree, template and config always produce the same bytes;
 * <report.html> is only rewritten when those bytes change.
 *
 * Standalone on purpose (libc + POSIX dirent and realpath only).
 *
 * Exit status: 0 on success (written or unchanged), 1 on error. */

#define _XOPEN_SOURCE 700 /* realpath */

#include <dirent.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BRX_MAX_MODULES 256
#define BRX_MAX_FILES   (BRX_MAX_MODULES * 2)
#define BRX_MAX_DEPS    64
#define BRX_MAX_NAME    128
#define BRX_MAX_PATH    1024
#define BRX_MAX_OUT     (1 << 20)

#define BRX_TOOL      "brx.c"
#define BRX_BEGIN     "/* BEGIN GENERATED: brx"
#define BRX_END       "/* END GENERATED: brx */"
#define BRX_CFG_BEGIN "/* BEGIN CONFIG: brx"
#define BRX_CFG_END   "/* END CONFIG: brx */"

typedef struct
{
	char name[BRX_MAX_NAME];
	int has_h;
	int has_c;
	char h[BRX_MAX_DEPS][BRX_MAX_NAME]; /* included by name.h */
	size_t nh;
	char c[BRX_MAX_DEPS][BRX_MAX_NAME]; /* included by name.c */
	size_t nc;
} brx_module;

static brx_module MODULES[BRX_MAX_MODULES];
static size_t module_count;

static char OUT[BRX_MAX_OUT];
static size_t out_len;

static int
cmp_str(const void *a, const void *b)
{
	return strcmp((const char *)a, (const char *)b);
}

static int
cmp_module(const void *a, const void *b)
{
	return strcmp(((const brx_module *)a)->name, ((const brx_module *)b)->name);
}

static brx_module *
find_module(const char *name)
{
	size_t i;

	for (i = 0; i < module_count; i++)
		if (strcmp(MODULES[i].name, name) == 0)
			return &MODULES[i];
	return NULL;
}

static brx_module *
add_module(const char *name)
{
	brx_module *m = find_module(name);

	if (m)
		return m;
	if (module_count == BRX_MAX_MODULES)
	{
		fprintf(stderr, "brx: more than %d modules\n", BRX_MAX_MODULES);
		exit(1);
	}
	m = &MODULES[module_count++];
	snprintf(m->name, sizeof(m->name), "%s", name);
	return m;
}

/* Appends dep to list unless it is already there */
static void
add_dep(char list[][BRX_MAX_NAME], size_t *n, const char *dep, const char *owner)
{
	size_t i;

	for (i = 0; i < *n; i++)
		if (strcmp(list[i], dep) == 0)
			return;
	if (*n == BRX_MAX_DEPS)
	{
		fprintf(stderr, "brx: %s has more than %d includes\n", owner, BRX_MAX_DEPS);
		exit(1);
	}
	snprintf(list[(*n)++], BRX_MAX_NAME, "%s", dep);
}

/* Drops deps that aren't modules in src_dir (system or vendored headers that
 * were included with quotes), then sorts what is left. */
static void
keep_known_deps(char list[][BRX_MAX_NAME], size_t *n)
{
	size_t i;
	size_t kept = 0;

	for (i = 0; i < *n; i++)
		if (find_module(list[i]))
			memmove(list[kept++], list[i], BRX_MAX_NAME);
	*n = kept;
	qsort(list, *n, BRX_MAX_NAME, cmp_str);
}

/* If `line` is `#include "x.h"` (any spacing), copies "x" into out */
static int
parse_include(const char *line, char *out, size_t cap)
{
	const char *p = line;
	const char *end;
	size_t len;

	while (*p == ' ' || *p == '\t')
		p++;
	if (*p++ != '#')
		return 0;
	while (*p == ' ' || *p == '\t')
		p++;
	if (strncmp(p, "include", 7) != 0)
		return 0;
	p += 7;
	while (*p == ' ' || *p == '\t')
		p++;
	if (*p++ != '"')
		return 0;
	end = strchr(p, '"');
	if (!end || end - p < 3 || strncmp(end - 2, ".h", 2) != 0)
		return 0;
	len = (size_t)(end - p) - 2;
	if (len >= cap || memchr(p, '/', len))
		return 0;
	memcpy(out, p, len);
	out[len] = '\0';
	return 1;
}

static void
scan_file(const char *dir, const char *file, brx_module *m, int is_header)
{
	char path[BRX_MAX_PATH];
	char line[4096];
	char dep[BRX_MAX_NAME];
	FILE *f;

	snprintf(path, sizeof(path), "%s/%s", dir, file);
	f = fopen(path, "r");
	if (!f)
	{
		fprintf(stderr, "brx: cannot read %s\n", path);
		exit(1);
	}
	while (fgets(line, sizeof(line), f))
	{
		if (!parse_include(line, dep, sizeof(dep)) || strcmp(dep, m->name) == 0)
			continue;
		if (is_header)
			add_dep(m->h, &m->nh, dep, m->name);
		else
			add_dep(m->c, &m->nc, dep, m->name);
	}
	fclose(f);
}

static void
emit(const char *fmt, ...)
{
	va_list ap;
	int n;

	va_start(ap, fmt);
	n = vsnprintf(OUT + out_len, sizeof(OUT) - out_len, fmt, ap);
	va_end(ap);
	if (n < 0 || (size_t)n >= sizeof(OUT) - out_len)
	{
		fprintf(stderr, "brx: output block larger than %d bytes\n", BRX_MAX_OUT);
		exit(1);
	}
	out_len += (size_t)n;
}

/* JS string literal */
static void
emit_str(const char *s)
{
	emit("\"");
	for (; *s; s++)
		emit((*s == '"' || *s == '\\') ? "\\%c" : "%c", *s);
	emit("\"");
}

static void
emit_list(const char *key, char list[][BRX_MAX_NAME], size_t n, int *first)
{
	size_t i;

	if (n == 0)
		return;
	emit("%s%s: [", *first ? "" : ", ", key);
	for (i = 0; i < n; i++)
	{
		emit(i ? ", " : "");
		emit_str(list[i]);
	}
	emit("]");
	*first = 0;
}

static void
emit_block(void)
{
	size_t i;
	int first;

	emit(BRX_BEGIN " (" BRX_TOOL "). Generated: run brx again rather than editing. */\n");
	emit("const BRX = {\n");
	emit("\tformat: 1, tool: \"" BRX_TOOL "\", lang: \"c\", unit: \"module\", root: \"\", sep: \"/\",\n");
	emit("\tkinds: {h: \"included by the module's header\", c: \"included by the module's .c\"},\n");
	emit("\tfacts: {\n");
	emit("\t\thdr: {default: \"\", doc: \"files\", labels: {\"\": \".h + .c\", h: \".h only\", c: \".c only\"}, root: [\"c\"]},\n");
	emit("\t},\n");
	emit("\tnodes: {\n");
	for (i = 0; i < module_count; i++)
	{
		brx_module *m = &MODULES[i];
		emit("\t\t");
		emit_str(m->name);
		emit(": {");
		first = 1;
		if (m->nh || m->nc)
		{
			emit("e: {");
			emit_list("h", m->h, m->nh, &first);
			emit_list("c", m->c, m->nc, &first);
			emit("}");
		}
		if (m->has_h != m->has_c)
			emit("%sf: {hdr: \"%s\"}", first ? "" : ", ", m->has_h ? "h" : "c");
		emit("},\n");
	}
	emit("\t},\n};\n");
	emit(BRX_END);
}

/* Finds the one region of html that starts at `open` and ends after `close`;
 * returns 1 with a message unless each marker appears exactly once, in order */
static int
find_region(const char *path, char *html, const char *open, const char *close, char **begin, char **end)
{
	*begin = strstr(html, open);
	*end   = strstr(html, close);
	if (!*begin || !*end || *end < *begin || strstr(*begin + 1, open) || strstr(*end + 1, close))
	{
		fprintf(stderr, "brx: %s needs exactly one %s ... %s region\n", path, open, close);
		return 1;
	}
	*end += strlen(close);
	return 0;
}

/* 1 if s contains "</script" in any case: it would end the report's <script> early */
static int
has_script_close(const char *s)
{
	const char *tag = "</script";
	size_t i;

	for (; *s; s++)
	{
		for (i = 0; tag[i] && s[i] && (s[i] | 0x20) == (tag[i] | 0x20); i++)
			;
		if (!tag[i])
			return 1;
	}
	return 0;
}

/* 1 if a and b name the same existing file */
static int
same_file(const char *a, const char *b)
{
	char ra[BRX_MAX_PATH];
	char rb[BRX_MAX_PATH];

	return realpath(a, ra) && realpath(b, rb) && strcmp(ra, rb) == 0;
}

static char *
read_file(const char *path, size_t *len)
{
	FILE *f = fopen(path, "rb");
	char *buf;
	long size;

	if (!f)
		return NULL;
	fseek(f, 0, SEEK_END);
	size = ftell(f);
	rewind(f);
	buf = malloc((size_t)size + 1);
	if (!buf || fread(buf, 1, (size_t)size, f) != (size_t)size)
	{
		free(buf);
		fclose(f);
		return NULL;
	}
	buf[size] = '\0';
	fclose(f);
	*len = (size_t)size;
	return buf;
}

int
main(int argc, char **argv)
{
	char files[BRX_MAX_FILES][BRX_MAX_NAME];
	size_t file_count = 0;
	char base[BRX_MAX_NAME];
	char tmp_path[BRX_MAX_PATH];
	struct dirent *de;
	DIR *d;
	const char *template_path;
	const char *config_path;
	const char *report_path;
	char *html;
	char *config;
	char *old;
	char *page;
	size_t html_len;
	size_t config_len;
	size_t old_len;
	size_t page_len;
	char *begin;
	char *end;
	char *cbegin;
	char *cend;
	size_t i;
	FILE *f;

	if (argc != 5)
	{
		fprintf(stderr, "usage: brx <src_dir> <template.html> <config.js> <report.html>\n");
		return 1;
	}
	template_path = argv[2];
	config_path   = argv[3];
	report_path   = argv[4];
	if (same_file(report_path, template_path) || same_file(report_path, config_path))
	{
		fprintf(stderr, "brx: %s is the template or the config; the report needs its own file\n", report_path);
		return 1;
	}

	d = opendir(argv[1]);
	if (!d)
	{
		fprintf(stderr, "brx: cannot open %s\n", argv[1]);
		return 1;
	}
	while ((de = readdir(d)) != NULL)
	{
		size_t n = strlen(de->d_name);
		if (n < 3 || de->d_name[n - 2] != '.'
		    || (de->d_name[n - 1] != 'c' && de->d_name[n - 1] != 'h'))
			continue;
		if (n >= BRX_MAX_NAME)
		{
			fprintf(stderr, "brx: %s: name longer than %d characters\n", de->d_name, BRX_MAX_NAME - 1);
			return 1;
		}
		if (file_count == BRX_MAX_FILES)
		{
			fprintf(stderr, "brx: more than %d source files\n", BRX_MAX_FILES);
			return 1;
		}
		snprintf(files[file_count++], BRX_MAX_NAME, "%s", de->d_name);
	}
	closedir(d);
	qsort(files, file_count, BRX_MAX_NAME, cmp_str);

	/* modules first, so includes can be checked against the full set */
	for (i = 0; i < file_count; i++)
	{
		size_t n = strlen(files[i]);
		brx_module *m;
		snprintf(base, sizeof(base), "%.*s", (int)(n - 2), files[i]);
		m = add_module(base);
		if (files[i][n - 1] == 'h')
			m->has_h = 1;
		else
			m->has_c = 1;
	}
	for (i = 0; i < file_count; i++)
	{
		size_t n = strlen(files[i]);
		snprintf(base, sizeof(base), "%.*s", (int)(n - 2), files[i]);
		scan_file(argv[1], files[i], find_module(base), files[i][n - 1] == 'h');
	}
	for (i = 0; i < module_count; i++)
	{
		keep_known_deps(MODULES[i].h, &MODULES[i].nh);
		keep_known_deps(MODULES[i].c, &MODULES[i].nc);
	}
	qsort(MODULES, module_count, sizeof(MODULES[0]), cmp_module);
	emit_block();

	html   = read_file(template_path, &html_len);
	config = read_file(config_path, &config_len);
	if (!html || !config)
	{
		fprintf(stderr, "brx: cannot read %s\n", html ? config_path : template_path);
		return 1;
	}
	if (has_script_close(config))
	{
		fprintf(stderr, "brx: %s contains \"</script\", which would end the report's script early\n", config_path);
		return 1;
	}
	if (find_region(template_path, html, BRX_BEGIN, BRX_END, &begin, &end)
	    || find_region(template_path, html, BRX_CFG_BEGIN, BRX_CFG_END, &cbegin, &cend))
		return 1;
	if (cbegin < end)
	{
		fprintf(stderr, "brx: %s: the config region must come after the data region\n", template_path);
		return 1;
	}

	/* template up to the data, the data, template up to the config, the config, the rest */
	page_len = (size_t)(begin - html) + out_len + (size_t)(cbegin - end)
	         + strlen(BRX_CFG_BEGIN " (" BRX_TOOL "). Copied from the project's config file. */\n")
	         + config_len + 1 + strlen(BRX_CFG_END) + (html_len - (size_t)(cend - html));
	page = malloc(page_len);
	if (!page)
	{
		fprintf(stderr, "brx: out of memory\n");
		return 1;
	}
	page_len = 0;
#define PUT(p, n) (memcpy(page + page_len, (p), (n)), page_len += (n))
	PUT(html, (size_t)(begin - html));
	PUT(OUT, out_len);
	PUT(end, (size_t)(cbegin - end));
	PUT(BRX_CFG_BEGIN " (" BRX_TOOL "). Copied from the project's config file. */\n",
	    strlen(BRX_CFG_BEGIN " (" BRX_TOOL "). Copied from the project's config file. */\n"));
	PUT(config, config_len);
	if (config_len == 0 || config[config_len - 1] != '\n')
		PUT("\n", 1);
	PUT(BRX_CFG_END, strlen(BRX_CFG_END));
	PUT(cend, html_len - (size_t)(cend - html));
#undef PUT

	old = read_file(report_path, &old_len);
	if (old && old_len == page_len && memcmp(old, page, page_len) == 0)
	{
		printf("brx: %s unchanged\n", report_path);
		return 0;
	}

	snprintf(tmp_path, sizeof(tmp_path), "%s.tmp", report_path);
	f = fopen(tmp_path, "wb");
	if (!f)
	{
		fprintf(stderr, "brx: cannot write %s\n", tmp_path);
		return 1;
	}
	fwrite(page, 1, page_len, f);
	if (fclose(f) != 0 || rename(tmp_path, report_path) != 0)
	{
		fprintf(stderr, "brx: cannot write %s\n", report_path);
		remove(tmp_path);
		return 1;
	}
	printf("brx: wrote %s (%zu modules)\n", report_path, module_count);
	return 0;
}
