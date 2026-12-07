/*
 * See elf32.h. The file: the ELF header, the sections' contents, the
 * symbol and string tables, then the section headers.
 */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>

#include "elf32.h"

enum
{
	Ehdrsize	= 52,
	Shdrsize	= 40,
	Symsize		= 16,

	EtExec		= 2,
	ShtProgbits	= 1,
	ShtSymtab	= 2,
	ShtStrtab	= 3,
	ShfAlloc	= 0x2,
	ShfExec		= 0x4,
	ShnAbs		= 0xfff1,
	StbLocal	= 0,
	StbGlobal	= 1,
	SttObject	= 1,
	SttFunc		= 2
};

typedef struct
{
	unsigned char	*p;
	long		len, cap;
} Buf;

static int
grow(Buf *b, long n)
{
	unsigned char *p;
	long cap;

	if(b->len + n <= b->cap)
		return 0;
	cap = b->cap ? b->cap * 2 : 4096;
	while(cap < b->len + n)
		cap *= 2;
	p = realloc(b->p, (size_t)cap);
	if(p == NULL)
		return -1;
	b->p = p;
	b->cap = cap;
	return 0;
}

static int
put(Buf *b, const void *data, long n)
{
	if(grow(b, n) != 0)
		return -1;
	if(n > 0)
		memcpy(b->p + b->len, data, (size_t)n);
	b->len += n;
	return 0;
}

static int
put8(Buf *b, unsigned v)
{
	unsigned char c = (unsigned char)v;

	return put(b, &c, 1);
}

static int
put16(Buf *b, unsigned v)
{
	unsigned char c[2];

	c[0] = (unsigned char)v;
	c[1] = (unsigned char)(v >> 8);
	return put(b, c, 2);
}

static int
put32(Buf *b, uint32_t v)
{
	unsigned char c[4];

	c[0] = (unsigned char)v;
	c[1] = (unsigned char)(v >> 8);
	c[2] = (unsigned char)(v >> 16);
	c[3] = (unsigned char)(v >> 24);
	return put(b, c, 4);
}

/* name into a string table; returns its offset */
static long
addstr(Buf *b, const char *name)
{
	long off = b->len;

	if(put(b, name, (long)strlen(name) + 1) != 0)
		return -1;
	return off;
}

static int
shdr(Buf *b, long name, unsigned type, unsigned flags, unsigned long addr, long off,
	long size, unsigned link, unsigned info, unsigned align, unsigned entsize)
{
	return put32(b, (uint32_t)name) | put32(b, type) | put32(b, flags) |
		put32(b, (uint32_t)addr) | put32(b, (uint32_t)off) | put32(b, (uint32_t)size) |
		put32(b, link) | put32(b, info) | put32(b, align) | put32(b, entsize);
}

static int
sym(Buf *b, long name, unsigned long value, unsigned long size, unsigned info, unsigned shndx)
{
	return put32(b, (uint32_t)name) | put32(b, (uint32_t)value) | put32(b, (uint32_t)size) |
		put8(b, info) | put8(b, 0) | put16(b, shndx);
}

