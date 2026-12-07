/*
 * See obj6.h. Byte layout mirrors elf64.c's own hand-rolled style
 * (put16/put32/put64, plain open/write/read/close) - same reasoning:
 * this is this project's own format, no external header to lean on
 * either way.
 *
 * On-disk layout, all little-endian (this whole backend's only real
 * target, amd64):
 *
 *   char magic[8]        "ALEF6OB\n"
 *   u32  version          4, 5 with TLS, 6 with a code model, 7 with
 *                         symbol sizes, 8 with a .bss alignment (1/2/3
 *                         still readable)
 *   u32  codelen
 *   u32  datalen
 *   u32  bsslen           (memory size only; no payload bytes)
 *   u32  rodatalen        (v4+; absent in v1–3 → 0)
 *   u32  initlen
 *   u32  finilen
 *   u32  nsyms
 *   u32  nrelocs
 *   u32  nlines
 *   u32  filenamelen
 *   u32  tdatalen         (v5+)
 *   u32  tbsslen          (v5+)
 *   u32  picmode          (v6+; Obj6Nopic/Obj6Pic/Obj6Pie)
 *   u32  bssalign         (v8+; power of two, 0 = none asked)
 *   u8   code[codelen]
 *   u8   data[datalen]
 *   u8   rodata[rodatalen]
 *   u8   init[initlen]
 *   u8   fini[finilen]
 *   Obj6Sym-shaped records, nsyms of them, each:
 *     char name[Obj6NameMax]  (nul-padded)
 *     u8   section
 *     u8   global
 *     u8   weak
 *     u8   visibility
 *     u32  offset
 *     u32  size             (v7+)
 *   Obj6Reloc-shaped records, nrelocs of them, each:
 *     char name[Obj6NameMax]
 *     u8   section
 *     u8   type
 *     u8   pad[2]
 *     u32  offset
 *     i32  addend           (signed)
 *   char filename[filenamelen]   (no terminator - length is explicit; "" when none)
 *   Obj6Line-shaped records, nlines of them, each:
 *     u32  offset
 *     u32  srcline
 *
 * Every on-disk integer is 32 bits (this project's own object/global-
 * segment sizes are already capped far below 2^32 - native.c's own
 * Maxdata/Maxfuncs/Maxglobals - so there's no real need for a wider
 * on-disk field, even though Obj6Sym/Obj6Reloc's own in-memory
 * `offset`/`addend` are `long` for the encoder's own convenience).
 */
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <fcntl.h>
#include <unistd.h>

#include "obj6.h"

enum
{
	Hdrsize4	= 8 + 4*11,	/* version 4 (includes rodatalen) */
	Hdrsize5	= Hdrsize4 + 4*2,	/* version 5: + tdatalen, tbsslen */
	Hdrsize6	= Hdrsize5 + 4,		/* version 6: + picmode */
	Hdrsize8	= Hdrsize6 + 4,		/* version 8: + bssalign */
	Symrecsize	= Obj6NameMax + 1 + 1 + 2 + 4,
	Symrecsize7	= Symrecsize + 4,	/* version 7: + size */
	Relocrecsize	= Obj6NameMax + 1 + 1 + 2 + 4 + 4,
	Linerecsize	= 4 + 4,
};

unsigned char	*obj6tdata;
long		obj6tdatalen, obj6tbsslen;
int		obj6picmode;
long		obj6bssalign;

static char magic[8] = { 'A', 'L', 'E', 'F', '6', 'O', 'B', '\n' };

static void
put32(unsigned char *p, uint32_t v)
{
	p[0] = v; p[1] = v>>8; p[2] = v>>16; p[3] = v>>24;
}

static uint32_t
get32(unsigned char *p)
{
	return (uint32_t)p[0] | (uint32_t)p[1]<<8 | (uint32_t)p[2]<<16 | (uint32_t)p[3]<<24;
}

static int
writeall(int fd, void *buf, long n)
{
	return n == 0 || write(fd, buf, n) == n;
}

