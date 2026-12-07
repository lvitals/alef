/*
 * amd64 backend: the relocatable object (obj6) and the standalone ELF
 * executable (amd64.h).
 */
#include "amd64.h"

static void
objname(char *dst, char *name)
{
	if(strlen(name) >= Obj6NameMax)
		fatal("native backend: symbol '%s' exceeds %d characters (object "
			"format limit)", name, Obj6NameMax-1);
	strcpy(dst, name);
}

/*
 * six_object(): six_finish()'s OTHER path (see its own note on the
 * ".o"-suffix dispatch) - writes `path` as a relocatable object file
 * (obj6.h) instead of a standalone executable. Unlike the executable
 * path, this one tolerates - actually EXPECTS - calls/global reads
 * six_encode() can't finish on its own: every funcs[] entry that
 * never got a body in this file (funclabel()'s own note) becomes an
 * externlabel[] entry (a legitimate forward reference to some OTHER
 * object file link.c will supply later), and six_encode()'s own
 * relocs[] out-param collects every such fixup, plus every Dabs/
 * Dconst-with-sym operand (an external global read/address-of),
 * ready to hand straight to obj6write().
 *
 * outlabeloff (six_encode()'s own new out-param, see six.h) is what
 * makes this possible without encoding the chain once per function:
 * every DEFINED function's own real offset (for its own Obj6Sym) is
 * just labeloff[funcs[i].label] after the one real encode call below,
 * exactly the same lookup entrylabel/entryoff already did for `main`
 * alone in the executable path.
 */
/* 4096 was this project's own original smoke-test-scale size (same
 * "no speculative sizing" reasoning funcs[]'s own note above gives) -
 * real lapi.c (92 real functions, ~1500 lines) comfortably exceeds
 * both the OLD code-buffer size and the old relocation cap; sized for
 * a real file, not a first vertical slice. Heap-allocated in
 * six_object() (not stack), so large single-TU inputs can raise these
 * without blowing the stack. */
enum { Maxcodebuf = 1<<26, Maxrelocs = 1<<20 };

/* six_localsym: whether `name` can be reached directly - defined by this
 * object file itself and not interposable. */
int
definedhere(char *name)
{
	const IrAlias *l;
	int i;

	i = funcbyname(name);
	if(i >= 0 && funcs[i].defined)
		return 1;
	i = globalbyname(name);
	if(i >= 0)
		/* -fPIC (a shared object): an exported variable may be
		 * copied into the executable, whose copy then is the
		 * real one - reach it through the GOT like any outside
		 * object */
		return !(curopts->pic != 0 && curopts->pie == 0 && globals[i].global &&
			symvis(globals[i].name) == Obj6Default);
	for(l = curunit != nil ? curunit->aliases : nil; l != nil; l = l->next)
		if(strcmp(l->name, name) == 0)
			return 1;
	return 0;
}

