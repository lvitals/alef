/*
 * See elf64.h. Byte layout is written by hand (not via the system's
 * <elf.h>) so this file has zero dependency on whatever the host
 * happens to ship - the ELF64 format itself is a stable, documented
 * on-disk format (not a compiler/linker service), so encoding it
 * directly here is the same kind of thing this project already does
 * for other on-disk formats (cemit.c's own C99 text), not vendoring.
 */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>

#include "elf64.h"

enum
{
	Ehdrsize	= 64,
	Phdrsize	= 56,
	Pagesize	= 0x1000,

	/* elf64base (the code segment's own fixed load address - an
	 * arbitrary, conventional non-PIE base, same one classic `ld
	 * -static -no-pie` executables use) and elf64database (the data
	 * segment's own) are both declared in elf64.h now, not here - see
	 * that header's own note on why native.c needs them too. */
};

long	elf64tlsoff, elf64tlsfilesz, elf64tlsmemsz, elf64tlsalign;
int	elf64pie;
uint64_t	elf64base = Elf64Base, elf64rodatabase = Elf64RodataBase, elf64database = Elf64DataBase;
long	elf64staticdynoff, elf64staticdynsz;
int	elf64lazy;

long
elf64hdrsize(int hasdata, int hasrodata)
{
	return Ehdrsize + (long)Phdrsize*(2 + (hasdata ? 1 : 0) + (hasrodata ? 1 : 0) +
		(elf64tlsmemsz > 0 ? 1 : 0) + (elf64pie ? 1 : 0) + (elf64staticdynsz > 0 ? 1 : 0));
}

static long
roundup(long v, long a)
{
	return (v + a - 1) & ~(a - 1);
}

static uint64_t
roundup64(uint64_t v, uint64_t a)
{
	return (v + a - 1) & ~(a - 1);
}

void
elf64seglayout(uint64_t codefilesz, long rodatalen, int hasrw,
	uint64_t *rodataaddr, uint64_t *dataaddr)
{
	uint64_t next, ro, da;

	next = roundup64(elf64base + codefilesz, Pagesize);
	ro = 0;
	da = 0;
	if(rodatalen > 0){
		ro = next <= elf64rodatabase ? elf64rodatabase : next;
		next = roundup64(ro + (uint64_t)rodatalen, Pagesize);
	}
	if(hasrw){
		if(next <= elf64database && (rodatalen <= 0 || ro == elf64rodatabase))
			da = elf64database;
		else
			da = next;
	}
	if(rodataaddr)
		*rodataaddr = ro;
	if(dataaddr)
		*dataaddr = da;
}

static void
put16(unsigned char *p, unsigned v)
{
	p[0] = v; p[1] = v>>8;
}

static void
put32(unsigned char *p, uint32_t v)
{
	p[0] = v; p[1] = v>>8; p[2] = v>>16; p[3] = v>>24;
}

static void
put64(unsigned char *p, uint64_t v)
{
	put32(p, (uint32_t)v);
	put32(p+4, (uint32_t)(v>>32));
}

/*
 * elf64pie: the dynamic writers emit an ET_DYN position-independent
 * executable instead of ET_EXEC. The link addresses stay the same
 * (elf64base & co.): the kernel maps an ET_DYN with an interpreter at a
 * random base whatever its first p_vaddr, and ld.so adds that bias to
 * every address in .dynamic and every R_X86_64_RELATIVE. PT_PHDR comes
 * first - ld.so derives the executable's load bias from it.
 */
static void
putphdrphdr(unsigned char *ph, int nphdr)
{
	memset(ph, 0, Phdrsize);
	put32(ph+0, 6);			/* p_type: PT_PHDR */
	put32(ph+4, 4);			/* p_flags: PF_R */
	put64(ph+8, Ehdrsize);		/* p_offset */
	put64(ph+16, elf64base+Ehdrsize);	/* p_vaddr */
	put64(ph+24, elf64base+Ehdrsize);	/* p_paddr */
	put64(ph+32, (uint64_t)nphdr*Phdrsize);
	put64(ph+40, (uint64_t)nphdr*Phdrsize);
	put64(ph+48, 8);
}

static uint32_t
get32(const unsigned char *p)
{
	return (uint32_t)p[0] | (uint32_t)p[1]<<8 |
		(uint32_t)p[2]<<16 | (uint32_t)p[3]<<24;
}

static uint64_t
get64(const unsigned char *p)
{
	return (uint64_t)get32(p) | (uint64_t)get32(p+4)<<32;
}

/* PT_TLS phdr for the TLS image at data[elf64tlsoff] (elf64.h) */
static void
puttlsphdr(unsigned char *p, uint64_t dataoff, uint64_t dataaddr)
{
	memset(p, 0, Phdrsize);
	put32(p+0, 7);			/* PT_TLS */
	put32(p+4, 4);			/* PF_R */
	put64(p+8, dataoff + (uint64_t)elf64tlsoff);
	put64(p+16, dataaddr + (uint64_t)elf64tlsoff);
	put64(p+24, dataaddr + (uint64_t)elf64tlsoff);
	put64(p+32, (uint64_t)elf64tlsfilesz);
	put64(p+40, (uint64_t)elf64tlsmemsz);
	put64(p+48, (uint64_t)elf64tlsalign);
}

static int
writeall(int fd, unsigned char *buf, long n)
{
	return n == 0 || write(fd, buf, n) == n;
}

int
elf64write(char *path, unsigned char *code, long codelen, long entryoff,
	unsigned char *data, long datalen, int machine)
{
	unsigned char ehdr[Ehdrsize], phdr[3][Phdrsize];
	unsigned char zero[Pagesize];
	int nphdr;
	uint64_t hdrsz, codefilesz, entry, dataoff, pad, dataaddr;
	int fd, ok;

	nphdr = datalen > 0 ? 3 : 2;
	hdrsz = elf64hdrsize(datalen > 0, 0);
	codefilesz = hdrsz + codelen;
	entry = elf64base + hdrsz + entryoff;
	elf64seglayout(codefilesz, 0, datalen > 0, NULL, &dataaddr);

	memset(ehdr, 0, sizeof ehdr);
	ehdr[0] = 0x7f; ehdr[1] = 'E'; ehdr[2] = 'L'; ehdr[3] = 'F';
	ehdr[4] = 2;			/* EI_CLASS: ELFCLASS64 */
	ehdr[5] = 1;			/* EI_DATA: ELFDATA2LSB */
	ehdr[6] = 1;			/* EI_VERSION: EV_CURRENT */
	ehdr[7] = 0;			/* EI_OSABI: ELFOSABI_SYSV */
	put16(ehdr+16, 2);		/* e_type: ET_EXEC */
	put16(ehdr+18, (unsigned)machine);	/* e_machine */
	put32(ehdr+20, 1);		/* e_version */
	put64(ehdr+24, entry);		/* e_entry */
	put64(ehdr+32, Ehdrsize);	/* e_phoff: right after this header */
	put64(ehdr+40, 0);		/* e_shoff: no section headers */
	put32(ehdr+48, 0);		/* e_flags */
	put16(ehdr+52, Ehdrsize);	/* e_ehsize */
	put16(ehdr+54, Phdrsize);	/* e_phentsize */
	put16(ehdr+56, nphdr);		/* e_phnum */
	put16(ehdr+58, 0);		/* e_shentsize */
	put16(ehdr+60, 0);		/* e_shnum */
	put16(ehdr+62, 0);		/* e_shstrndx */

	memset(phdr[0], 0, Phdrsize);
	put32(phdr[0]+0, 1);		/* p_type: PT_LOAD */
	put32(phdr[0]+4, 5);		/* p_flags: PF_R|PF_X */
	put64(phdr[0]+8, 0);		/* p_offset: whole file from byte 0 */
	put64(phdr[0]+16, elf64base);	/* p_vaddr */
	put64(phdr[0]+24, elf64base);	/* p_paddr */
	put64(phdr[0]+32, codefilesz);	/* p_filesz */
	put64(phdr[0]+40, codefilesz);	/* p_memsz */
	put64(phdr[0]+48, Pagesize);	/* p_align */

	dataoff = 0;
	pad = 0;
	if(datalen > 0){
		/*
		 * The Linux ELF loader requires p_vaddr and p_offset to
		 * agree modulo p_align for every PT_LOAD (mmap() can only
		 * ever place a page at a page-aligned file offset) -
		 * dataaddr is page-aligned, so its own segment's file
		 * offset has to be too, even though the code segment right
		 * before it almost never ends exactly on a page boundary.
		 * Padding the FILE itself with real zero bytes up to the
		 * next page (rather than, say, shrinking codefilesz) keeps
		 * every byte's file offset and this function's own
		 * accounting simple and correct.
		 */
		dataoff = roundup(codefilesz, Pagesize);
		pad = dataoff - codefilesz;

		memset(phdr[1], 0, Phdrsize);
		put32(phdr[1]+0, 1);			/* p_type: PT_LOAD */
		put32(phdr[1]+4, 6);			/* p_flags: PF_R|PF_W */
		put64(phdr[1]+8, dataoff);		/* p_offset */
		put64(phdr[1]+16, dataaddr);		/* p_vaddr */
		put64(phdr[1]+24, dataaddr);		/* p_paddr */
		put64(phdr[1]+32, datalen);		/* p_filesz */
		put64(phdr[1]+40, datalen);		/* p_memsz */
		put64(phdr[1]+48, Pagesize);		/* p_align */
	}

	/* PT_GNU_STACK: stack is readable and writable, never executable. */
	memset(phdr[nphdr-1], 0, Phdrsize);
	put32(phdr[nphdr-1]+0, 0x6474e551); /* PT_GNU_STACK */
	put32(phdr[nphdr-1]+4, 6);          /* PF_R|PF_W */
	put64(phdr[nphdr-1]+48, 16);

	fd = open(path, O_WRONLY|O_CREAT|O_TRUNC, 0755);
	if(fd < 0)
		return -1;

	ok = 0;
	if(write(fd, ehdr, sizeof ehdr) == sizeof ehdr &&
	   write(fd, phdr[0], Phdrsize) == Phdrsize &&
	   (nphdr < 3 || write(fd, phdr[1], Phdrsize) == Phdrsize) &&
	   write(fd, phdr[nphdr-1], Phdrsize) == Phdrsize &&
	   writeall(fd, code, codelen)){
		ok = 1;
		if(datalen > 0){
			memset(zero, 0, sizeof zero);
			ok = pad <= sizeof zero &&
				writeall(fd, zero, pad) &&
				writeall(fd, data, datalen);
		}
	}

	if(close(fd) != 0)
		return -1;
	return ok ? 0 : -1;
}

