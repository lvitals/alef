/*
 * See dwarf.h. Byte layout written by hand (put8/putuleb128/etc, same
 * style as elf64.c/obj6.c's own put16/put32/put64) - DWARF, like ELF,
 * is a stable documented format, not a compiler/linker service, so
 * encoding it directly needs no external dependency either.
 *
 * DWARF version 4, 32-bit format (4-byte section-relative offsets -
 * plenty for anything this toolchain links; 64-bit DWARF exists for
 * multi-gigabyte debug sections, not a concern here). One shared
 * .debug_abbrev table (two abbreviations: compile_unit, subprogram)
 * used by every CU, at .debug_abbrev offset 0 - real DWARF allows
 * this, and it's simpler than a distinct table per CU when every CU
 * here has the identical shape.
 */
#include <stdlib.h>
#include <string.h>

#include "dwarf.h"

/* ---- growable byte buffer ---- */

typedef struct {
	unsigned char	*data;
	long		len;
	long		cap;
} DBuf;

static int
dbuf_ensure(DBuf *b, long extra)
{
	long need = b->len + extra;
	unsigned char *p;

	if(need <= b->cap)
		return 0;
	if(b->cap == 0)
		b->cap = 256;
	while(b->cap < need)
		b->cap *= 2;
	p = realloc(b->data, (size_t)b->cap);
	if(!p)
		return -1;
	b->data = p;
	return 0;
}

static int
dbuf_u8(DBuf *b, unsigned v)
{
	if(dbuf_ensure(b, 1) != 0)
		return -1;
	b->data[b->len++] = (unsigned char)v;
	return 0;
}

static int
dbuf_bytes(DBuf *b, const void *p, long n)
{
	if(dbuf_ensure(b, n) != 0)
		return -1;
	memcpy(b->data + b->len, p, (size_t)n);
	b->len += n;
	return 0;
}

static int
dbuf_u16(DBuf *b, unsigned v)
{
	unsigned char t[2];
	t[0] = (unsigned char)v; t[1] = (unsigned char)(v >> 8);
	return dbuf_bytes(b, t, 2);
}

static int
dbuf_u32(DBuf *b, unsigned long v)
{
	unsigned char t[4];
	t[0] = (unsigned char)v; t[1] = (unsigned char)(v >> 8);
	t[2] = (unsigned char)(v >> 16); t[3] = (unsigned char)(v >> 24);
	return dbuf_bytes(b, t, 4);
}

static int
dbuf_u64(DBuf *b, unsigned long v)
{
	int i;
	unsigned char t[8];
	for(i = 0; i < 8; i++)
		t[i] = (unsigned char)(v >> (8*i));
	return dbuf_bytes(b, t, 8);
}

/* the size of an address: 8 (ELF64), 4 (ELF32: the Z80 family) */
static int addrsize = 8;

static int
dbuf_addr(DBuf *b, unsigned long v)
{
	return addrsize == 4 ? dbuf_u32(b, v & 0xffffffffUL) : dbuf_u64(b, v);
}

static int
dbuf_uleb128(DBuf *b, unsigned long v)
{
	/* `bv`, not `byte`: alefc's own lexer (lex.c) accepts "byte" as a
	 * keyword synonym for `char` (an Alef-ism carried into this C99
	 * front end), so a plain C local named `byte` fails to self-host
	 * (Makefile.alef) even though every other C99 toolchain accepts it
	 * fine. */
	unsigned char bv;
	do{
		bv = (unsigned char)(v & 0x7f);
		v >>= 7;
		if(v != 0)
			bv |= 0x80;
		if(dbuf_u8(b, bv) != 0)
			return -1;
	}while(v != 0);
	return 0;
}

static int
dbuf_sleb128(DBuf *b, long v)
{
	int more = 1;
	unsigned char bv;
	int neg = v < 0;

	while(more){
		bv = (unsigned char)(v & 0x7f);
		v >>= 7; /* arithmetic shift - sign-extends, matches DWARF's own spec algorithm */
		if((v == 0 && !(bv & 0x40)) || (v == -1 && (bv & 0x40) && neg))
			more = 0;
		else
			bv |= 0x80;
		if(dbuf_u8(b, bv) != 0)
			return -1;
	}
	return 0;
}

static int
dbuf_cstr(DBuf *b, const char *s)
{
	return dbuf_bytes(b, s, (long)strlen(s) + 1);
}

/* ---- .debug_str: sequential, no dedup (v1 - simplicity over size) ---- */

static long
strtab_add(DBuf *str, const char *s)
{
	long off = str->len;
	if(dbuf_cstr(str, s) != 0)
		return -1;
	return off;
}

/* ---- .debug_abbrev: one fixed shared table ---- */

enum {
	AbbrevCU = 1,
	AbbrevFunc = 2,

	DW_TAG_compile_unit = 0x11,
	DW_TAG_subprogram   = 0x2e,