static void
six_object(char *path)
{
	/*
	 * Heap, not `unsigned char buf[Maxcodebuf]` (plain C automatics,
	 * this function's own original shape) - a real, confirmed bug,
	 * found by running this exact function under valgrind on a
	 * TRIVIAL two-function .l file (`alef-cc -6 -o out.o ...`):
	 * memcheck flagged every single read/write for the rest of this
	 * function's own body as an "invalid access... on thread 1's
	 * stack, in frame #0, created by six_object()" - the unmistakable
	 * signature of this function's own COMBINED locals (`buf` alone is
	 * 1MB; `syms`/`orelocs`/`lines`/`labeloff` add another ~3.5MB on
	 * top, ~4.5MB total, all this function's own single stack frame)
	 * overrunning valgrind's own, smaller synthetic main-thread stack
	 * - comfortably under a real 8MB `ulimit -s` (this function's own
	 * original comment), but not under every environment that runs
	 * this compiler. Same reasoning `data[]` (globaloff(), this file's
	 * own neighbor) already uses for the identical problem one
	 * resource over (a file's static/data segment instead of its
	 * stack): heap memory doesn't count against the CALLING thread's
	 * fixed-size stack any more than it counts against the compiled
	 * OUTPUT's own data segment there - malloc() sidesteps this the
	 * same way. Never freed, on purpose: six_object() runs at most
	 * once per alef-cc invocation, right before the process exits -
	 * the exact same "arena, not per-object free()" convention this
	 * whole compiler already follows for what it allocates.
	 */
	unsigned char *buf = malloc(Maxcodebuf);
	long *labeloff = malloc(Maxlabels * sizeof(long));
	/* Sized from what this file actually has, now that funcs[]/globals[]
	 * have no fixed cap left to size these from. `2*nfuncs` externs: one
	 * entry per undefined function, plus one PLT label per defined,
	 * interposable one (the -fPIC branch below). */
	long *externlabel = malloc((2 * nfuncs + 1) * sizeof(long));
	char **externname = malloc((2 * nfuncs + 1) * sizeof(char*));
	Reloc *relocs = malloc(Maxrelocs * sizeof(Reloc));
	Obj6Sym *syms = malloc((nfuncs + nglobals + naliases() + 1) * sizeof(Obj6Sym));
	Obj6Reloc *orelocs;	/* sized once the code's own count is known */
	unsigned char *initarr = malloc(8*nfuncs + 8), *finiarr = malloc(8*nfuncs + 8);
	long initlen = 0, finilen = 0;
	Obj6Line *lines = malloc(Maxlinetab * sizeof(Obj6Line));
	int nextern, nrelocs, nsyms, ntotrelocs, nlines, i;
	const IrAlias *al;
	long n;

	nextern = 0;
	for(i = 0; i < nfuncs; i++)
		if(!funcs[i].defined){
			externlabel[nextern] = funcs[i].label;
			externname[nextern] = funcs[i].name;
			nextern++;
		}

	/*
	 * -fPIC (a shared object): a global function of default visibility
	 * may be interposed - the executable or a preloaded library defining
	 * the same name wins - so calls to it leave this object through the
	 * PLT like calls to any outside function: they target a fresh label,
	 * never placed, that stands for the name.
	 */
	if(curopts->pic != 0 && curopts->pie == 0){
		Inst *in;
		long *plt, nlab;

		nlab = nextlabel;
		plt = malloc(nlab * sizeof(long));
		for(i = 0; i < nlab; i++)
			plt[i] = -1;
		for(i = 0; i < nfuncs; i++){
			if(!funcs[i].defined || !funcs[i].global ||
			   symvis(funcs[i].name) != Obj6Default)
				continue;
			plt[funcs[i].label] = newlabel();
			externlabel[nextern] = plt[funcs[i].label];
			externname[nextern] = funcs[i].name;
			nextern++;
		}
		for(in = sixfirst; in != nil; in = in->next)
			if((in->op == ACALL || in->op == AJMP) && in->dst.type == Dlabel &&
			   in->dst.ival >= 0 && in->dst.ival < nlab && plt[in->dst.ival] >= 0)
				in->dst.ival = plt[in->dst.ival];
		free(plt);
	}

	/* Bare metal raw image (alef-ld --format=bin): execution starts at
	 * the first byte of the image, not at the `main` symbol, so the
	 * object that defines main begins with a jump to it. */
	if(curtarget->caps.freestanding && mainlabel >= 0){
		Inst *first = malloc(sizeof(Inst));

		memset(first, 0, sizeof(Inst));
		first->op = AJMP;
		first->dst.type = Dlabel;
		first->dst.ival = mainlabel;
		first->next = sixfirst;
		sixfirst = first;
	}

	six_pic = curopts->pic != 0;
	six_localsym = definedhere;
	six_picfail = nil;
	n = six_encode(sixfirst, buf, Maxcodebuf, -1, nil,
		externlabel, externname, nextern,
		relocs, Maxrelocs, &nrelocs, labeloff);
	if(n < 0 && six_picfail != nil)
		fatal("native backend: no position-independent encoding for a "
			"reference to '%s' (-fPIC/-fPIE)", six_picfail);
	if(n < 0)
		fatal("native backend: object encode failed (codebuf=%d maxrelocs=%d "
			"nfuncs=%d nglobals=%d) - "
			"buffer overflow, reloc cap, unresolved non-extern label, or encinst failure",
			(int)Maxcodebuf, (int)Maxrelocs, nfuncs, nglobals);

	/* code, data, then an init and a fini entry per function at most */
	orelocs = malloc((nrelocs + ndatarelocs + 2*nfuncs + 1) * sizeof(Obj6Reloc));
	if(orelocs == nil)
		fatal("native backend: out of memory for relocations");

	nsyms = 0;
	for(i = 0; i < nfuncs; i++){
		if(!funcs[i].defined)
			continue;
		if(labeloff[funcs[i].label] < 0)
			fatal("native backend: function '%s' has no resolved offset "
				"(native backend internal bug)", funcs[i].name);
		objname(syms[nsyms].name, funcs[i].name);
		syms[nsyms].section = Obj6Code;
		syms[nsyms].global = funcs[i].global;
		syms[nsyms].weak = 0;
		syms[nsyms].visibility = funcs[i].global ?
			symvis(funcs[i].name) : Obj6Default;
		syms[nsyms].size = 0;	/* a function's extent: the linker measures it */
		syms[nsyms].offset = labeloff[funcs[i].label];
		nsyms++;
	}
	for(i = 0; i < nglobals; i++){
		objname(syms[nsyms].name, globals[i].name);
		syms[nsyms].section = globals[i].section;
		syms[nsyms].global = globals[i].global;
		syms[nsyms].weak = 0;
		syms[nsyms].visibility = globals[i].global ?
			symvis(globals[i].name) : Obj6Default;
		syms[nsyms].size = globals[i].size;
		syms[nsyms].offset = globals[i].offset;
		nsyms++;
	}

	/*
	 * `__attribute__((alias("target")))` (decl.c's aliasdecl(); musl's
	 * `weak_alias`): the alias is simply another public symbol at the
	 * very same section/offset as its target - which must be defined
	 * in this same object, exactly GCC's own rule for `alias`. Emitted
	 * `weak` when the `weak` attribute accompanied it, so a strong
	 * definition of the same name elsewhere still wins at link time.
	 */
	for(al = curunit != nil ? curunit->aliases : nil; al != nil; al = al->next){
		int j, found;

		found = 0;
		j = funcbyname(al->target);
		if(j >= 0 && funcs[j].defined){
			syms[nsyms].section = Obj6Code;
			syms[nsyms].offset = labeloff[funcs[j].label];
			found = 1;
		}
		if(!found && (j = globalbyname(al->target)) >= 0){
			syms[nsyms].section = globals[j].section;
			syms[nsyms].offset = globals[j].offset;
			found = 1;
		}
		if(!found)
			fatal("native backend: alias '%s' -> '%s': target must be "
				"defined in this same file", al->name, al->target);
		objname(syms[nsyms].name, al->name);
		syms[nsyms].global = 1;
		syms[nsyms].weak = al->weak;
		syms[nsyms].visibility = symvis(al->name);
		syms[nsyms].size = 0;
		nsyms++;
	}

	for(i = 0; i < nrelocs; i++){
		objname(orelocs[i].name, relocs[i].name);
		/* six_encode() only ever relocates CODE. */
		orelocs[i].section = Obj6Code;
		orelocs[i].type = relocs[i].type;
		orelocs[i].offset = relocs[i].offset;
		/* six.h's own Reloc (six_encode()'s own relocs[], unlike
		 * datarelocs[] just below) has no addend concept at all - a
		 * CODE relocation (a CALL/data reference baked into an
		 * instruction operand) is always against a symbol's own bare
		 * address, offset 0, never an element within it. A PC-
		 * relative one is measured from the end of its 4-byte field,
		 * which six_encode() always leaves last in the instruction. */
		orelocs[i].addend = relocs[i].type == RelPCRel32 ||
			relocs[i].type == RelGotPCRel32 ||
			relocs[i].type == RelGotTpoff32 ||
			relocs[i].type == RelPlt32 ? -4 : 0;
	}

	/*
	 * A real FUNCTION's, GLOBAL VARIABLE's, STRING LITERAL's, or FLOAT
	 * CONSTANT's own address held in a DATA slot (queuedatareloc()'s
	 * own note has the full story) - unlike six_encode()'s own CODE
	 * relocs just above, this one really is a genuine link-time fixup
	 * even when the target is DEFINED in THIS same file: an object
	 * file's own code/data hasn't been placed anywhere final yet
	 * (alef-ld decides that, merging every object file's code[]/data[]
	 * together) - obj6.h's own `Obj6Reloc.section` field already
	 * anticipated exactly this ("six_global()'s own future aggregate-
	 * initializer work will need DATA [relocations] too"). Both kinds
	 * (RelocFunc/RelocData) share the identical RelAbs64/Obj6Data shape
	 * here - only six_finish()'s OWN resolution (below, the standalone-
	 * executable path, no alef-ld involved) needs to tell them apart.
	 */
	ntotrelocs = nrelocs;
	for(i = 0; i < ndatarelocs; i++){
		/*
		 * `ti` non-nil only for globalinitval()'s own "another named
		 * global's address" shape (`udatatypename`-in-`luaT_typenames_`,
		 * this function's own header note) - the one RelocData shape
		 * that CAN collide with a same-named local `static` elsewhere
		 * in this file, same as every other same-file symbol reference
		 * (globals[]'s own note). A RelocFunc target and the string-
		 * literal RelocData shape both pass `ti=nil` (queuedatareloc()'s
		 * own call sites) - already unique by Sym* alone, so the bare
		 * name is exactly right there, unchanged.
		 */
		objname(orelocs[ntotrelocs].name, datarelocs[i].name);
		orelocs[ntotrelocs].section = Obj6Data;
		orelocs[ntotrelocs].type = RelAbs64;
		orelocs[ntotrelocs].offset = datarelocs[i].dataoff;
		orelocs[ntotrelocs].addend = datarelocs[i].addend;
		ntotrelocs++;
	}

	/*
	 * __attribute__((constructor))/((destructor)): one pointer each in
	 * this object's init/fini array, which the linker concatenates into
	 * the program's (DT_INIT_ARRAY / __init_array_start..end).
	 */
	for(i = 0; i < nfuncs; i++){
		const IrSymbolAttr *a;

		if(!funcs[i].defined || curunit == nil ||
		   (a = ir_symbol_attr_find(curunit, funcs[i].name)) == nil)
			continue;
		if(a->constructor){
			memset(initarr + initlen, 0, 8);
			objname(orelocs[ntotrelocs].name, funcs[i].name);
			orelocs[ntotrelocs].section = Obj6Init;
			orelocs[ntotrelocs].type = RelAbs64;
			orelocs[ntotrelocs].offset = initlen;
			orelocs[ntotrelocs].addend = 0;
			ntotrelocs++;
			initlen += 8;
		}
		if(a->destructor){
			memset(finiarr + finilen, 0, 8);
			objname(orelocs[ntotrelocs].name, funcs[i].name);
			orelocs[ntotrelocs].section = Obj6Fini;
			orelocs[ntotrelocs].type = RelAbs64;
			orelocs[ntotrelocs].offset = finilen;
			orelocs[ntotrelocs].addend = 0;
			ntotrelocs++;
			finilen += 8;
		}
	}

	/*
	 * recordline()'s own linetab[] (this file's header note) - every
	 * entry's `label` resolves through the exact same labeloff[] the
	 * function symbols above already used, translating a recorded
	 * label into this object file's own real code offset. A label
	 * six_encode() never placed (labeloff[...] < 0 - can't happen in
	 * practice, recordline() only ever labels reachable code) is
	 * skipped rather than faulted on, matching this function's own
	 * general "tolerate, don't fatal on debug-info gaps" posture.
	 */
	nlines = 0;
	/* -g0: withhold this file's own name and line table from the .o
	 * entirely, rather than emitting DWARF (globl.h's own `debuginfo`
	 * note) and discarding it later - alef-ld's builddwarfcus() already
	 * skips any object with no filename/no line data, so this alone
	 * keeps every .debug_* section, and the source path/comp_dir
	 * strings that would have gone in them, out of the final link. */
	if(curopts->debuginfo)
	for(i = 0; i < nlinetab; i++){
		if(labeloff[linetab[i].label] < 0)
			continue;
		lines[nlines].offset = labeloff[linetab[i].label];
		lines[nlines].srcline = linetab[i].srcline;
		nlines++;
	}

	obj6tdata = tdata;
	obj6tdatalen = tdatalen;
	obj6tbsslen = tbsslen;
	obj6picmode = curopts->pie ? Obj6Pie : curopts->pic ? Obj6Pic : Obj6Nopic;
	if(obj6write(path, buf, n, data, datalen, bsslen, rodata, rodatalen,
	    initarr, initlen, finiarr, finilen,
	    syms, nsyms, orelocs, ntotrelocs,
		curopts->debuginfo ? (char*)curopts->source : nil, lines, nlines) != 0)
		fatal("native backend: obj6write failed: %r");
}