/* ---- debug-symbol trailer (elf64writesyms()/elf64writedynsyms()) ----
 *
 * Appended AFTER every byte elf64write()/elf64writedyn() already
 * write (code, pad, data - all unchanged), purely for postmortem
 * tools: a real .symtab/.strtab/.shstrtab plus headers for the loadable
 * regions. Dynamic outputs also describe `.interp`, both GOTs, dynamic
 * symbol/string/hash tables, relocations and `.dynamic`. Never read by the
 * kernel or ld.so at load time (both only ever look at program
 * headers - elf64write()'s own note still holds), so it changes
 * nothing about how the file RUNS; it only changes whether `gdb`/`nm`/
 * `addr2line` can name a crash afterward. See elf64.h's own note on
 * why this exists at all.
 */

static const char shstrtabdata[] =
	"\0.text\0.symtab\0.strtab\0.shstrtab\0.debug_info\0.debug_abbrev\0.debug_line\0.debug_str\0.interp\0.dynamic\0.got\0.dynsym\0.dynstr\0.hash\0.rela.plt\0.rela.dyn\0.got.plt\0.data\0.bss\0.rodata";
enum {
	ShstrText        = 1,
	ShstrSymtab      = 7,
	ShstrStrtab      = 15,
	ShstrShstrtab    = 23,
	ShstrDebugInfo   = 33,
	ShstrDebugAbbrev = 45,
	ShstrDebugLine   = 59,
	ShstrDebugStr    = 71,
	ShstrInterp      = 82,
	ShstrDynamic     = 90,
	ShstrGot         = 99,
	ShstrDynsym      = 104,
	ShstrDynstr      = 112,
	ShstrHash        = 120,
	ShstrRelaPlt     = 126,
	ShstrRelaDyn     = 136,
	ShstrGotPlt      = 146,
	ShstrData        = 155,
	ShstrBss         = 161,
	ShstrRodata      = 166,
	ShstrtabSize     = sizeof shstrtabdata,
	Shdrsize         = 64,
	Symsize          = 24,
};

typedef struct DataTrailer DataTrailer;
struct DataTrailer {
	uint64_t rodataoff;
	uint64_t rodataaddr;
	uint64_t rodatasz;	/* 0 = absent */
	uint64_t dataoff;
	uint64_t dataaddr;
	uint64_t datasz;
	uint64_t bssoff;
	uint64_t bssaddr;
	uint64_t bsssz;
	uint64_t sdynoff;	/* a static PIE's .dynamic (elf64staticdyn*) */
	uint64_t sdynaddr;
	uint64_t sdynsz;	/* 0 = absent */
};

typedef struct DynTrailer DynTrailer;
struct DynTrailer {
	uint64_t interpoff;
	uint64_t interpaddr;
	uint64_t interplen;
	uint64_t dynamicoff;
	uint64_t dynamicaddr;
	uint64_t dynamicsz;
	uint64_t gotpltoff, gotpltaddr, gotpltsz;
	uint64_t gotoff, gotaddr, gotsz;
	uint64_t dynsymoff, dynsymaddr, dynsymsz;
	uint64_t dynstroff, dynstraddr, dynstrsz;
	uint64_t hashoff, hashaddr, hashsz;
	uint64_t relapltoff, relapltaddr, relapltsz;
	uint64_t reladynoff, reladynaddr, reladynsz;
};

static int
builddynlayout(DynTrailer *d, const unsigned char *data, long datalen,
	long dynoff, uint64_t dataoff, uint64_t dataaddr,
	uint64_t interpoff, uint64_t interplen)
{
	uint64_t gotaddr = 0, dynsymaddr = 0, dynstraddr = 0, hashaddr = 0;
	uint64_t relapltaddr = 0, reladynaddr = 0, dynstrsz = 0;
	uint64_t relapltsz = 0, reladynsz = 0, syment = 0, dynamicsz = 0;
	uint64_t off, tag, val, hashrel, nbucket, nchain;

	/* The load segment is page-padded for PT_GNU_RELRO, so bytes after
	 * DT_NULL are zero fill and need not end on a 16-byte boundary from
	 * dynoff. The tagged records themselves are still 16 bytes each. */
	if(dynoff < 0 || dynoff > datalen)
		return -1;
	for(off = (uint64_t)dynoff; off + 16 <= (uint64_t)datalen; off += 16){
		tag = get64(data + off);
		val = get64(data + off + 8);
		if(tag == 0){
			dynamicsz = off + 16 - (uint64_t)dynoff;
			break;
		}
		switch(tag){
		case 2: relapltsz = val; break; /* DT_PLTRELSZ */
		case 3: gotaddr = val; break; /* DT_PLTGOT */
		case 4: hashaddr = val; break; /* DT_HASH */
		case 5: dynstraddr = val; break; /* DT_STRTAB */
		case 6: dynsymaddr = val; break; /* DT_SYMTAB */
		case 7: reladynaddr = val; break; /* DT_RELA */
		case 8: reladynsz = val; break; /* DT_RELASZ */
		case 10: dynstrsz = val; break; /* DT_STRSZ */
		case 11: syment = val; break; /* DT_SYMENT */
		case 23: relapltaddr = val; break; /* DT_JMPREL */
		}
	}
	if(gotaddr < dataaddr || dynsymaddr < gotaddr ||
	   dynstraddr < dataaddr || hashaddr < dataaddr ||
	   relapltaddr < dataaddr ||
	   (reladynsz > 0 && reladynaddr < dataaddr) ||
	   syment != Symsize || dynamicsz == 0 || relapltsz % 24 != 0 || reladynsz % 24 != 0)
		return -1;
	hashrel = hashaddr - dataaddr;
	if(hashrel + 8 > (uint64_t)datalen)
		return -1;
	nbucket = get32(data + hashrel);
	nchain = get32(data + hashrel + 4);

#define DYNSEC(field, address, size) do { \
	uint64_t rel_ = (address) - dataaddr; \
	if(rel_ > (uint64_t)datalen || (size) > (uint64_t)datalen - rel_) return -1; \
	d->field##addr = (address); d->field##off = dataoff + rel_; d->field##sz = (size); \
} while(0)
	/* One relocation per function import; .got.plt also has the three
	 * conventional reserved slots that precede those entries. */
	DYNSEC(gotplt, gotaddr, 24 + 8 * (relapltsz / 24));
	DYNSEC(got, gotaddr + d->gotpltsz, dynsymaddr - (gotaddr + d->gotpltsz));
	DYNSEC(dynsym, dynsymaddr, nchain * syment);
	DYNSEC(dynstr, dynstraddr, dynstrsz);
	DYNSEC(hash, hashaddr, 8 + 4 * (nbucket + nchain));
	DYNSEC(relaplt, relapltaddr, relapltsz);
	d->reladynaddr = 0;
	d->reladynoff = 0;
	d->reladynsz = 0;
	if(reladynsz > 0)
		DYNSEC(reladyn, reladynaddr, reladynsz);
