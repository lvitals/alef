/* Verify that frontend sources do not acquire machine-specific include edges. */
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <string.h>
#include <dirent.h>

/* The frontend: every source in this directory (scanned). */
static const char frontend_dir[] = "alef-cc/frontend";

static const char *data_model_free_files[] = {
	"alef-cc/frontend/decl.c",
	"alef-cc/frontend/tree.c",
	"alef-cc/frontend/type.c",
	"alef-cc/frontend/type2.c",
	"alef-cc/frontend/type3.c"
};

static const char *machine_state_names[] = {
	"Machptr", "Machint", "Machsint", "Machlint", "Machchar",
	"Machchan", "Machfloat", "Align_Machptr", "Align_Machint",
	"Align_Machlint", "Align_Machsint", "Align_Machchar",
	"Align_Machchan", "Align_Machfloat", "Align_data"
};

/* The frontend sees the data model (TargetInfo), never the code generation
 * Target: no Target types and no `->target`/`->caps` member reads.  No
 * architecture is named either, so adding one never touches the lexer,
 * the parser or the type system (`*`: any identifier with that prefix). */
static const char *frontend_target_names[] = {
	"Target", "TargetCapabilities", "TargetArch", "TargetPlatform",
	"Backend", "BackendInfo", "->target", "->caps", "->backend",
	"TargetArchId", "TARGET_ARCH_*", "IsaTarget", "target_load",
	"amd64_*", "riscv64_*", "i8080_*", "z80_*", "z180_*", "ez80_*",
	"r800_*", "z280_*", "zsel_*"
};

/* Target selection reaches alef-cc only as a resolved Target.  These
 * globals and the architecture-name data-model lookup were removed; member
 * accesses such as `t->caps.freestanding` are not globals. */
/* The IR is independent of the AST and of backends (ir.h). */
static const char *middle_names[] = {
	"Node", "Sym", "Backend", "IsaTarget"
};

/* AST -> IR lowering is the one middle component that reads the AST; it
 * still must not reach any backend. */
static const char *lowering_files[] = {
	"alef-cc/middle/lower.c",
	"alef-cc/middle/lower.h"
};

static const char *lowering_names[] = {
	"Backend", "BackendInfo", "IsaTarget", "->backend"
};

static const char *compiler_removed_names[] = {
	"targetarch", "freestanding", "target_info_resolve_arch",
	"nativebackend", "native_func", "native_global", "native_finish",
	"native_print",
	/* code generation options live in CompilationContext.codegen */
	"nativeobjmode", "piclevel", "pielevel", "staticlibc", "stackset",
	"stacktop", "defvisibility", "debuginfo",
	/* the transitional AST symbol bridge of the IR migration */
	"lower_symbol", "LowerSym", "symvisibility", "symctor"
};

/* Backends see the IR and the compilation context: no AST, no frontend
 * state, no lowering internals. */
static const char *backend_dirs[] = {
	"alef-cc/backend",
	"alef-cc/backend/amd64",
	"alef-cc/backend/riscv64",
	"alef-cc/backend/8080",
	"alef-cc/backend/z80",
	"alef-cc/backend/z180",
	"alef-cc/backend/ez80",
	"alef-cc/backend/r800",
	"alef-cc/backend/z280"
};

static const char *backend_names[] = {
	"Node", "Sym", "Tinfo", "Type", "String", "Thunk", "ParArm", "strdat",
	"curfunc", "lower_function", "lower_global_data"
};

/* Every compiler source, including backends; scanned by directory. */
static const char *compiler_dirs[] = {
	"alef-cc",
	"alef-cc/frontend",
	"alef-cc/middle",
	"alef-cc/backend",
	"alef-cc/backend/amd64",
	"alef-cc/backend/riscv64",
	"alef-cc/backend/8080",
	"alef-cc/backend/z80",
	"alef-cc/backend/z180",
	"alef-cc/backend/ez80",
	"alef-cc/backend/r800",
	"alef-cc/backend/z280"
};

typedef struct NameList NameList;
struct NameList {
	const char **names;
	size_t n;
	const char *message;
};

/* The header named by an #include line, or NULL. */
static const char *
included_header(const char *line)
{
	const char *p;

	p = line;
	while(*p == ' ' || *p == '\t')
		p++;
	if(*p++ != '#')
		return NULL;
	while(*p == ' ' || *p == '\t')
		p++;
	if(strncmp(p, "include", 7) != 0)
		return NULL;
	p += 7;
	if(*p != ' ' && *p != '\t')
		return NULL;
	while(*p == ' ' || *p == '\t')
		p++;
	if(*p != '<' && *p != '"')
		return NULL;
	return p;
}