/*
 * six_finish(): the native-backend counterpart of cemit_finish() -
 * encodes every function's Inst chain built above (all sharing one
 * chain - see this file's own header) and writes it out - zero gcc/
 * clang/binutils anywhere in this path either way. Two real shapes,
 * chosen by `path`'s own suffix (matching real `cc`'s own convention,
 * and exactly how lua/makefile already invokes this compiler - every
 * `%.o: %.c` rule names its OWN target `$@` as the `-o` argument,
 * regardless of whether that particular .c happens to define `main`):
 *
 *   - path ends in ".o": six_object() - a relocatable object file,
 *     possibly referencing symbols this file never defines (real
 *     cross-file linking - link.c's own job, not this compiler's).
 *   - anything else: the ORIGINAL behavior, unchanged - a real,
 *     directly-executable ELF64 (elf64.h), fully self-contained. Every
 *     one of this session's 36 tests/native (.l) programs, and every
 *     samples/tests (.l/.c) file run through `-6`, takes this path
 *     exactly as before - none of them ever pass a ".o" output path. Requires
 *     `main` (unchanged) AND requires every call/global reference to
 *     resolve WITHOUT any relocation (nextern=0, relocs capacity 0
 *     below) - a standalone executable has no separate link step left
 *     to finish anything this compiler itself couldn't.
 */