#undef DYNSEC
	d->interpoff = interpoff;
	d->interpaddr = elf64base + interpoff;
	d->interplen = interplen;
	d->dynamicoff = dataoff + (uint64_t)dynoff;
	d->dynamicaddr = dataaddr + (uint64_t)dynoff;
	d->dynamicsz = dynamicsz;
	return 0;
}

static int
buildsymtab(const Elf64Sym *syms, int nsyms,
	unsigned char **symtabout, long *symtabsz,
	unsigned char **strtabout, long *strtabsz)
{
	unsigned char *symtab, *strtab;
	long stroff;
	int i;

	*symtabsz = (long)(nsyms + 1) * Symsize;
	symtab = malloc((size_t)*symtabsz);
	if(!symtab)
		return -1;
	memset(symtab, 0, (size_t)*symtabsz); /* entry 0: STN_UNDEF, all zero, required */

	*strtabsz = 1; /* index 0: the empty string, required */
	for(i = 0; i < nsyms; i++)
		*strtabsz += (long)strlen(syms[i].name) + 1;
	strtab = malloc((size_t)*strtabsz);
	if(!strtab){
		free(symtab);
		return -1;
	}
	strtab[0] = 0;
	stroff = 1;
	for(i = 0; i < nsyms; i++){
		unsigned char *e = symtab + (long)(i + 1) * Symsize;
		long namelen = (long)strlen(syms[i].name) + 1;

		memcpy(strtab + stroff, syms[i].name, (size_t)namelen);
		put32(e + 0, (uint32_t)stroff);	/* st_name */
		e[4] = 0x12;				/* st_info: STB_GLOBAL<<4 | STT_FUNC */
		e[5] = 0;				/* st_other */
		put16(e + 6, 1);			/* st_shndx: section 1, .text */
		put64(e + 8, syms[i].value);		/* st_value */
		put64(e + 16, syms[i].size);		/* st_size */
		stroff += namelen;
	}

	*symtabout = symtab;
	*strtabout = strtab;
	return 0;
}

static void
putshdr(unsigned char *p, uint32_t name, uint32_t type, uint64_t flags,
	uint64_t addr, uint64_t offset, uint64_t size, uint32_t link, uint32_t info,
	uint64_t addralign, uint64_t entsize)
{
	memset(p, 0, Shdrsize);
	put32(p + 0, name);
	put32(p + 4, type);
	put64(p + 8, flags);
	put64(p + 16, addr);
	put64(p + 24, offset);
	put64(p + 32, size);
	put32(p + 40, link);
	put32(p + 44, info);
	put64(p + 48, addralign);
	put64(p + 56, entsize);
}

/*
 * Builds the section-header table (NULL, .text, [.symtab, .strtab,]
 * .shstrtab, [4 dwarf sections]) at `trailerstart` (the file offset
 * right after the last byte elf64write()/elf64writedyn() already
 * wrote), given the code segment's own real load address (`textaddr`)
 * and file offset (`textoff`). Returns the section headers in
 * `*shdrsout` (malloc'd, caller frees) and their combined trailer size
 * (symtab + strtab + shstrtab + dwarf + the headers themselves) in
 * `*trailersz`; the symtab/strtab bytes to write right before those
 * headers are `*symtabout`/`*strtabout` (also malloc'd, caller frees -
 * NULL/untouched when `nsyms` is 0, see below).
 */
/*
 * `nsyms == 0` (`-s`, alef-ld's own note) means "no static symbol
 * table at all" here, not "an empty one": `.symtab`/`.strtab` are
 * left out of the section-header table entirely, the exact same
 * "withhold the data, don't build it and discard it later" protocol
 * `-g0` already established with `debuginfo`/`obj6write()` (globl.h's
 * own note) - alef-ld already never calls buildelfsyms() at all when
 * stripping, so this is simply the one place downstream that has to
 * agree `nsyms == 0` means "omit", not "empty". Every existing caller
 * before `-s` existed always had at least one real symbol (`main`
 * itself, link.c's own fatal() otherwise) - this reinterpretation
 * changes no prior behavior, only a call shape that was previously
 * unreachable.
 *
 * `dwarf*`/`dwarf*sz`: the four dwarf_build() blobs (objfmt/dwarf.h), or
 * NULL/0 for none - when absent, no `.debug_*` sections are added;
 * when present, four are, right after whichever sections above
 * exist. `*ndwarfsecout`/`*nsecout`/`*shstrndxout` report the real
 * counts/index so the caller (elf64writesyms()/elf64writedynsyms())
 * never has to re-derive them from `nsyms`/`dwarfinfo` itself.
 */