	DW_AT_name       = 0x03,
	DW_AT_stmt_list  = 0x10,
	DW_AT_low_pc     = 0x11,
	DW_AT_high_pc    = 0x12,
	DW_AT_language   = 0x13,
	DW_AT_comp_dir   = 0x1b,
	DW_AT_producer   = 0x25,

	DW_FORM_addr       = 0x01,
	DW_FORM_data1      = 0x0b,
	DW_FORM_data4      = 0x06,
	DW_FORM_strp       = 0x0e,
	DW_FORM_sec_offset = 0x17,

	DW_LANG_C99 = 0x0c,
};

static int
buildabbrev(DBuf *out)
{
	/* Abbrev 1: DW_TAG_compile_unit, has children */
	if(dbuf_uleb128(out, AbbrevCU) != 0) return -1;
	dbuf_uleb128(out, DW_TAG_compile_unit);
	dbuf_u8(out, 1); /* has children */
	dbuf_uleb128(out, DW_AT_producer);   dbuf_uleb128(out, DW_FORM_strp);
	dbuf_uleb128(out, DW_AT_language);   dbuf_uleb128(out, DW_FORM_data1);
	dbuf_uleb128(out, DW_AT_name);       dbuf_uleb128(out, DW_FORM_strp);
	dbuf_uleb128(out, DW_AT_comp_dir);   dbuf_uleb128(out, DW_FORM_strp);
	dbuf_uleb128(out, DW_AT_low_pc);     dbuf_uleb128(out, DW_FORM_addr);
	dbuf_uleb128(out, DW_AT_high_pc);    dbuf_uleb128(out, DW_FORM_addr);
	dbuf_uleb128(out, DW_AT_stmt_list);  dbuf_uleb128(out, DW_FORM_sec_offset);
	dbuf_uleb128(out, 0); dbuf_uleb128(out, 0); /* end of attr list */

	/* Abbrev 2: DW_TAG_subprogram, no children */
	dbuf_uleb128(out, AbbrevFunc);
	dbuf_uleb128(out, DW_TAG_subprogram);
	dbuf_u8(out, 0); /* no children */
	dbuf_uleb128(out, DW_AT_name);    dbuf_uleb128(out, DW_FORM_strp);
	dbuf_uleb128(out, DW_AT_low_pc);  dbuf_uleb128(out, DW_FORM_addr);
	dbuf_uleb128(out, DW_AT_high_pc); dbuf_uleb128(out, DW_FORM_addr);
	dbuf_uleb128(out, 0); dbuf_uleb128(out, 0);

	return dbuf_uleb128(out, 0); /* end of abbrev table */
}

/* ---- .debug_line: one line-number program per CU ---- */

static int
buildlineprogram(DBuf *out, const DwarfCU *cu, long *startoff)
{
	DBuf header = {0};
	DBuf prog = {0};
	long unitlen, headerlen;
	long curline;
	int i, j;
	unsigned char stdlens[12] = {0,1,1,1,1,0,0,0,1,0,0,1};

	*startoff = out->len;

	/* header, everything from minimum_instruction_length through the
	 * file_names table - header_length is this part's own byte count */
	dbuf_u8(&header, 1);  /* minimum_instruction_length */
	dbuf_u8(&header, 1);  /* maximum_operations_per_instruction */
	dbuf_u8(&header, 1);  /* default_is_stmt */
	dbuf_u8(&header, (unsigned)(-5)); /* line_base, signed */
	dbuf_u8(&header, 14); /* line_range */
	dbuf_u8(&header, 13); /* opcode_base */
	for(i = 0; i < 12; i++)
		dbuf_u8(&header, stdlens[i]);
	dbuf_u8(&header, 0); /* include_directories: none, just the terminator */
	dbuf_cstr(&header, cu->filename); /* file_names[0] */
	dbuf_uleb128(&header, 0); /* dir_index: 0 = comp_dir */
	dbuf_uleb128(&header, 0); /* mtime: unknown */
	dbuf_uleb128(&header, 0); /* length: unknown */
	dbuf_u8(&header, 0); /* file_names terminator */

	/* one sequence per function with lines, ended at its own end: a
	 * function without (code of another file, assembly) has none,
	 * instead of the last line of the one before it */
	for(i = 0; i < cu->nfuncs; i++){
		const DwarfFunc *f = &cu->funcs[i];

		if(f->nlines == 0)
			continue;
		curline = 1; /* DWARF's own line-register default, each sequence */
		for(j = 0; j < f->nlines; j++){
			long delta = f->lines[j].line - curline;

			dbuf_u8(&prog, 0x00); /* extended opcode: DW_LNE_set_address */
			dbuf_uleb128(&prog, 1 + addrsize); /* length: the sub-opcode and the address */
			dbuf_u8(&prog, 0x02);
			dbuf_addr(&prog, f->lines[j].pc);

			dbuf_u8(&prog, 0x03); /* DW_LNS_advance_line */
			dbuf_sleb128(&prog, delta);
			curline = f->lines[j].line;

			dbuf_u8(&prog, 0x01); /* DW_LNS_copy */
		}
		/* close the sequence at the function's end */
		dbuf_u8(&prog, 0x00);
		dbuf_uleb128(&prog, 1 + addrsize);
		dbuf_u8(&prog, 0x02);
		dbuf_addr(&prog, f->highpc);
		dbuf_u8(&prog, 0x00); /* DW_LNE_end_sequence */
		dbuf_uleb128(&prog, 1);
		dbuf_u8(&prog, 0x01);
	}

	headerlen = header.len;
	unitlen = 2 /*version*/ + 4 /*header_length field itself*/ + headerlen + prog.len;

	dbuf_u32(out, (unsigned long)unitlen);
	dbuf_u16(out, 4); /* version */
	dbuf_u32(out, (unsigned long)headerlen);
	dbuf_bytes(out, header.data, header.len);
	dbuf_bytes(out, prog.data, prog.len);

	free(header.data);
	free(prog.data);
	return 0;
}