typedef int (*IncludeRule)(const char *header);
static int frontend_include(const char *p);

/* Backend: none of the frontend's headers, nor the lowering's. */
static int
backend_include(const char *p)
{
	static const char *headers[] = {
		"parl.h", "globl.h", "tcom.h", "symtab.h", "cemit.h", "y.tab.h",
		"lower.h"
	};
	size_t i;

	for(i = 0; i < sizeof headers / sizeof headers[0]; i++)
		if(strstr(p, headers[i]) != NULL)
			return 1;
	return 0;
}

/* Frontend: no backend or machine-specific edges. */
static int
frontend_include(const char *p)
{
	return strstr(p, "native_iface.h") != NULL || strstr(p, "backend.h") != NULL ||
		strstr(p, "backend/") != NULL || strstr(p, "arch/") != NULL;
}

/* IR/middle: neither the AST and frontend state nor any backend. */
static int
middle_include(const char *p)
{
	static const char *headers[] = {
		"parl.h", "globl.h", "tcom.h", "symtab.h", "cemit.h", "y.tab.h"
	};
	size_t i;

	for(i = 0; i < sizeof headers / sizeof headers[0]; i++)
		if(strstr(p, headers[i]) != NULL)
			return 1;
	return frontend_include(p) || strstr(p, "isa/") != NULL ||
		strstr(p, "\"target.h\"") != NULL;
}

static int
forbidden_include(const char *line, IncludeRule rule)
{
	const char *p;

	p = included_header(line);
	return p != NULL && rule(p);
}

/* `member` is "->" when the identifier follows `->`, "." after `.`, else "". */
static int
listed_identifier(const NameList *list, const char *member, const char *name, size_t n)
{
	size_t i, m;
	const char *want;

	m = strlen(member);
	for(i = 0; i < list->n; i++) {
		want = list->names[i];
		if(strncmp(want, "->", 2) == 0) {
			if(strcmp(member, "->") != 0)
				continue;
			want += 2;
		} else if(m != 0)
			continue;
		if(want[0] != 0 && want[strlen(want) - 1] == '*') {
			if(strlen(want) - 1 <= n && strncmp(name, want, strlen(want) - 1) == 0)
				return 1;
		} else if(strlen(want) == n && strncmp(name, want, n) == 0)
			return 1;
	}
	return 0;
}

static int
check_identifiers(const char *path, const char *line, unsigned long lineno,
	int *in_comment, const NameList *list)
{
	const char *p, *start, *member;
	int quote, escape;

	p = line;
	quote = 0;
	escape = 0;
	while(*p != '\0') {
		if(*in_comment) {
			if(p[0] == '*' && p[1] == '/') {
				*in_comment = 0;
				p += 2;
			} else
				p++;
			continue;
		}
		if(quote != 0) {
			if(escape)
				escape = 0;
			else if(*p == '\\')
				escape = 1;
			else if(*p == quote)
				quote = 0;
			p++;
			continue;
		}
		if(p[0] == '/' && p[1] == '*') {
			*in_comment = 1;
			p += 2;
			continue;
		}
		if(p[0] == '/' && p[1] == '/')
			break;
		if(*p == '\'' || *p == '"') {
			quote = *p++;
			continue;
		}
		if(isalpha((unsigned char)*p) || *p == '_') {
			member = "";
			if(p - line >= 2 && p[-2] == '-' && p[-1] == '>')
				member = "->";
			else if(p > line && p[-1] == '.')
				member = ".";
			start = p++;
			while(isalnum((unsigned char)*p) || *p == '_')
				p++;
			if(listed_identifier(list, member, start, (size_t)(p - start))) {
				fprintf(stderr, "%s:%lu: %s: %s%.*s\n",
					path, lineno, list->message, member,
					(int)(p - start), start);
				return 1;
			}
			continue;
		}
		p++;
	}
	return 0;
}

static const NameList machine_state = {
	machine_state_names,
	sizeof machine_state_names / sizeof machine_state_names[0],
	"migrated frontend reads machine state"
};
static const NameList frontend_target = {
	frontend_target_names,
	sizeof frontend_target_names / sizeof frontend_target_names[0],
	"frontend reads the code generation target"
};
static const NameList middle = {
	middle_names,
	sizeof middle_names / sizeof middle_names[0],
	"IR depends on the AST or a backend"
};
static const NameList lowering = {
	lowering_names,
	sizeof lowering_names / sizeof lowering_names[0],
	"lowering depends on a backend"
};
static const NameList backend = {
	backend_names,
	sizeof backend_names / sizeof backend_names[0],
	"backend depends on the AST or frontend state"
};
static const NameList compiler_removed = {
	compiler_removed_names,
	sizeof compiler_removed_names / sizeof compiler_removed_names[0],
	"removed target global or lookup reintroduced"
};