static int
buildtrailer(const Elf64Sym *syms, int nsyms, long trailerstart,
	uint64_t textaddr, uint64_t textoff, uint64_t textsize,
	const DataTrailer *mem,
	const DynTrailer *dyn,
	const unsigned char *dwarfinfo, long dwarfinfosz,
	const unsigned char *dwarfabbrev, long dwarfabbrevsz,
	const unsigned char *dwarfline, long dwarflinesz,
	const unsigned char *dwarfstr, long dwarfstrsz,
	unsigned char **symtabout, long *symtabsz,
	unsigned char **strtabout, long *strtabsz,
	unsigned char **shdrsout, long *trailersz, int *ndwarfsecout, long *shdroffout,
	int *nsecout, int *shstrndxout)
{
	unsigned char *shdrs;
	long symtaboff, strtaboff, shstrtaboff, shdroff;
	long infooff, abbrevoff, lineoff, stroff;
	int havesyms, havedwarf, nsec, shstrndx, dwarfbase, symbase, nextra, dynbase;

	/* only sizes matter here (offset math) - the pointers themselves
	 * are only dereferenced later, by writetrailer() */
	(void)dwarfabbrev; (void)dwarfline; (void)dwarfstr;

	havesyms = nsyms > 0;
	if(havesyms){
		if(buildsymtab(syms, nsyms, symtabout, symtabsz, strtabout, strtabsz) != 0)
			return -1;
	}else{
		*symtabout = NULL; *symtabsz = 0;
		*strtabout = NULL; *strtabsz = 0;
	}

	havedwarf = dwarfinfo != NULL;
	*ndwarfsecout = havedwarf ? 4 : 0;
	nextra = (mem != NULL ? 2 : 0) +
		(mem != NULL && mem->rodatasz > 0 ? 1 : 0) +
		(dyn != NULL ? 9 : 0) +
		(dyn == NULL && mem != NULL && mem->sdynsz > 0 ? 1 : 0);
	dynbase = 2 + (mem != NULL ? 2 : 0) + (mem != NULL && mem->rodatasz > 0 ? 1 : 0);
	symbase = 2 + nextra;
	nsec = 1 /*NULL*/ + 1 /*.text*/ + nextra + (havesyms ? 2 : 0) + 1 /*.shstrtab*/ + *ndwarfsecout;

	if(havesyms){
		symtaboff = trailerstart;
		strtaboff = symtaboff + *symtabsz;
		shstrtaboff = strtaboff + *strtabsz;
	}else{
		symtaboff = strtaboff = 0;
		shstrtaboff = trailerstart;
	}
	infooff = shstrtaboff + ShstrtabSize;
	abbrevoff = infooff + (havedwarf ? dwarfinfosz : 0);
	lineoff = abbrevoff + (havedwarf ? dwarfabbrevsz : 0);
	stroff = lineoff + (havedwarf ? dwarflinesz : 0);
	shdroff = stroff + (havedwarf ? dwarfstrsz : 0);

	shdrs = malloc((size_t)nsec * Shdrsize);
	if(!shdrs){
		free(*symtabout);
		free(*strtabout);
		return -1;
	}
	putshdr(shdrs + 0 * Shdrsize, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0); /* SHN_UNDEF */
	putshdr(shdrs + 1 * Shdrsize, ShstrText, 1 /*SHT_PROGBITS*/, 6 /*ALLOC|EXECINSTR*/,
		textaddr, textoff, textsize, 0, 0, 16, 0);
	if(mem != NULL){
		int memi = 2;

		if(mem->rodatasz > 0){
			putshdr(shdrs + memi * Shdrsize, ShstrRodata, 1 /*SHT_PROGBITS*/, 2 /*ALLOC*/,
				mem->rodataaddr, mem->rodataoff, mem->rodatasz, 0, 0, 8, 0);
			memi++;
		}
		putshdr(shdrs + memi * Shdrsize, ShstrData, 1 /*SHT_PROGBITS*/, 3 /*WRITE|ALLOC*/,
			mem->dataaddr, mem->dataoff, mem->datasz, 0, 0, 8, 0);
		putshdr(shdrs + (memi+1) * Shdrsize, ShstrBss, 8 /*SHT_NOBITS*/, 3 /*WRITE|ALLOC*/,
			mem->bssaddr, mem->bssoff, mem->bsssz, 0, 0, 1, 0);
	}
	if(dyn != NULL){
		putshdr(shdrs + dynbase * Shdrsize, ShstrInterp, 1 /*SHT_PROGBITS*/, 2 /*ALLOC*/,
			dyn->interpaddr, dyn->interpoff, dyn->interplen, 0, 0, 1, 0);
		putshdr(shdrs + (dynbase+1) * Shdrsize, ShstrGotPlt, 1 /*SHT_PROGBITS*/, 3 /*WRITE|ALLOC*/,
			dyn->gotpltaddr, dyn->gotpltoff, dyn->gotpltsz, 0, 0, 8, 8);
		putshdr(shdrs + (dynbase+2) * Shdrsize, ShstrGot, 1 /*SHT_PROGBITS*/, 3 /*WRITE|ALLOC*/,
			dyn->gotaddr, dyn->gotoff, dyn->gotsz, 0, 0, 8, 8);
		putshdr(shdrs + (dynbase+3) * Shdrsize, ShstrDynsym, 11 /*SHT_DYNSYM*/, 2 /*ALLOC*/,
			dyn->dynsymaddr, dyn->dynsymoff, dyn->dynsymsz, (uint32_t)(dynbase+4) /*.dynstr*/, 1, 8, Symsize);
		putshdr(shdrs + (dynbase+4) * Shdrsize, ShstrDynstr, 3 /*SHT_STRTAB*/, 2 /*ALLOC*/,
			dyn->dynstraddr, dyn->dynstroff, dyn->dynstrsz, 0, 0, 1, 0);
		putshdr(shdrs + (dynbase+5) * Shdrsize, ShstrHash, 5 /*SHT_HASH*/, 2 /*ALLOC*/,
			dyn->hashaddr, dyn->hashoff, dyn->hashsz, (uint32_t)(dynbase+3) /*.dynsym*/, 0, 4, 4);
		putshdr(shdrs + (dynbase+6) * Shdrsize, ShstrRelaPlt, 4 /*SHT_RELA*/, 2 /*ALLOC*/,
			dyn->relapltaddr, dyn->relapltoff, dyn->relapltsz, (uint32_t)(dynbase+3), (uint32_t)(dynbase+1), 8, 24);
		putshdr(shdrs + (dynbase+7) * Shdrsize, ShstrRelaDyn, 4 /*SHT_RELA*/, 2 /*ALLOC*/,
			dyn->reladynaddr, dyn->reladynoff, dyn->reladynsz, (uint32_t)(dynbase+3), (uint32_t)(dynbase+2), 8, 24);
		putshdr(shdrs + (dynbase+8) * Shdrsize, ShstrDynamic, 6 /*SHT_DYNAMIC*/, 3 /*WRITE|ALLOC*/,
			dyn->dynamicaddr, dyn->dynamicoff, dyn->dynamicsz,
			(uint32_t)(dynbase+4) /*.dynstr*/, 0, 8, 16);
	}
	if(dyn == NULL && mem != NULL && mem->sdynsz > 0)
		putshdr(shdrs + dynbase * Shdrsize, ShstrDynamic, 6 /*SHT_DYNAMIC*/, 3 /*WRITE|ALLOC*/,
			mem->sdynaddr, mem->sdynoff, mem->sdynsz, 0, 0, 8, 16);
	if(havesyms){
		putshdr(shdrs + symbase * Shdrsize, ShstrSymtab, 2 /*SHT_SYMTAB*/, 0,
			0, (uint64_t)symtaboff, (uint64_t)*symtabsz, (uint32_t)(symbase+1) /*link: .strtab*/, 1 /*info: first GLOBAL*/, 8, Symsize);
		putshdr(shdrs + (symbase+1) * Shdrsize, ShstrStrtab, 3 /*SHT_STRTAB*/, 0,
			0, (uint64_t)strtaboff, (uint64_t)*strtabsz, 0, 0, 1, 0);
		shstrndx = symbase + 2;
	}else
		shstrndx = symbase;
	putshdr(shdrs + shstrndx * Shdrsize, ShstrShstrtab, 3 /*SHT_STRTAB*/, 0,
		0, (uint64_t)shstrtaboff, ShstrtabSize, 0, 0, 1, 0);
	dwarfbase = shstrndx + 1;
	if(havedwarf){
		putshdr(shdrs + (dwarfbase + 0) * Shdrsize, ShstrDebugInfo, 1 /*SHT_PROGBITS*/, 0,
			0, (uint64_t)infooff, (uint64_t)dwarfinfosz, 0, 0, 1, 0);
		putshdr(shdrs + (dwarfbase + 1) * Shdrsize, ShstrDebugAbbrev, 1, 0,
			0, (uint64_t)abbrevoff, (uint64_t)dwarfabbrevsz, 0, 0, 1, 0);
		putshdr(shdrs + (dwarfbase + 2) * Shdrsize, ShstrDebugLine, 1, 0,
			0, (uint64_t)lineoff, (uint64_t)dwarflinesz, 0, 0, 1, 0);
		putshdr(shdrs + (dwarfbase + 3) * Shdrsize, ShstrDebugStr, 1, 0,
			0, (uint64_t)stroff, (uint64_t)dwarfstrsz, 0, 0, 1, 0);
	}

	*shdrsout = shdrs;
	*trailersz = (shdroff - trailerstart) + (long)nsec * Shdrsize;
	*shdroffout = shdroff;
	*nsecout = nsec;
	*shstrndxout = shstrndx;
	return 0;
}