/* ---- .debug_info: one compile_unit DIE (+ subprogram children) per CU ---- */

static int
buildinfo(DBuf *info, DBuf *str, const DwarfCU *cu, long stmtlistoff)
{
	DBuf body = {0};
	long producerstr, namestr, compdirstr;
	unsigned long lowpc, highpc;
	int i;

	producerstr = strtab_add(str, "alefc native backend");
	namestr = strtab_add(str, cu->filename);
	compdirstr = strtab_add(str, cu->compdir);

	lowpc = cu->nfuncs > 0 ? cu->funcs[0].lowpc : 0;
	highpc = cu->nfuncs > 0 ? cu->funcs[cu->nfuncs-1].highpc : 0;
	for(i = 0; i < cu->nfuncs; i++){
		if(cu->funcs[i].lowpc < lowpc)
			lowpc = cu->funcs[i].lowpc;
		if(cu->funcs[i].highpc > highpc)
			highpc = cu->funcs[i].highpc;
	}

	dbuf_uleb128(&body, AbbrevCU);
	dbuf_u32(&body, (unsigned long)producerstr);
	dbuf_u8(&body, DW_LANG_C99);
	dbuf_u32(&body, (unsigned long)namestr);
	dbuf_u32(&body, (unsigned long)compdirstr);
	dbuf_addr(&body, lowpc);
	dbuf_addr(&body, highpc);
	dbuf_u32(&body, (unsigned long)stmtlistoff);

	for(i = 0; i < cu->nfuncs; i++){
		long fnamestr = strtab_add(str, cu->funcs[i].name);
		dbuf_uleb128(&body, AbbrevFunc);
		dbuf_u32(&body, (unsigned long)fnamestr);
		dbuf_addr(&body, cu->funcs[i].lowpc);
		dbuf_addr(&body, cu->funcs[i].highpc);
	}
	dbuf_uleb128(&body, 0); /* end of compile_unit's children */

	{
		long unitlen = 2 /*version*/ + 4 /*abbrev_offset*/ + 1 /*address_size*/ + body.len;
		dbuf_u32(info, (unsigned long)unitlen);
		dbuf_u16(info, 4); /* version */
		dbuf_u32(info, 0); /* debug_abbrev_offset: the one shared table, at offset 0 */
		dbuf_u8(info, addrsize);  /* address_size */
		dbuf_bytes(info, body.data, body.len);
	}
	free(body.data);
	return 0;
}

int
dwarf_build(const DwarfCU *cus, int ncu, int asize,
	unsigned char **infoout, long *infosz,
	unsigned char **abbrevout, long *abbrevsz,
	unsigned char **lineout, long *linesz,
	unsigned char **strout, long *strsz)
{
	DBuf info = {0}, abbrev = {0}, line = {0}, str = {0};
	int i;

	addrsize = asize;

	if(strtab_add(&str, "") < 0) /* offset 0: the conventional empty string */
		goto fail;
	if(buildabbrev(&abbrev) != 0)
		goto fail;

	for(i = 0; i < ncu; i++){
		long stmtlistoff;
		if(buildlineprogram(&line, &cus[i], &stmtlistoff) != 0)
			goto fail;
		if(buildinfo(&info, &str, &cus[i], stmtlistoff) != 0)
			goto fail;
	}

	*infoout = info.data; *infosz = info.len;
	*abbrevout = abbrev.data; *abbrevsz = abbrev.len;
	*lineout = line.data; *linesz = line.len;
	*strout = str.data; *strsz = str.len;
	return 0;

fail:
	free(info.data); free(abbrev.data); free(line.data); free(str.data);
	return -1;
}

void
dwarf_free(unsigned char *info, unsigned char *abbrev, unsigned char *line, unsigned char *str)
{
	free(info); free(abbrev); free(line); free(str);
}