static int
readall(int fd, void *buf, long n)
{
	return n == 0 || read(fd, buf, n) == n;
}

int
obj6write(char *path, unsigned char *code, long codelen,
	unsigned char *data, long datalen, long bsslen,
	unsigned char *rodata, long rodatalen,
	unsigned char *init, long initlen, unsigned char *fini, long finilen,
	Obj6Sym *syms, int nsyms, Obj6Reloc *relocs, int nrelocs,
	char *filename, Obj6Line *lines, int nlines)
{
	unsigned char hdr[Hdrsize8], rec[Relocrecsize];
	long filenamelen, hdrsize;
	int fd, ok, i, tls, ver;

	filenamelen = filename ? (long)strlen(filename) : 0;
	if(!filename)
		filename = "";

	tls = obj6tdatalen > 0 || obj6tbsslen > 0;
	ver = tls ? 5 : 4;
	if(obj6picmode)
		ver = 6;
	for(i = 0; i < nsyms; i++)
		if(syms[i].size > 0)
			ver = 7;	/* v7 = v6 header + sized symbols */
	if(obj6bssalign > 1)
		ver = 8;	/* v8 = v7 + bssalign */
	hdrsize = ver >= 8 ? Hdrsize8 : ver >= 6 ? Hdrsize6 : ver == 5 ? Hdrsize5 : Hdrsize4;
	memcpy(hdr, magic, 8);
	put32(hdr+8, (uint32_t)ver);
	put32(hdr+12, (uint32_t)codelen);
	put32(hdr+16, (uint32_t)datalen);
	put32(hdr+20, (uint32_t)bsslen);
	put32(hdr+24, (uint32_t)rodatalen);
	put32(hdr+28, (uint32_t)initlen);
	put32(hdr+32, (uint32_t)finilen);
	put32(hdr+36, (uint32_t)nsyms);
	put32(hdr+40, (uint32_t)nrelocs);
	put32(hdr+44, (uint32_t)nlines);
	put32(hdr+48, (uint32_t)filenamelen);
	put32(hdr+52, (uint32_t)obj6tdatalen);
	put32(hdr+56, (uint32_t)obj6tbsslen);
	put32(hdr+60, (uint32_t)obj6picmode);
	put32(hdr+64, (uint32_t)obj6bssalign);

	fd = open(path, O_WRONLY|O_CREAT|O_TRUNC, 0644);
	if(fd < 0)
		return -1;

	ok = writeall(fd, hdr, hdrsize) &&
		writeall(fd, code, codelen) &&
		writeall(fd, data, datalen) &&
		writeall(fd, rodata, rodatalen) &&
		writeall(fd, init, initlen) &&
		writeall(fd, fini, finilen) &&
		(!tls || writeall(fd, obj6tdata, obj6tdatalen));

	for(i = 0; ok && i < nsyms; i++){
		memset(rec, 0, Symrecsize7);
		memcpy(rec, syms[i].name, strlen(syms[i].name));
		rec[Obj6NameMax] = syms[i].section;
		rec[Obj6NameMax+1] = syms[i].global;
		rec[Obj6NameMax+2] = syms[i].weak;
		rec[Obj6NameMax+3] = syms[i].visibility;
		put32(rec+Obj6NameMax+4, (uint32_t)syms[i].offset);
		put32(rec+Obj6NameMax+8, (uint32_t)syms[i].size);
		ok = writeall(fd, rec, ver >= 7 ? Symrecsize7 : Symrecsize);
	}

	for(i = 0; ok && i < nrelocs; i++){
		memset(rec, 0, Relocrecsize);
		memcpy(rec, relocs[i].name, strlen(relocs[i].name));
		rec[Obj6NameMax] = relocs[i].section;
		rec[Obj6NameMax+1] = relocs[i].type;
		put32(rec+Obj6NameMax+4, (uint32_t)relocs[i].offset);
		put32(rec+Obj6NameMax+8, (uint32_t)relocs[i].addend);
		ok = writeall(fd, rec, Relocrecsize);
	}

	if(ok && filenamelen > 0)
		ok = writeall(fd, filename, filenamelen);

	for(i = 0; ok && i < nlines; i++){
		put32(rec, (uint32_t)lines[i].offset);
		put32(rec+4, (uint32_t)lines[i].srcline);
		ok = writeall(fd, rec, Linerecsize);
	}

	if(close(fd) != 0)
		return -1;
	return ok ? 0 : -1;
}