static int
writetrailer(int fd, const unsigned char *symtab, long symtabsz,
	const unsigned char *strtab, long strtabsz, const unsigned char *shdrs, int nsec,
	const unsigned char *dwarfinfo, long dwarfinfosz,
	const unsigned char *dwarfabbrev, long dwarfabbrevsz,
	const unsigned char *dwarfline, long dwarflinesz,
	const unsigned char *dwarfstr, long dwarfstrsz)
{
	if(symtabsz > 0 && !writeall(fd, (unsigned char *)symtab, symtabsz))
		return 0;
	if(strtabsz > 0 && !writeall(fd, (unsigned char *)strtab, strtabsz))
		return 0;
	if(!writeall(fd, (unsigned char *)shstrtabdata, ShstrtabSize))
		return 0;
	if(dwarfinfo != NULL &&
	   !(writeall(fd, (unsigned char *)dwarfinfo, dwarfinfosz) &&
	     writeall(fd, (unsigned char *)dwarfabbrev, dwarfabbrevsz) &&
	     writeall(fd, (unsigned char *)dwarfline, dwarflinesz) &&
	     writeall(fd, (unsigned char *)dwarfstr, dwarfstrsz)))
		return 0;
	return writeall(fd, (unsigned char *)shdrs, (long)nsec * Shdrsize);
}

int
elf64writesyms(char *path, unsigned char *code, long codelen, long entryoff,
	unsigned char *rodata, long rodatalen,
	unsigned char *data, long datalen, long initsz, long bsslen,
	const Elf64Sym *syms, int nsyms,
	const unsigned char *dwarfinfo, long dwarfinfosz,
	const unsigned char *dwarfabbrev, long dwarfabbrevsz,
	const unsigned char *dwarfline, long dwarflinesz,
	const unsigned char *dwarfstr, long dwarfstrsz, int machine)
{
	unsigned char ehdr[Ehdrsize], phdr[7][Phdrsize];
	unsigned char zero[Pagesize];
	unsigned char *symtab, *strtab, *shdrs;
	long symtabsz, strtabsz, trailersz, trailerstart, shdroff;
	int nphdr, ndwarfsec, nsec, shstrndx, pi, b;
	uint64_t hdrsz, codefilesz, entry, rodataoff, dataoff, pad, pad2, memsz;
	uint64_t rodataaddr, dataaddr;
	int hasrodata, hasrw;
	DataTrailer mem, *memp;
	int fd, ok;

	/*
	 * `initsz` is the PROGBITS `.data` size. BSS is NOT in `data[]`:
	 * it extends the RW LOAD past `datalen` (p_filesz) to
	 * `datalen + bsslen` (p_memsz). The loader supplies the zeros.
	 * Optional `.rodata` is a separate R PT_LOAD between RX and RW.
	 */
	if(rodatalen < 0 || (rodatalen > 0 && rodata == NULL))
		return -1;
	hasrodata = rodatalen > 0;
	hasrw = datalen > 0 || bsslen > 0;
	/* elf64pie without an interpreter: a static PIE, which relocates
	 * itself before anything else runs */
	b = elf64pie ? 1 : 0;
	nphdr = 2 + (hasrodata ? 1 : 0) + (hasrw ? 1 : 0) + (elf64tlsmemsz > 0 ? 1 : 0) + b +
		(elf64staticdynsz > 0 ? 1 : 0);
	if(elf64tlsmemsz > 0 && !hasrw)
		return -1;
	hdrsz = elf64hdrsize(hasrw, hasrodata);
	codefilesz = hdrsz + codelen;
	entry = elf64base + hdrsz + entryoff;
	elf64seglayout(codefilesz, rodatalen, hasrw, &rodataaddr, &dataaddr);
	rodataoff = 0;
	dataoff = 0;
	pad = 0;
	pad2 = 0;
	trailerstart = (long)codefilesz;
	memp = NULL;
	memset(&mem, 0, sizeof mem);
	memsz = (uint64_t)datalen + (uint64_t)bsslen;
	if(hasrodata || hasrw){
		if(initsz < 0 || bsslen < 0 || initsz > datalen)
			return -1;
		if(hasrodata){
			rodataoff = roundup(codefilesz, Pagesize);
			pad = rodataoff - codefilesz;
			mem.rodataoff = rodataoff;
			mem.rodataaddr = rodataaddr;
			mem.rodatasz = (uint64_t)rodatalen;
			trailerstart = (long)(rodataoff + (uint64_t)rodatalen);
			if(hasrw){
				dataoff = roundup(rodataoff + (uint64_t)rodatalen, Pagesize);
				pad2 = dataoff - (rodataoff + (uint64_t)rodatalen);
			}
		}else{
			dataoff = roundup(codefilesz, Pagesize);
			pad = dataoff - codefilesz;
		}
		if(hasrw){
			trailerstart = (long)(dataoff + (uint64_t)datalen);
			mem.dataoff = dataoff;
			mem.dataaddr = dataaddr;
			mem.datasz = (uint64_t)initsz;
			mem.bssoff = dataoff + (uint64_t)datalen;
			mem.bssaddr = dataaddr + (uint64_t)datalen;
			mem.bsssz = (uint64_t)bsslen;
			if(elf64staticdynsz > 0){
				mem.sdynoff = dataoff + (uint64_t)elf64staticdynoff;
				mem.sdynaddr = dataaddr + (uint64_t)elf64staticdynoff;
				mem.sdynsz = (uint64_t)elf64staticdynsz;
			}
		}
		memp = &mem;
	}

	if(buildtrailer(syms, nsyms, trailerstart, elf64base + hdrsz, hdrsz, (uint64_t)codelen, memp, NULL,
		dwarfinfo, dwarfinfosz, dwarfabbrev, dwarfabbrevsz, dwarfline, dwarflinesz, dwarfstr, dwarfstrsz,
		&symtab, &symtabsz, &strtab, &strtabsz, &shdrs, &trailersz, &ndwarfsec, &shdroff,
		&nsec, &shstrndx) != 0)
		return -1;

	memset(ehdr, 0, sizeof ehdr);
	ehdr[0] = 0x7f; ehdr[1] = 'E'; ehdr[2] = 'L'; ehdr[3] = 'F';
	ehdr[4] = 2; ehdr[5] = 1; ehdr[6] = 1; ehdr[7] = 0;
	put16(ehdr+16, elf64pie ? 3 : 2);	/* ET_DYN / ET_EXEC */
	put16(ehdr+18, (unsigned)machine);
	put32(ehdr+20, 1);
	put64(ehdr+24, entry);
	put64(ehdr+32, Ehdrsize);
	put64(ehdr+40, (uint64_t)shdroff); /* e_shoff */
	put32(ehdr+48, 0);
	put16(ehdr+52, Ehdrsize);
	put16(ehdr+54, Phdrsize);
	put16(ehdr+56, nphdr);
	put16(ehdr+58, Shdrsize);	/* e_shentsize */
	put16(ehdr+60, (unsigned)nsec);	/* e_shnum */
	put16(ehdr+62, (unsigned)shstrndx);	/* e_shstrndx */

	if(b)
		putphdrphdr(phdr[0], nphdr);
	memset(phdr[b], 0, Phdrsize);
	put32(phdr[b]+0, 1);
	put32(phdr[b]+4, 5);
	put64(phdr[b]+8, 0);
	put64(phdr[b]+16, elf64base);
	put64(phdr[b]+24, elf64base);
	put64(phdr[b]+32, codefilesz);
	put64(phdr[b]+40, codefilesz);
	put64(phdr[b]+48, Pagesize);

	pi = b + 1;
	if(hasrodata){
		memset(phdr[pi], 0, Phdrsize);
		put32(phdr[pi]+0, 1);
		put32(phdr[pi]+4, 4);			/* PF_R */
		put64(phdr[pi]+8, rodataoff);
		put64(phdr[pi]+16, rodataaddr);
		put64(phdr[pi]+24, rodataaddr);
		put64(phdr[pi]+32, (uint64_t)rodatalen);
		put64(phdr[pi]+40, (uint64_t)rodatalen);
		put64(phdr[pi]+48, Pagesize);
		pi++;
	}
	if(hasrw){
		memset(phdr[pi], 0, Phdrsize);
		put32(phdr[pi]+0, 1);
		put32(phdr[pi]+4, 6);
		put64(phdr[pi]+8, dataoff);
		put64(phdr[pi]+16, dataaddr);
		put64(phdr[pi]+24, dataaddr);
		put64(phdr[pi]+32, (uint64_t)datalen);	/* p_filesz: no BSS zeros */
		put64(phdr[pi]+40, memsz);		/* p_memsz: +BSS */
		put64(phdr[pi]+48, Pagesize);
		pi++;
	}
	if(elf64tlsmemsz > 0)
		puttlsphdr(phdr[pi++], dataoff, dataaddr);
	if(elf64staticdynsz > 0){
		memset(phdr[pi], 0, Phdrsize);
		put32(phdr[pi]+0, 2);			/* PT_DYNAMIC */
		put32(phdr[pi]+4, 6);			/* PF_R|PF_W */
		put64(phdr[pi]+8, dataoff + (uint64_t)elf64staticdynoff);
		put64(phdr[pi]+16, dataaddr + (uint64_t)elf64staticdynoff);
		put64(phdr[pi]+24, dataaddr + (uint64_t)elf64staticdynoff);
		put64(phdr[pi]+32, (uint64_t)elf64staticdynsz);
		put64(phdr[pi]+40, (uint64_t)elf64staticdynsz);
		put64(phdr[pi]+48, 8);
		pi++;
	}
	memset(phdr[pi], 0, Phdrsize);
	put32(phdr[pi]+0, 0x6474e551); /* PT_GNU_STACK */
	put32(phdr[pi]+4, 6);          /* PF_R|PF_W */
	put64(phdr[pi]+48, 16);

	fd = open(path, O_WRONLY|O_CREAT|O_TRUNC, 0755);
	if(fd < 0){
		free(symtab); free(strtab); free(shdrs);
		return -1;
	}

	ok = 0;
	if(write(fd, ehdr, sizeof ehdr) == sizeof ehdr){
		ok = 1;
		for(pi = 0; pi < nphdr; pi++)
			ok = ok && write(fd, phdr[pi], Phdrsize) == Phdrsize;
		ok = ok && writeall(fd, code, codelen);
		if(ok && (hasrodata || hasrw)){
			memset(zero, 0, sizeof zero);
			ok = pad <= sizeof zero && writeall(fd, zero, pad);
			if(ok && hasrodata)
				ok = writeall(fd, rodata, rodatalen);
			if(ok && hasrw){
				if(hasrodata)
					ok = pad2 <= sizeof zero && writeall(fd, zero, pad2);
				if(ok && datalen > 0)
					ok = writeall(fd, data, datalen);
			}
		}
		ok = ok && writetrailer(fd, symtab, symtabsz, strtab, strtabsz, shdrs, nsec,
			dwarfinfo, dwarfinfosz, dwarfabbrev, dwarfabbrevsz, dwarfline, dwarflinesz, dwarfstr, dwarfstrsz);
	}

	free(symtab); free(strtab); free(shdrs);
	if(close(fd) != 0)
		return -1;
	return ok ? 0 : -1;
}

