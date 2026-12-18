/* ELF64 little-endian x86-64 ET_REL input, translated to the linker's
 * section/symbol/relocation model. No external linker or converter is used.
 * Reject unsupported semantics rather than silently dropping live data. */
#ifdef ALEF_FEATURE_ELF
static uint64_t
elfobjnum(const unsigned char *p, int bytes)
{
	uint64_t v = 0;
	int i;
	for(i = 0; i < bytes; i++)
		v |= (uint64_t)p[i] << (8*i);
	return v;
}

static void
elfobjrange(Objfile *f, uint64_t off, uint64_t size, long n)
{
	if(off > (uint64_t)n || size > (uint64_t)n - off)
		fatal("'%s': truncated ELF object", f->name);
}

static long
objalign(long size, long alignment)
{
	if(alignment < 1) alignment = 1;
	if(size < 0 || size > LONG_MAX - alignment)
		fatal("object section size overflow");
	return (size + alignment - 1) & ~(alignment - 1);
}

static void
readelfobj(Objfile *f, unsigned char *buf, long n)
{
	unsigned char *sh, *h, *symtab = NULL, *strings = NULL, *shstrings;
	const char *sectionname;
	uint64_t shstrsize;
	unsigned char *parts[8];
	uint64_t shoff, off, size, flags, alignment, value, info, pos;
	long lengths[8] = {0}, *bases;
	int *sections, *symmap;
	Obj6Sym *names;
	int nsh, entsize, nsym = 0, strsize = 0, symsection = -1;
	int i, j, k, section, type, ndx, binding, width;
	long addend;

	if(n < 64 || buf[4] != 2 || buf[5] != 1 || buf[6] != 1 ||
	   elfobjnum(buf+16, 2) != 1 || elfobjnum(buf+18, 2) != 62 ||
	   elfobjnum(buf+20, 4) != 1)
		fatal("'%s': expected an ELF64 little-endian x86-64 relocatable object", f->name);
	shoff = elfobjnum(buf+40, 8);
	entsize = (int)elfobjnum(buf+58, 2);
	nsh = (int)elfobjnum(buf+60, 2);
	if(entsize != 64 || nsh == 0)
		fatal("'%s': unsupported ELF section table", f->name);
	elfobjrange(f, shoff, (uint64_t)nsh * 64, n);
	sh = buf + shoff;
	j = (int)elfobjnum(buf+62, 2);
	if(j <= 0 || j >= nsh || elfobjnum(sh+64*j+4, 4) != 3)
		fatal("'%s': invalid ELF section name table", f->name);
	off = elfobjnum(sh+64*j+24, 8);
	shstrsize = elfobjnum(sh+64*j+32, 8);
	elfobjrange(f, off, shstrsize, n);
	shstrings = buf + off;
	sections = xmalloc(nsh * sizeof *sections);
	bases = xmalloc(nsh * sizeof *bases);
	for(i = 0; i < nsh; i++){
		h = sh + 64*i;
		off = elfobjnum(h, 4);
		if(off >= shstrsize || !memchr(shstrings+off, 0, (size_t)(shstrsize-off)))
			fatal("'%s': invalid ELF section name", f->name);
		sectionname = (const char *)shstrings + off;
		type = (int)elfobjnum(h+4, 4);
		flags = elfobjnum(h+8, 8);
		off = elfobjnum(h+24, 8);
		size = elfobjnum(h+32, 8);
		alignment = elfobjnum(h+48, 8);
		sections[i] = -1;
		bases[i] = 0;
		if(type != 8) elfobjrange(f, off, size, n); /* SHT_NOBITS */
		if(type == 2){ /* SHT_SYMTAB */
			if(symtab || elfobjnum(h+56, 8) != 24 || size % 24 || size/24 > INT_MAX)
				fatal("'%s': unsupported ELF symbol table", f->name);
			j = (int)elfobjnum(h+40, 4);
			if(j <= 0 || j >= nsh || elfobjnum(sh+64*j+4, 4) != 3)
				fatal("'%s': invalid ELF symbol string table", f->name);
			symtab = buf + off;
			nsym = (int)(size/24);
			symsection = i;
			off = elfobjnum(sh+64*j+24, 8);
			size = elfobjnum(sh+64*j+32, 8);
			elfobjrange(f, off, size, n);
			if(size > INT_MAX) fatal("'%s': ELF string table too large", f->name);
			strings = buf + off;
			strsize = (int)size;
		}
		if((flags & 4) && strcmp(sectionname, ".note.GNU-stack") == 0)
			fatal("'%s': executable-stack ELF objects are unsupported", f->name);
		if(!(flags & 2)) continue; /* SHF_ALLOC */
		if((flags & 5) == 5)
			fatal("'%s': writable executable ELF sections are unsupported", f->name);
		/* Notes contain metadata, not program symbols or instructions. */
		if(type == 7) continue;
		if((type == 14 && strcmp(sectionname, ".init_array") != 0) ||
		   (type == 15 && strcmp(sectionname, ".fini_array") != 0) ||
		   strncmp(sectionname, ".ctors", 6) == 0 || strncmp(sectionname, ".dtors", 6) == 0)
			fatal("'%s': unsupported ELF constructor section '%s'", f->name, sectionname);
		if(flags & (0x400 | 0x200 | 0x800 | 0x80)) /* TLS, GROUP, COMPRESSED, LINK_ORDER */
			fatal("'%s': unsupported ELF section flags 0x%llx", f->name, (unsigned long long)flags);
		if(alignment == 0) alignment = 1;
		if(alignment > 4096 || (alignment & (alignment-1)))
			fatal("'%s': unsupported ELF section alignment %llu", f->name, (unsigned long long)alignment);
		if(size > LONG_MAX) fatal("'%s': ELF section too large", f->name);
		if(type == 8 && (flags & 1) && !(flags & 4)) section = Obj6Bss;
		else if(type == 14) section = Obj6Init;
		else if(type == 15) section = Obj6Fini;
		/* SHT_PROGBITS; clang types .eh_frame SHT_X86_64_UNWIND
		 * (0x70000001) where gcc uses SHT_PROGBITS: the same bytes. */
		else if(type == 1 || type == 0x70000001)
			section = flags & 4 ? Obj6Code : flags & 1 ? Obj6Data : Obj6Rodata;
		else fatal("'%s': unsupported allocated ELF section type %d", f->name, type);
		if((section == Obj6Init || section == Obj6Fini) && (size % 8 || alignment > 8))
			fatal("'%s': invalid ELF constructor array", f->name);
		sections[i] = section;
		bases[i] = objalign(lengths[section], (long)alignment);
		if(size > (uint64_t)(LONG_MAX - bases[i])) fatal("'%s': ELF section size overflow", f->name);
		lengths[section] = bases[i] + (long)size;
		if(f->align[section] < (long)alignment) f->align[section] = (long)alignment;
	}
	if(!symtab) fatal("'%s': ELF object has no symbol table", f->name);
	for(i = 0; i < 8; i++){
		parts[i] = xmalloc(i != Obj6Bss && lengths[i] ? lengths[i] : 1);
		if(i != Obj6Bss) memset(parts[i], 0, (size_t)lengths[i]);
	}
	for(i = 0; i < nsh; i++)
		if(sections[i] >= 0 && sections[i] != Obj6Bss){
			h = sh + 64*i;
			memcpy(parts[sections[i]] + bases[i], buf + elfobjnum(h+24, 8), (size_t)elfobjnum(h+32, 8));
		}
	f->code = parts[Obj6Code]; f->codelen = lengths[Obj6Code];
	f->data = parts[Obj6Data]; f->datalen = lengths[Obj6Data];
	f->rodata = parts[Obj6Rodata]; f->rodatalen = lengths[Obj6Rodata];
	f->init = parts[Obj6Init]; f->initlen = lengths[Obj6Init];
	f->fini = parts[Obj6Fini]; f->finilen = lengths[Obj6Fini];
	f->bsslen = lengths[Obj6Bss]; free(parts[Obj6Bss]);
	free(parts[Obj6Tdata]); free(parts[Obj6Tbss]);
	f->filename = strdup(f->name);
	f->elfinput = 1;
	/* ELF has no PIC flag. checkpie() validates the actual relocations. */
	f->picmode = Obj6Pic;
	f->syms = xmalloc(nsym * sizeof *f->syms);
	names = xmalloc(nsym * sizeof *names);
	memset(names, 0, nsym * sizeof *names);
	symmap = xmalloc(nsym * sizeof *symmap);
	for(i = 0; i < nsym; i++){
		h = symtab + 24*i;
		off = elfobjnum(h, 4);
		ndx = (int)elfobjnum(h+6, 2);
		binding = h[4] >> 4;
		value = elfobjnum(h+8, 8);
		size = elfobjnum(h+16, 8);
		symmap[i] = -1;
		if(off >= (uint64_t)strsize || !memchr(strings+off, 0, strsize-(size_t)off))
			fatal("'%s': invalid ELF symbol name", f->name);
		if(binding == 0)
			snprintf(names[i].name, Obj6NameMax, "@elf.local.%d", i);
		else{
			if(strlen((char *)strings+off) >= Obj6NameMax)
				fatal("'%s': ELF symbol name too long: %s", f->name, strings+off);
			strcpy(names[i].name, (char *)strings+off);
		}
		if(ndx == 0) continue;
		if(ndx >= nsh || sections[ndx] < 0) continue;
		if(binding > 2 || (h[4] & 15) > 3 || (h[5] & 3) == 1)
			fatal("'%s': unsupported ELF symbol attributes for '%s'", f->name, names[i].name);
		if(value > elfobjnum(sh+64*ndx+32, 8) || size > elfobjnum(sh+64*ndx+32, 8)-value)
			fatal("'%s': ELF symbol outside its section", f->name);
		names[i].section = sections[ndx];
		names[i].offset = bases[ndx] + (long)value;
		names[i].size = (long)size;
		names[i].global = binding != 0;
		names[i].weak = binding == 2;
		names[i].visibility = (h[5]&3) == 2 ? Obj6Hidden : (h[5]&3) == 3 ? Obj6Protected : Obj6Default;
		symmap[i] = f->nsyms;
		f->syms[f->nsyms++] = names[i];
	}
	for(i = 0; i < nsh; i++){
		h = sh + 64*i;
		type = (int)elfobjnum(h+4, 4);
		if(type != 4 && type != 9) continue;
		j = (int)elfobjnum(h+44, 4);
		if(j <= 0 || j >= nsh) fatal("'%s': invalid ELF relocation target", f->name);
		if(sections[j] < 0) continue; /* debug metadata */
		size = elfobjnum(h+32, 8);
		if(type != 4 || elfobjnum(h+40, 4) != (uint64_t)symsection || elfobjnum(h+56, 8) != 24 || size % 24)
			fatal("'%s': unsupported ELF relocation table", f->name);
		off = elfobjnum(h+24, 8);
		if(size/24 > (uint64_t)(INT_MAX-f->nrelocs)) fatal("'%s': too many ELF relocations", f->name);
		f->relocs = realloc(f->relocs, (f->nrelocs + (size_t)size/24)*sizeof *f->relocs);
		if(size && !f->relocs) fatal("out of memory (ELF relocations)");
		for(pos = 0; pos < size; pos += 24){
			Obj6Reloc *r = &f->relocs[f->nrelocs];
			h = buf + off + pos;
			value = elfobjnum(h, 8);
			info = elfobjnum(h+8, 8);
			addend = (long)(int64_t)elfobjnum(h+16, 8);
			if((uint32_t)info == 0) continue;
			if((info >> 32) >= (uint64_t)nsym) fatal("'%s': invalid ELF relocation symbol", f->name);
			k = (int)(info >> 32);
			ndx = (int)elfobjnum(symtab+24*k+6, 2);
			if((ndx != 0 && symmap[k] < 0) || (ndx == 0 && ((symtab[24*k+4] >> 4) != 1 || !names[k].name[0])))
				fatal("'%s': unsupported ELF relocation symbol '%s'", f->name, names[k].name);
			width = 4;
			switch((uint32_t)info){
			case 1: r->type = RelAbs64; width = 8; break;
			case 2: r->type = RelPCRel32; break;
			case 4: r->type = RelPlt32; break;
			case 9: case 41: case 42: r->type = RelGotPCRel32; break;
			default: fatal("'%s': unsupported x86-64 ELF relocation %u for '%s'", f->name, (unsigned)info, names[k].name);
			}
			if(value > elfobjnum(sh+64*j+32, 8) || (uint64_t)width > elfobjnum(sh+64*j+32, 8)-value || sections[j] == Obj6Bss)
				fatal("'%s': ELF relocation outside its section", f->name);
			/* A GOT instruction needs at least opcode/modrm before its field. */
			if(r->type == RelGotPCRel32 && (sections[j] != Obj6Code || value < 2))
				fatal("'%s': unsupported ELF GOT relocation location", f->name);
			strcpy(r->name, names[k].name);
			r->section = sections[j];
			r->offset = bases[j] + (long)value;
			r->addend = addend;
			f->nrelocs++;
		}
	}
	free(names); free(symmap); free(sections); free(bases);
}
#endif