static int
check_file(const char *root, const char *relative, IncludeRule rule,
	const NameList *list)
{
	char path[4096], line[8192];
	FILE *fp;
	unsigned long lineno;
	int bad, in_comment;

	if(snprintf(path, sizeof path, "%s/%s", root, relative) >= (int)sizeof path) {
		fprintf(stderr, "architecture check: path too long: %s/%s\n", root, relative);
		return 1;
	}
	fp = fopen(path, "r");
	if(fp == NULL) {
		fprintf(stderr, "architecture check: cannot open %s\n", path);
		return 1;
	}
	bad = 0;
	in_comment = 0;
	lineno = 0;
	while(fgets(line, sizeof line, fp) != NULL) {
		lineno++;
		if(rule != NULL && forbidden_include(line, rule)) {
			fprintf(stderr, "%s:%lu: forbidden %s dependency: %s",
				path, lineno, rule == middle_include ? "IR" :
				rule == backend_include ? "backend" : "frontend", line);
			bad = 1;
		}
		if(list != NULL)
			bad |= check_identifiers(path, line, lineno, &in_comment, list);
	}
	if(ferror(fp)) {
		fprintf(stderr, "architecture check: error reading %s\n", path);
		bad = 1;
	}
	fclose(fp);
	return bad;
}

static int
source_file(const char *name)
{
	size_t n;

	n = strlen(name);
	return n > 2 && name[n - 2] == '.' &&
		(name[n - 1] == 'c' || name[n - 1] == 'h' || name[n - 1] == 'y');
}

static int
is_lowering(const char *relative)
{
	size_t i;

	for(i = 0; i < sizeof lowering_files / sizeof lowering_files[0]; i++)
		if(strcmp(relative, lowering_files[i]) == 0)
			return 1;
	return 0;
}

static int
check_dir(const char *root, const char *relative, IncludeRule rule,
	const NameList *list)
{
	char path[4096], file[4096];
	DIR *dir;
	struct dirent *e;
	int bad, nfiles;

	if(snprintf(path, sizeof path, "%s/%s", root, relative) >= (int)sizeof path) {
		fprintf(stderr, "architecture check: path too long: %s/%s\n", root, relative);
		return 1;
	}
	dir = opendir(path);
	if(dir == NULL) {
		fprintf(stderr, "architecture check: cannot open %s\n", path);
		return 1;
	}
	bad = 0;
	nfiles = 0;
	while((e = readdir(dir)) != NULL) {
		if(!source_file(e->d_name))
			continue;
		if(snprintf(file, sizeof file, "%s/%s", relative, e->d_name) >= (int)sizeof file) {
			fprintf(stderr, "architecture check: path too long: %s/%s\n", relative, e->d_name);
			bad = 1;
			continue;
		}
		if(rule == middle_include && is_lowering(file))
			continue;	/* checked by its own rule in main() */
		bad |= check_file(root, file, rule, list);
		nfiles++;
	}
	closedir(dir);
	if(nfiles == 0) {
		fprintf(stderr, "architecture check: no sources in %s\n", path);
		bad = 1;
	}
	return bad;
}

int
main(int argc, char **argv)
{
	const char *root;
	size_t i;
	int bad;

	if(argc != 2) {
		fprintf(stderr, "usage: %s <source-root>\n", argv[0]);
		return 2;
	}
	root = argv[1];
	bad = 0;
	bad |= check_dir(root, frontend_dir, frontend_include, &frontend_target);
	for(i = 0; i < sizeof data_model_free_files / sizeof data_model_free_files[0]; i++)
		bad |= check_file(root, data_model_free_files[i], NULL, &machine_state);
	for(i = 0; i < sizeof compiler_dirs / sizeof compiler_dirs[0]; i++)
		bad |= check_dir(root, compiler_dirs[i], NULL, &compiler_removed);
	bad |= check_dir(root, "alef-cc/middle", middle_include, &middle);
	for(i = 0; i < sizeof backend_dirs / sizeof backend_dirs[0]; i++)
		bad |= check_dir(root, backend_dirs[i], backend_include, &backend);
	for(i = 0; i < sizeof lowering_files / sizeof lowering_files[0]; i++)
		bad |= check_file(root, lowering_files[i], frontend_include, &lowering);
	if(bad) {
		fprintf(stderr, "compiler architecture dependency check failed\n");
		return 1;
	}
	puts("compiler architecture dependency check passed");
	return 0;
}