int
obj6read(char *path, unsigned char **codep, long *codelenp,
	unsigned char **datap, long *datalenp, long *bsslenp,
	unsigned char **rodatap, long *rodatalenp,
	unsigned char **initp, long *initlenp, unsigned char **finip, long *finilenp,
	Obj6Sym **symsp, int *nsymsp, Obj6Reloc **relocsp, int *nrelocsp,
	char **filenamep, Obj6Line **linesp, int *nlinesp)
{
	unsigned char hdr[Hdrsize8], rec[Relocrecsize];
	unsigned char *code, *data, *rodata, *init, *fini, *tdata;
	Obj6Sym *syms;
	Obj6Reloc *relocs;
	Obj6Line *lines;
	char *filename;
	long codelen, datalen, bsslen, rodatalen, initlen, finilen, filenamelen;
	int nsyms, nrelocs, nlines;
	int fd, i, ver;

	fd = open(path, O_RDONLY);
	if(fd < 0)
		return -1;

	if(!readall(fd, hdr, 12) || memcmp(hdr, magic, 8) != 0 ||
	   ((ver = (int)get32(hdr+8)) < 1 || ver > 8)){
		close(fd);
		return -1;
	}
	if(ver == 1){
		if(!readall(fd, hdr+12, 24)){
			close(fd);
			return -1;
		}
	}else if(ver == 2){
		if(!readall(fd, hdr+12, 28)){
			close(fd);
			return -1;
		}
	}else if(ver == 3){
		if(!readall(fd, hdr+12, 36)){
			close(fd);
			return -1;
		}
	}else if(!readall(fd, hdr+12, ver >= 8 ? Hdrsize8 - 12 : ver >= 6 ? Hdrsize6 - 12 :
	    ver == 5 ? Hdrsize5 - 12 : 40)){
		close(fd);
		return -1;
	}
	obj6tdatalen = obj6tbsslen = 0;
	obj6picmode = Obj6Nopic;
	obj6bssalign = 0;
	if(ver >= 5){
		obj6tdatalen = get32(hdr+52);
		obj6tbsslen = get32(hdr+56);
	}
	if(ver >= 6)
		obj6picmode = (int)get32(hdr+60);
	if(ver >= 8)
		obj6bssalign = get32(hdr+64);
	codelen = get32(hdr+12);
	datalen = get32(hdr+16);
	rodatalen = 0;
	if(ver == 1){
		bsslen = 0;
		initlen = finilen = 0;
		nsyms = get32(hdr+20);
		nrelocs = get32(hdr+24);
		nlines = get32(hdr+28);
		filenamelen = get32(hdr+32);
	}else if(ver == 2){
		bsslen = get32(hdr+20);
		initlen = finilen = 0;
		nsyms = get32(hdr+24);
		nrelocs = get32(hdr+28);
		nlines = get32(hdr+32);
		filenamelen = get32(hdr+36);
	}else if(ver == 3){
		bsslen = get32(hdr+20);
		initlen = get32(hdr+24);
		finilen = get32(hdr+28);
		nsyms = get32(hdr+32);
		nrelocs = get32(hdr+36);
		nlines = get32(hdr+40);
		filenamelen = get32(hdr+44);
	}else{
		bsslen = get32(hdr+20);
		rodatalen = get32(hdr+24);
		initlen = get32(hdr+28);
		finilen = get32(hdr+32);
		nsyms = get32(hdr+36);
		nrelocs = get32(hdr+40);
		nlines = get32(hdr+44);
		filenamelen = get32(hdr+48);
	}

	code = codelen ? malloc(codelen) : 0;
	data = datalen ? malloc(datalen) : 0;
	rodata = rodatalen ? malloc(rodatalen) : 0;
	init = initlen ? malloc(initlen) : 0;
	fini = finilen ? malloc(finilen) : 0;
	syms = nsyms ? malloc(nsyms * sizeof(Obj6Sym)) : 0;
	relocs = nrelocs ? malloc(nrelocs * sizeof(Obj6Reloc)) : 0;
	lines = nlines ? malloc(nlines * sizeof(Obj6Line)) : 0;
	filename = malloc(filenamelen + 1);
	tdata = obj6tdatalen ? malloc(obj6tdatalen) : 0;
	obj6tdata = tdata;

	if(!readall(fd, code, codelen) || !readall(fd, data, datalen) ||
	   !readall(fd, rodata, rodatalen) ||
	   !readall(fd, init, initlen) || !readall(fd, fini, finilen) ||
	   !readall(fd, tdata, obj6tdatalen)){
		close(fd);
		free(tdata);
		obj6tdata = 0;
		obj6tdatalen = obj6tbsslen = 0;
		free(code); free(data); free(rodata); free(init); free(fini);
		free(syms); free(relocs); free(lines); free(filename);
		return -1;
	}

	for(i = 0; i < nsyms; i++){
		if(!readall(fd, rec, ver >= 7 ? Symrecsize7 : Symrecsize)){
			close(fd);
			free(code); free(data); free(rodata); free(init); free(fini);
			free(syms); free(relocs); free(lines); free(filename);
			return -1;
		}
		memcpy(syms[i].name, rec, Obj6NameMax);
		syms[i].name[Obj6NameMax-1] = 0;
		syms[i].section = rec[Obj6NameMax];
		syms[i].global = rec[Obj6NameMax+1];
		syms[i].weak = rec[Obj6NameMax+2];
		syms[i].visibility = rec[Obj6NameMax+3];
		syms[i].offset = get32(rec+Obj6NameMax+4);
		syms[i].size = ver >= 7 ? (long)get32(rec+Obj6NameMax+8) : 0;
	}

	for(i = 0; i < nrelocs; i++){
		if(!readall(fd, rec, Relocrecsize)){
			close(fd);
			free(code); free(data); free(rodata); free(init); free(fini);
			free(syms); free(relocs); free(lines); free(filename);
			return -1;
		}
		memcpy(relocs[i].name, rec, Obj6NameMax);
		relocs[i].name[Obj6NameMax-1] = 0;
		relocs[i].section = rec[Obj6NameMax];
		relocs[i].type = rec[Obj6NameMax+1];
		relocs[i].offset = get32(rec+Obj6NameMax+4);
		/* signed: RelPCRel32 & co. carry -4 (and `&arr[-1]` a
		 * negative one of its own) */
		relocs[i].addend = (int32_t)get32(rec+Obj6NameMax+8);
	}

	if(!readall(fd, filename, filenamelen)){
		close(fd);
		free(code); free(data); free(rodata); free(init); free(fini);
		free(syms); free(relocs); free(lines); free(filename);
		return -1;
	}
	filename[filenamelen] = 0;

	for(i = 0; i < nlines; i++){
		if(!readall(fd, rec, Linerecsize)){
			close(fd);
			free(code); free(data); free(rodata); free(init); free(fini);
			free(syms); free(relocs); free(lines); free(filename);
			return -1;
		}
		lines[i].offset = get32(rec);
		lines[i].srcline = get32(rec+4);
	}

	close(fd);
	*codep = code; *codelenp = codelen;
	*datap = data; *datalenp = datalen;
	*bsslenp = bsslen;
	*rodatap = rodata; *rodatalenp = rodatalen;
	*initp = init; *initlenp = initlen;
	*finip = fini; *finilenp = finilen;
	*symsp = syms; *nsymsp = nsyms;
	*relocsp = relocs; *nrelocsp = nrelocs;
	*filenamep = filename; *linesp = lines; *nlinesp = nlines;
	return 0;
}