long
elf64hdrsizedyn(char *interp, int hasrodata)
{
	/* interp nil: a shared object - no PT_INTERP, no path string */
	return Ehdrsize + (long)Phdrsize*((hasrodata ? 7 : 6) + (elf64tlsmemsz > 0 ? 1 : 0) +
		(elf64pie ? 1 : 0) - (interp == NULL ? 1 : 0)) +
		(interp == NULL ? 0 : (long)strlen(interp) + 1);
}

int
elf64writedyn(char *path, unsigned char *code, long codelen, long entryoff,
	unsigned char *rodata, long rodatalen,
	unsigned char *data, long datalen, long dynoff, char *interp, int machine)
{
	unsigned char ehdr[Ehdrsize], phdr[9][Phdrsize];
	unsigned char zero[Pagesize];
	uint64_t hdrsz, interpoff, interplen, codefilesz, entry;
	uint64_t rodataoff, dataoff, pad, pad2, rodataaddr, dataaddr;
	uint64_t dynsz, relrooff, relrosz, off;
	int foundgot, hasrodata, nphdr, pi, b;
	int fd, ok;

	if(rodatalen < 0 || (rodatalen > 0 && rodata == NULL))
		return -1;
	hasrodata = rodatalen > 0;
	b = elf64pie ? 1 : 0;
	nphdr = (hasrodata ? 7 : 6) + (elf64tlsmemsz > 0 ? 1 : 0) + b;
	interplen = strlen(interp) + 1;
	hdrsz = elf64hdrsizedyn(interp, hasrodata);
	interpoff = hdrsz - interplen;
	codefilesz = hdrsz + codelen;
	entry = elf64base + hdrsz + entryoff;
	elf64seglayout(codefilesz, rodatalen, 1, &rodataaddr, &dataaddr);
	pad = 0;
	pad2 = 0;
	rodataoff = 0;
	if(hasrodata){
		rodataoff = roundup(codefilesz, Pagesize);
		pad = rodataoff - codefilesz;
		dataoff = roundup(rodataoff + (uint64_t)rodatalen, Pagesize);
		pad2 = dataoff - (rodataoff + (uint64_t)rodatalen);
	}else{
		dataoff = roundup(codefilesz, Pagesize);
		pad = dataoff - codefilesz;
	}
	dynsz = 0;
	for(off = (uint64_t)dynoff; off + 16 <= (uint64_t)datalen; off += 16){
		uint64_t tag = get64(data + off);

		if(tag == 0){
			dynsz = off + 16 - (uint64_t)dynoff;
			break;
		}
	}
	foundgot = 0;
	relrooff = 0;
	for(off = (uint64_t)dynoff; off + 16 <= (uint64_t)datalen; off += 16){
		uint64_t tag = get64(data + off);

		if(tag == 0)
			break;
		if(tag == 3){ /* DT_PLTGOT */
			uint64_t addr = get64(data + off + 8);
			if(addr < dataaddr || addr - dataaddr > (uint64_t)datalen)
				return -1;
			relrooff = addr - dataaddr;
			foundgot = 1;
			break;
		}
	}
	if(dynsz == 0 || !foundgot)
		return -1;
	relrosz = (uint64_t)datalen - relrooff;

	memset(ehdr, 0, sizeof ehdr);
	ehdr[0] = 0x7f; ehdr[1] = 'E'; ehdr[2] = 'L'; ehdr[3] = 'F';
	ehdr[4] = 2;			/* EI_CLASS: ELFCLASS64 */
	ehdr[5] = 1;			/* EI_DATA: ELFDATA2LSB */
	ehdr[6] = 1;			/* EI_VERSION: EV_CURRENT */
	ehdr[7] = 0;			/* EI_OSABI: ELFOSABI_SYSV */
	put16(ehdr+16, elf64pie ? 3 : 2);	/* e_type: ET_DYN / ET_EXEC - a real
					 * dynamically-linked "-no-pie" executable
					 * is exactly ET_EXEC (elf64.h's own note) */
	put16(ehdr+18, (unsigned)machine);	/* e_machine */
	put32(ehdr+20, 1);		/* e_version */
	put64(ehdr+24, entry);		/* e_entry: _start, not main - see elf64.h */
	put64(ehdr+32, Ehdrsize);	/* e_phoff */
	put64(ehdr+40, 0);		/* e_shoff: no section headers */
	put32(ehdr+48, 0);		/* e_flags */
	put16(ehdr+52, Ehdrsize);	/* e_ehsize */
	put16(ehdr+54, Phdrsize);	/* e_phentsize */
	put16(ehdr+56, nphdr);		/* e_phnum */
	put16(ehdr+58, 0);		/* e_shentsize */
	put16(ehdr+60, 0);		/* e_shnum */
	put16(ehdr+62, 0);		/* e_shstrndx */

	/* PT_INTERP: tells the kernel which real program to load and run
	 * FIRST (the real dynamic linker) - it, not this file's own
	 * e_entry directly, is what the kernel actually execve()s; ld.so
	 * then maps THIS file itself (per its own PT_LOAD/PT_DYNAMIC) and
	 * jumps to e_entry once every dynamic symbol is resolved. */
	if(b)
		putphdrphdr(phdr[0], nphdr);
	memset(phdr[b], 0, Phdrsize);
	put32(phdr[b]+0, 3);			/* p_type: PT_INTERP */
	put32(phdr[b]+4, 4);			/* p_flags: PF_R */
	put64(phdr[b]+8, interpoff);		/* p_offset */
	put64(phdr[b]+16, elf64base+interpoff);/* p_vaddr */
	put64(phdr[b]+24, elf64base+interpoff);/* p_paddr */
	put64(phdr[b]+32, interplen);		/* p_filesz */
	put64(phdr[b]+40, interplen);		/* p_memsz */
	put64(phdr[b]+48, 1);			/* p_align */

	memset(phdr[b+1], 0, Phdrsize);
	put32(phdr[b+1]+0, 1);		/* p_type: PT_LOAD */
	put32(phdr[b+1]+4, 5);		/* p_flags: PF_R|PF_X */
	put64(phdr[b+1]+8, 0);		/* p_offset: whole file from byte 0 */
	put64(phdr[b+1]+16, elf64base);	/* p_vaddr */
	put64(phdr[b+1]+24, elf64base);	/* p_paddr */
	put64(phdr[b+1]+32, codefilesz);	/* p_filesz */
	put64(phdr[b+1]+40, codefilesz);	/* p_memsz */
	put64(phdr[b+1]+48, Pagesize);	/* p_align */

	pi = b + 2;
	if(hasrodata){
		memset(phdr[pi], 0, Phdrsize);
		put32(phdr[pi]+0, 1);			/* p_type: PT_LOAD */
		put32(phdr[pi]+4, 4);			/* p_flags: PF_R */
		put64(phdr[pi]+8, rodataoff);
		put64(phdr[pi]+16, rodataaddr);
		put64(phdr[pi]+24, rodataaddr);
		put64(phdr[pi]+32, (uint64_t)rodatalen);
		put64(phdr[pi]+40, (uint64_t)rodatalen);
		put64(phdr[pi]+48, Pagesize);
		pi++;
	}

	memset(phdr[pi], 0, Phdrsize);
	put32(phdr[pi]+0, 1);			/* p_type: PT_LOAD */
	put32(phdr[pi]+4, 6);			/* p_flags: PF_R|PF_W - the GOT
						 * inside `data` needs this: ld.so
						 * writes every resolved import
						 * address directly into it. */
	put64(phdr[pi]+8, dataoff);		/* p_offset */
	put64(phdr[pi]+16, dataaddr);		/* p_vaddr */
	put64(phdr[pi]+24, dataaddr);		/* p_paddr */
	put64(phdr[pi]+32, datalen);		/* p_filesz */
	put64(phdr[pi]+40, datalen);		/* p_memsz */
	put64(phdr[pi]+48, Pagesize);		/* p_align */
	pi++;

	/* PT_DYNAMIC: the one real piece of information ld.so actually
	 * needs beyond the raw PT_LOAD mappings - everything else (which
	 * libraries to NEED, where .dynsym/.dynstr/.hash/.rela.plt/
	 * .rela.dyn live) hangs off the tagged array this points at
	 * (alef-ld's own note on the exact tags/order it writes there). */
	memset(phdr[pi], 0, Phdrsize);
	put32(phdr[pi]+0, 2);				/* p_type: PT_DYNAMIC */
	put32(phdr[pi]+4, 6);				/* p_flags: PF_R|PF_W */
	put64(phdr[pi]+8, dataoff+dynoff);		/* p_offset */
	put64(phdr[pi]+16, dataaddr+dynoff);		/* p_vaddr */
	put64(phdr[pi]+24, dataaddr+dynoff);		/* p_paddr */
	put64(phdr[pi]+32, dynsz);		/* p_filesz */
	put64(phdr[pi]+40, dynsz);		/* p_memsz */
	put64(phdr[pi]+48, 8);				/* p_align */
	pi++;

	memset(phdr[pi], 0, Phdrsize);
	put32(phdr[pi]+0, 0x6474e552); /* PT_GNU_RELRO */
	put32(phdr[pi]+4, 4);          /* PF_R after relocation */
	put64(phdr[pi]+8, dataoff+relrooff);
	put64(phdr[pi]+16, dataaddr+relrooff);
	put64(phdr[pi]+24, dataaddr+relrooff);
	put64(phdr[pi]+32, relrosz);
	put64(phdr[pi]+40, relrosz);
	put64(phdr[pi]+48, 1);
	pi++;

	memset(phdr[pi], 0, Phdrsize);
	put32(phdr[pi]+0, 0x6474e551); /* PT_GNU_STACK */
	put32(phdr[pi]+4, 6);          /* PF_R|PF_W, not executable */
	put64(phdr[pi]+48, 16);

	fd = open(path, O_WRONLY|O_CREAT|O_TRUNC, 0755);
	if(fd < 0)
		return -1;

	ok = 0;
	if(write(fd, ehdr, sizeof ehdr) == sizeof ehdr){
		ok = 1;
		for(pi = 0; pi < nphdr; pi++)
			ok = ok && write(fd, phdr[pi], Phdrsize) == Phdrsize;
		ok = ok && writeall(fd, (unsigned char*)interp, interplen) &&
			writeall(fd, code, codelen);
		if(ok){
			memset(zero, 0, sizeof zero);
			ok = pad <= sizeof zero && writeall(fd, zero, pad);
			if(ok && hasrodata){
				ok = writeall(fd, rodata, rodatalen) &&
					pad2 <= sizeof zero && writeall(fd, zero, pad2);
			}
			ok = ok && writeall(fd, data, datalen);
		}
	}

	if(close(fd) != 0)
		return -1;
	return ok ? 0 : -1;
}