int
elf32write(const char *path, int machine, unsigned long flags, unsigned long entry,
	const Elf32Section *secs, int nsecs, const Elf32Symbol *syms, int nsyms)
{
	Buf file = {0}, symtab = {0}, strtab = {0}, shstr = {0}, sh = {0};
	long *secoff, *secname, symoff, stroff, shstroff, shoff;
	long symname, strname, shstrname;
	int i, pass, nlocal, fd, rc;
	unsigned char ident[16];

	rc = -1;
	secoff = malloc(sizeof *secoff * (size_t)(nsecs + 1));
	secname = malloc(sizeof *secname * (size_t)(nsecs + 1));
	if(secoff == NULL || secname == NULL)
		goto out;

	/* the header, its offsets filled in at the end */
	if(grow(&file, Ehdrsize) != 0)
		goto out;
	memset(file.p, 0, Ehdrsize);
	file.len = Ehdrsize;
	for(i = 0; i < nsecs; i++) {
		secoff[i] = file.len;
		if(put(&file, secs[i].data, secs[i].size) != 0)
			goto out;
	}

	/* the symbols: the null one, the locals, then the globals */
	if(addstr(&strtab, "") < 0 || sym(&symtab, 0, 0, 0, 0, 0) != 0)
		goto out;
	nlocal = 1;
	for(pass = 0; pass < 2; pass++)
		for(i = 0; i < nsyms; i++) {
			long name;

			if(syms[i].global != pass)
				continue;
			name = addstr(&strtab, syms[i].name);
			if(name < 0 || sym(&symtab, name, syms[i].value, syms[i].size,
			   (pass ? StbGlobal : StbLocal) << 4 | (syms[i].func ? SttFunc : SttObject),
			   syms[i].section >= 0 ? (unsigned)syms[i].section + 1 : ShnAbs) != 0)
				goto out;
			if(pass == 0)
				nlocal++;
		}
	symoff = file.len;
	if(put(&file, symtab.p, symtab.len) != 0)
		goto out;
	stroff = file.len;
	if(put(&file, strtab.p, strtab.len) != 0)
		goto out;

	/* the section names */
	if(addstr(&shstr, "") < 0)
		goto out;
	for(i = 0; i < nsecs; i++)
		if((secname[i] = addstr(&shstr, secs[i].name)) < 0)
			goto out;
	symname = addstr(&shstr, ".symtab");
	strname = addstr(&shstr, ".strtab");
	shstrname = addstr(&shstr, ".shstrtab");
	if(symname < 0 || strname < 0 || shstrname < 0)
		goto out;
	shstroff = file.len;
	if(put(&file, shstr.p, shstr.len) != 0)
		goto out;
	while(file.len % 4 != 0)
		if(put8(&file, 0) != 0)
			goto out;

	/* the section headers: null, secs, .symtab, .strtab, .shstrtab */
	shoff = file.len;
	if(shdr(&sh, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0) != 0)
		goto out;
	for(i = 0; i < nsecs; i++)
		if(shdr(&sh, secname[i], ShtProgbits, secs[i].alloc ? ShfAlloc | ShfExec : 0,
		   secs[i].alloc ? secs[i].addr : 0, secoff[i], secs[i].size, 0, 0, 1, 0) != 0)
			goto out;
	if(shdr(&sh, symname, ShtSymtab, 0, 0, symoff, symtab.len, (unsigned)nsecs + 2,
	   (unsigned)nlocal, 4, Symsize) != 0 ||
	   shdr(&sh, strname, ShtStrtab, 0, 0, stroff, strtab.len, 0, 0, 1, 0) != 0 ||
	   shdr(&sh, shstrname, ShtStrtab, 0, 0, shstroff, shstr.len, 0, 0, 1, 0) != 0)
		goto out;
	if(put(&file, sh.p, sh.len) != 0)
		goto out;

	memset(ident, 0, sizeof ident);
	ident[0] = 0x7f; ident[1] = 'E'; ident[2] = 'L'; ident[3] = 'F';
	ident[4] = 1;	/* ELFCLASS32 */
	ident[5] = 1;	/* ELFDATA2LSB */
	ident[6] = 1;	/* EV_CURRENT */
	{
		Buf h = {0};

		if(put(&h, ident, 16) != 0 || put16(&h, EtExec) != 0 || put16(&h, (unsigned)machine) != 0 ||
		   put32(&h, 1) != 0 || put32(&h, (uint32_t)entry) != 0 || put32(&h, 0) != 0 ||
		   put32(&h, (uint32_t)shoff) != 0 || put32(&h, (uint32_t)flags) != 0 ||
		   put16(&h, Ehdrsize) != 0 || put16(&h, 0) != 0 || put16(&h, 0) != 0 ||
		   put16(&h, Shdrsize) != 0 || put16(&h, (unsigned)nsecs + 4) != 0 ||
		   put16(&h, (unsigned)nsecs + 3) != 0) {
			free(h.p);
			goto out;
		}
		memcpy(file.p, h.p, Ehdrsize);
		free(h.p);
	}

	fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if(fd < 0)
		goto out;
	if(write(fd, file.p, (size_t)file.len) != file.len) {
		close(fd);
		goto out;
	}
	if(close(fd) != 0)
		goto out;
	rc = 0;
out:
	free(secoff);
	free(secname);
	free(file.p);
	free(symtab.p);
	free(strtab.p);
	free(shstr.p);
	free(sh.p);
	return rc;
}