void
amd64_finish(const CompilationContext *c, const IrModule *unit, char *path)
{
	unsigned char *buf;
	long n, entryoff;
	long len;
	int i;

	setunit(c);
	curunit = unit;

	len = strlen(path);
	if(len >= 2 && path[len-2] == '.' && path[len-1] == 'o'){
		six_object(path);
		return;
	}

	if(mainlabel < 0)
		fatal("native backend: no 'main' function found in this file");
	/* Heap, not a plain C automatic - six_object()'s own note (above)
	 * has the full story (found in THAT function first, via valgrind;
	 * applied here too, same fragile "big buffer as a stack local"
	 * shape, on general principle - `buf` alone is already 1MB). */
	buf = malloc(Maxcodebuf);
	{
		long *labeloff = malloc(Maxlabels * sizeof(long));
		long addr;

		n = six_encode(sixfirst, buf, Maxcodebuf, mainlabel, &entryoff,
			nil, nil, 0, nil, 0, nil, labeloff);
		if(n < 0)
			fatal("native backend: encode failed - internal buffer of %d "
				"bytes too small, or a call/variable references a "
				"symbol never defined in this file (a standalone executable "
				"cannot leave anything to link - recompile with `-o "
				"*.o` and link with alef-ld)", (int)Maxcodebuf);
		/*
		 * A real FUNCTION's, GLOBAL VARIABLE's, STRING LITERAL's, or
		 * FLOAT CONSTANT's own address held in a DATA slot
		 * (queuedatareloc()'s own note has the full story) - a
		 * standalone executable has no separate link step, so this
		 * gets resolved directly here instead of becoming a real
		 * Obj6Reloc (six_object()'s own equivalent branch): a
		 * RelocFunc target's real address needs the exact same
		 * `Elf64Base + elf64hdrsize(...) + labeloff[...]` sum ALEAPC's
		 * own runtime computation of `&somefunc` already uses; a RelocData target's needs the
		 * SAME `Elf64DataBase + globaloff(...)` sum globaladdr() itself
		 * computes (globaloff() idempotently re-finds an already-
		 * reserved symbol regardless of the size/align passed here -
		 * see its own note) - either way just baked into `data[]` ahead
		 * of time instead of computed by a real instruction. In
		 * practice a RelocData entry never reaches here at all (this
		 * whole branch is `!nativeobjmode`, and every RelocData site is
		 * itself guarded on `nativeobjmode` - see dataref()'s/
		 * queuedatareloc()'s own call sites) - handled anyway, for the
		 * same defensive-correctness reason globalinitval()'s own TFUNC
		 * exclusion note gives.
		 */
		for(i = 0; i < ndatarelocs; i++){
			if(datarelocs[i].kind == RelocFunc){
				addr = labeloff[funclabel(datarelocs[i].name)];
				if(addr < 0)
					fatal("native backend: function '%s' has no resolved offset "
						"(native backend internal bug)", datarelocs[i].name);
				addr += Elf64Base + elf64hdrsize(datalen > 0, 0);
			}else{
				/* data this unit defines: by its (unique) IR name */
				addr = Elf64DataBase + globaloff(datarelocs[i].name, 0, 1, nil, 0);
			}
			addr += datarelocs[i].addend;
			memcpy(data + datarelocs[i].dataoff, &addr, 8);
		}
		{
			uint64_t datab;
			long hdr = elf64hdrsize(datalen > 0, 0);

			elf64seglayout((uint64_t)hdr + (uint64_t)n, 0, datalen > 0, nil, &datab);
			if(datalen > 0 && datab != Elf64DataBase)
				fatal("native backend: .text (%ld bytes) overflows the fixed "
					"data segment at 0x%x - recompile with `-o *.o` and link "
					"with alef-ld (standalone mode embeds absolute data "
					"addresses at codegen time)", n, Elf64DataBase);
		}
	}
	if(elf64write(path, buf, n, entryoff, data, datalen, Elf64MachineX86_64) != 0)
		fatal("native backend: elf64write failed: %r");
}