/*
 * elf64writedynsyms(): elf64writedyn() plus the same debug-symbol
 * trailer elf64writesyms() appends - see that function's own note and
 * buildtrailer()'s above. `code`'s own load address for the .text
 * section header is `elf64base + hdrsz` here too (elf64writedyn()'s
 * own `entry` computation, unchanged) - alef-ld's own function offsets
 * (Globalsym.addr, already resolved to real final addresses by the
 * time it calls this) are exactly `syms[i].value` here, no further
 * translation needed.
 */
int
elf64writedynsyms(char *path, unsigned char *code, long codelen, long entryoff,
	unsigned char *rodata, long rodatalen,
	unsigned char *data, long datalen, long initsz, long bsslen,
	long dynoff, char *interp,
	const Elf64Sym *syms, int nsyms,
	const unsigned char *dwarfinfo, long dwarfinfosz,
	const unsigned char *dwarfabbrev, long dwarfabbrevsz,
	const unsigned char *dwarfline, long dwarflinesz,
	const unsigned char *dwarfstr, long dwarfstrsz, int machine)
{
	unsigned char ehdr[Ehdrsize], phdr[9][Phdrsize];
	unsigned char zero[Pagesize];
	unsigned char *symtab, *strtab, *shdrs;
	long symtabsz, strtabsz, trailersz, trailerstart, shdroff;
	int ndwarfsec, nsec, shstrndx, hasrodata, nphdr, pi, b, ci;
	uint64_t hdrsz, interpoff, interplen, codefilesz, entry;
	uint64_t rodataoff, dataoff, pad, pad2, memsz, rodataaddr, dataaddr;
	DynTrailer dyn;
	DataTrailer mem;
	int fd, ok;

	/*
	 * Layout: optional page-aligned .rodata, then
	 * [.data initsz][pad][.dyn…] file-backed through `datalen`,
	 * then BSS of `bsslen` only in p_memsz. `initsz` is `.data` sh_size
	 * (finiend from the linker); BSS VMA starts at dataaddr+datalen.
	 */
	if(rodatalen < 0 || (rodatalen > 0 && rodata == NULL))
		return -1;
	hasrodata = rodatalen > 0;
	b = elf64pie ? 1 : 0;
	nphdr = (hasrodata ? 7 : 6) + (elf64tlsmemsz > 0 ? 1 : 0) + b - (interp == NULL ? 1 : 0);
	/* interp nil: a shared object, loaded by ld.so itself */
	ci = b + (interp != NULL ? 1 : 0);
	interplen = interp != NULL ? strlen(interp) + 1 : 0;
	hdrsz = elf64hdrsizedyn(interp, hasrodata);
	interpoff = hdrsz - interplen;
	codefilesz = hdrsz + codelen;
	entry = elf64base + hdrsz + entryoff;
	elf64seglayout(codefilesz, rodatalen, 1, &rodataaddr, &dataaddr);
	pad = 0;
	pad2 = 0;
	rodataoff = 0;
	memset(&mem, 0, sizeof mem);
	if(hasrodata){
		rodataoff = roundup(codefilesz, Pagesize);
		pad = rodataoff - codefilesz;
		dataoff = roundup(rodataoff + (uint64_t)rodatalen, Pagesize);
		pad2 = dataoff - (rodataoff + (uint64_t)rodatalen);
		mem.rodataoff = rodataoff;
		mem.rodataaddr = rodataaddr;
		mem.rodatasz = (uint64_t)rodatalen;
	}else{
		dataoff = roundup(codefilesz, Pagesize);
		pad = dataoff - codefilesz;
	}
	trailerstart = (long)(dataoff + (uint64_t)datalen);
	if(initsz < 0 || bsslen < 0 || initsz > dynoff || dynoff > datalen)
		return -1;
	memsz = (uint64_t)datalen + (uint64_t)bsslen;
	mem.dataoff = dataoff;
	mem.dataaddr = dataaddr;
	mem.datasz = (uint64_t)initsz;
	mem.bssoff = dataoff + (uint64_t)datalen;
	mem.bssaddr = dataaddr + (uint64_t)datalen;
	mem.bsssz = (uint64_t)bsslen;
	if(builddynlayout(&dyn, data, datalen, dynoff, dataoff, dataaddr, interpoff, interplen) != 0)
		return -1;

	if(buildtrailer(syms, nsyms, trailerstart, elf64base + hdrsz, hdrsz, (uint64_t)codelen, &mem, &dyn,
		dwarfinfo, dwarfinfosz, dwarfabbrev, dwarfabbrevsz, dwarfline, dwarflinesz, dwarfstr, dwarfstrsz,
		&symtab, &symtabsz, &strtab, &strtabsz, &shdrs, &trailersz, &ndwarfsec, &shdroff,
		&nsec, &shstrndx) != 0)
		return -1;

	memset(ehdr, 0, sizeof ehdr);
	ehdr[0] = 0x7f; ehdr[1] = 'E'; ehdr[2] = 'L'; ehdr[3] = 'F';
	ehdr[4] = 2; ehdr[5] = 1; ehdr[6] = 1; ehdr[7] = 0;
	put16(ehdr+16, elf64pie ? 3 : 2);	/* ET_DYN / ET_EXEC */
	put16(ehdr+18, (unsigned)machine);
	put32(ehdr+20, 1);
	put64(ehdr+24, entry);
	put64(ehdr+32, Ehdrsize);
	put64(ehdr+40, (uint64_t)shdroff); /* e_shoff */
	put32(ehdr+48, 0);
	put16(ehdr+52, Ehdrsize);
	put16(ehdr+54, Phdrsize);
	put16(ehdr+56, nphdr);
	put16(ehdr+58, Shdrsize);	/* e_shentsize */
	put16(ehdr+60, (unsigned)nsec);	/* e_shnum */
	put16(ehdr+62, (unsigned)shstrndx);	/* e_shstrndx */

	if(b)
		putphdrphdr(phdr[0], nphdr);
	if(interp != NULL){
		memset(phdr[b], 0, Phdrsize);
		put32(phdr[b]+0, 3);
		put32(phdr[b]+4, 4);
		put64(phdr[b]+8, interpoff);
		put64(phdr[b]+16, elf64base+interpoff);
		put64(phdr[b]+24, elf64base+interpoff);
		put64(phdr[b]+32, interplen);
		put64(phdr[b]+40, interplen);
		put64(phdr[b]+48, 1);
	}

	memset(phdr[ci], 0, Phdrsize);
	put32(phdr[ci]+0, 1);
	put32(phdr[ci]+4, 5);
	put64(phdr[ci]+8, 0);
	put64(phdr[ci]+16, elf64base);
	put64(phdr[ci]+24, elf64base);
	put64(phdr[ci]+32, codefilesz);
	put64(phdr[ci]+40, codefilesz);
	put64(phdr[ci]+48, Pagesize);

	pi = ci + 1;
	if(hasrodata){
		memset(phdr[pi], 0, Phdrsize);
		put32(phdr[pi]+0, 1);
		put32(phdr[pi]+4, 4);			/* PF_R */
		put64(phdr[pi]+8, rodataoff);
		put64(phdr[pi]+16, rodataaddr);
		put64(phdr[pi]+24, rodataaddr);
		put64(phdr[pi]+32, (uint64_t)rodatalen);
		put64(phdr[pi]+40, (uint64_t)rodatalen);
		put64(phdr[pi]+48, Pagesize);
		pi++;
	}

	memset(phdr[pi], 0, Phdrsize);
	put32(phdr[pi]+0, 1);
	put32(phdr[pi]+4, 6);
	put64(phdr[pi]+8, dataoff);
	put64(phdr[pi]+16, dataaddr);
	put64(phdr[pi]+24, dataaddr);
	put64(phdr[pi]+32, (uint64_t)datalen);	/* p_filesz */
	put64(phdr[pi]+40, memsz);		/* p_memsz includes BSS */
	put64(phdr[pi]+48, Pagesize);
	pi++;

	memset(phdr[pi], 0, Phdrsize);
	put32(phdr[pi]+0, 2);
	put32(phdr[pi]+4, 6);
	put64(phdr[pi]+8, dataoff+dynoff);
	put64(phdr[pi]+16, dataaddr+dynoff);
	put64(phdr[pi]+24, dataaddr+dynoff);
	put64(phdr[pi]+32, dyn.dynamicsz);
	put64(phdr[pi]+40, dyn.dynamicsz);
	put64(phdr[pi]+48, 8);
	pi++;

	memset(phdr[pi], 0, Phdrsize);
	put32(phdr[pi]+0, elf64lazy ? 0 : 0x6474e552); /* PT_GNU_RELRO, or PT_NULL */
	put32(phdr[pi]+4, 4);          /* PF_R after relocation */
	put64(phdr[pi]+8, dyn.gotpltoff);
	put64(phdr[pi]+16, dyn.gotpltaddr);
	put64(phdr[pi]+24, dyn.gotpltaddr);
	put64(phdr[pi]+32, datalen - (dyn.gotpltaddr - dataaddr));
	put64(phdr[pi]+40, datalen - (dyn.gotpltaddr - dataaddr));
	put64(phdr[pi]+48, 1);
	pi++;

	if(elf64tlsmemsz > 0)
		puttlsphdr(phdr[pi++], dataoff, dataaddr);

	memset(phdr[pi], 0, Phdrsize);
	put32(phdr[pi]+0, 0x6474e551); /* PT_GNU_STACK */
	put32(phdr[pi]+4, 6);          /* PF_R|PF_W, not executable */
	put64(phdr[pi]+48, 16);

	fd = open(path, O_WRONLY|O_CREAT|O_TRUNC, 0755);
	if(fd < 0){
		free(symtab); free(strtab); free(shdrs);
		return -1;
	}

	ok = 0;
	if(write(fd, ehdr, sizeof ehdr) == sizeof ehdr){
		ok = 1;
		for(pi = 0; pi < nphdr; pi++)
			ok = ok && write(fd, phdr[pi], Phdrsize) == Phdrsize;
		ok = ok && (interp == NULL || writeall(fd, (unsigned char*)interp, interplen)) &&
			writeall(fd, code, codelen);
		if(ok){
			memset(zero, 0, sizeof zero);
			ok = pad <= sizeof zero && writeall(fd, zero, pad);
			if(ok && hasrodata){
				ok = writeall(fd, rodata, rodatalen) &&
					pad2 <= sizeof zero && writeall(fd, zero, pad2);
			}
			ok = ok && writeall(fd, data, datalen) &&
				writetrailer(fd, symtab, symtabsz, strtab, strtabsz, shdrs, nsec,
					dwarfinfo, dwarfinfosz, dwarfabbrev, dwarfabbrevsz, dwarfline, dwarflinesz, dwarfstr, dwarfstrsz);
		}
	}

	free(symtab); free(strtab); free(shdrs);
	if(close(fd) != 0)
		return -1;
	return ok ? 0 : -1;
}
