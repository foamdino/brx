/* brx — regenerate a module dependency block from #include lines.
 *
 *   brx <src_dir> <html_file>
 *
 * Scans every .c/.h directly in <src_dir>, treats "name.c" + "name.h" as one
 * module, and records which other modules each one pulls in with
 * #include "other.h": via its header (h) or only via its .c (c). The result
 * is written as a JavaScript `const MODS = {...};` object between the lines
 *
 *   /\* BEGIN GENERATED: brx ... *\/
 *   /\* END GENERATED: brx *\/
 *
 * in <html_file>; everything outside the markers is left untouched. Output is
 * sorted and carries no timestamp, so the same tree always produces the same
 * bytes, and the file is only rewritten when the block actually changes.
 *
 * Standalone on purpose (libc + POSIX dirent only) so it can be copied into
 * other C projects alongside their own architecture page.
 *
 * Exit status: 0 on success (changed or unchanged), 1 on error. */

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

#define BRX_BEGIN "/* BEGIN GENERATED: brx"
#define BRX_END   "/* END GENERATED: brx */"

typedef struct
{
	char name[BRX_MAX_NAME];
	int has_h;
	int has_c;
	char h[BRX_MAX_DEPS][BRX_MAX_NAME]; /* included by name.h */
	size_t nh;
	char c[BRX_MAX_DEPS][BRX_MAX_NAME]; /* included only by name.c */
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
parse_include(const char *line, char *out, size_t out_len)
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
	if (len >= out_len || memchr(p, '/', len))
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

static void
emit_list(const char *key, char list[][BRX_MAX_NAME], size_t n, int *first)
{
	size_t i;

	if (n == 0)
		return;
	emit("%s%s: [", *first ? "" : ", ", key);
	for (i = 0; i < n; i++)
		emit("%s\"%s\"", i ? ", " : "", list[i]);
	emit("]");
	*first = 0;
}

/* JS object key: bare when it's a plain identifier, quoted otherwise */
static void
emit_key(const char *name)
{
	char key[BRX_MAX_NAME + 4];
	const char *p;
	int bare = !(name[0] >= '0' && name[0] <= '9');

	for (p = name; *p && bare; p++)
		bare = (*p == '_' || (*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z')
		        || (*p >= '0' && *p <= '9'));
	snprintf(key, sizeof(key), bare ? "%s:" : "\"%s\":", name);
	emit("\t%-22s", key);
}

static void
emit_block(void)
{
	size_t i;
	int first;

	emit(BRX_BEGIN " (brx.c). Do not edit: brx regenerates\n"
	     " * this block from the #include lines in the source dir.\n"
	     " * h = included via the module's header, c = included only by its .c,\n"
	     " * hdr = \"h\" for a header-only module, \"c\" for a .c-only one. */\n");
	emit("const MODS = {\n");
	for (i = 0; i < module_count; i++)
	{
		brx_module *m = &MODULES[i];
		first             = 1;
		emit_key(m->name);
		emit("{");
		if (m->has_h != m->has_c)
		{
			emit("hdr: \"%s\"", m->has_h ? "h" : "c");
			first = 0;
		}
		emit_list("h", m->h, m->nh, &first);
		emit_list("c", m->c, m->nc, &first);
		emit("},\n");
	}
	emit("};\n");
	emit(BRX_END);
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
	char *html;
	size_t html_len;
	char *begin;
	char *end;
	size_t i;
	FILE *f;

	if (argc != 3)
	{
		fprintf(stderr, "usage: brx <src_dir> <html_file>\n");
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

	html = read_file(argv[2], &html_len);
	if (!html)
	{
		fprintf(stderr, "brx: cannot read %s\n", argv[2]);
		return 1;
	}
	begin = strstr(html, BRX_BEGIN);
	end   = begin ? strstr(begin, BRX_END) : NULL;
	if (!begin || !end)
	{
		fprintf(stderr, "brx: %s has no " BRX_BEGIN " ... " BRX_END " block\n", argv[2]);
		free(html);
		return 1;
	}
	end += strlen(BRX_END);

	if ((size_t)(end - begin) == out_len && memcmp(begin, OUT, out_len) == 0)
	{
		printf("brx: %s unchanged\n", argv[2]);
		free(html);
		return 0;
	}

	snprintf(tmp_path, sizeof(tmp_path), "%s.tmp", argv[2]);
	f = fopen(tmp_path, "wb");
	if (!f)
	{
		fprintf(stderr, "brx: cannot write %s\n", tmp_path);
		free(html);
		return 1;
	}
	fwrite(html, 1, (size_t)(begin - html), f);
	fwrite(OUT, 1, out_len, f);
	fwrite(end, 1, html_len - (size_t)(end - html), f);
	if (fclose(f) != 0 || rename(tmp_path, argv[2]) != 0)
	{
		fprintf(stderr, "brx: cannot replace %s\n", argv[2]);
		remove(tmp_path);
		free(html);
		return 1;
	}
	printf("brx: updated %s (%zu modules)\n", argv[2], module_count);
	free(html);
	return 0;
}
