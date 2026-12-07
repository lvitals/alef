/*
 * Validates objfmt/obj6.c (obj6write()/obj6read()) in isolation, same
 * spirit as test_elf64.c/test_six.c: a real file written to disk and
 * read back, confirming the round trip preserves code/data bytes and
 * every symbol/relocation field exactly - this project's own object-
 * file format (see obj6.h's own note on why it's not real ELF ET_REL)
 * has no other tool that could ever check it.
 */
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "../../alef-cc/backend/amd64/six.h"
#include "../../objfmt/obj6.h"

static int failures = 0;

static void
expect(int cond, const char *what)
{
	if(!cond){
		fprintf(stderr, "FAIL: %s\n", what);
		failures++;
	}
}

int
main(void)
{
	const char *path = "/tmp/test_obj6_out";
	unsigned char code[8] = { 0xe8, 0,0,0,0, 0xc3, 0x90, 0x90 };
	unsigned char data[4] = { 7, 0, 0, 0 };
	unsigned char init[8] = { 1,2,3,4,5,6,7,8 };
	unsigned char fini[8] = { 8,7,6,5,4,3,2,1 };
	Obj6Sym syms[2];
	Obj6Reloc relocs[2];
	unsigned char *rcode, *rdata, *rinit, *rfini;
	long rcodelen, rdatalen, rinitlen, rfinilen;
	Obj6Sym *rsyms;
	Obj6Reloc *rrelocs;
	char *rfilename;
	Obj6Line *rlines;
	int nsyms, nrelocs, nlines;

	memset(syms, 0, sizeof syms);
	strcpy(syms[0].name, "caller");
	syms[0].section = Obj6Code;
	syms[0].global = 1;
	syms[0].offset = 0;

	strcpy(syms[1].name, "counter");
	syms[1].section = Obj6Data;
	syms[1].global = 0;
	syms[1].offset = 0;

	memset(relocs, 0, sizeof relocs);
	strcpy(relocs[0].name, "callee");
	relocs[0].section = Obj6Code;
	relocs[0].type = RelPC32;
	relocs[0].offset = 1;
	strcpy(relocs[1].name, "counter");
	relocs[1].section = Obj6Code;
	relocs[1].type = RelAbs32;
	relocs[1].offset = 3;
	relocs[1].addend = 4;

	expect(obj6write((char*)path, code, sizeof code, data, sizeof data, 23,
		NULL, 0, init, sizeof init, fini, sizeof fini,
		syms, 2, relocs, 2, "test.c", NULL, 0) == 0, "obj6write succeeded");

	{
		long rbsslen, rrodatalen;
		unsigned char *rrodata;
	expect(obj6read((char*)path, &rcode, &rcodelen, &rdata, &rdatalen, &rbsslen,
		&rrodata, &rrodatalen,
		&rinit, &rinitlen, &rfini, &rfinilen,
		&rsyms, &nsyms, &rrelocs, &nrelocs,
		&rfilename, &rlines, &nlines) == 0, "obj6read succeeded");
	expect(rbsslen == 23, "bss length round-tripped without payload");
	expect(rrodatalen == 0 && rrodata == 0, "empty rodata round-tripped");
	}

	expect(rcodelen == sizeof code, "codelen round-tripped");
	expect(rcode != 0 && memcmp(rcode, code, sizeof code) == 0, "code bytes round-tripped");
	expect(rdatalen == sizeof data, "datalen round-tripped");
	expect(rdata != 0 && memcmp(rdata, data, sizeof data) == 0, "data bytes round-tripped");
	expect(rinitlen == sizeof init && memcmp(rinit, init, sizeof init) == 0,
		"init array round-tripped");
	expect(rfinilen == sizeof fini && memcmp(rfini, fini, sizeof fini) == 0,
		"fini array round-tripped");
	expect(rfilename != 0 && strcmp(rfilename, "test.c") == 0, "filename round-tripped");
	expect(nlines == 0, "nlines round-tripped");

	expect(nsyms == 2, "nsyms round-tripped");
	if(nsyms == 2){
		expect(strcmp(rsyms[0].name, "caller") == 0, "sym 0 name round-tripped");
		expect(rsyms[0].section == Obj6Code, "sym 0 section round-tripped");
		expect(rsyms[0].global == 1, "sym 0 global flag round-tripped");
		expect(strcmp(rsyms[1].name, "counter") == 0, "sym 1 name round-tripped");
		expect(rsyms[1].section == Obj6Data, "sym 1 section round-tripped");
		expect(rsyms[1].global == 0, "sym 1 global flag round-tripped");
	}

	expect(nrelocs == 2, "nrelocs round-tripped");
	if(nrelocs == 2){
		expect(strcmp(rrelocs[0].name, "callee") == 0, "reloc name round-tripped");
		expect(rrelocs[0].section == Obj6Code, "reloc section round-tripped");
		expect(rrelocs[0].type == RelPC32, "reloc type round-tripped");
		expect(rrelocs[0].offset == 1, "reloc offset round-tripped");
		expect(strcmp(rrelocs[1].name, "counter") == 0, "RelAbs32 name round-tripped");
		expect(rrelocs[1].section == Obj6Code, "RelAbs32 section round-tripped");
		expect(rrelocs[1].type == RelAbs32, "RelAbs32 type round-tripped");
		expect(rrelocs[1].offset == 3, "RelAbs32 offset round-tripped");
		expect(rrelocs[1].addend == 4, "RelAbs32 addend round-tripped");
	}

	expect(obj6picmode == Obj6Nopic, "no code model reads back as Obj6Nopic");
	expect(nsyms == 2 && rsyms[0].visibility == Obj6Default,
		"visibility defaults to Obj6Default");
	{
		FILE *f = fopen(path, "rb");
		unsigned char h[12] = { 0 };

		expect(f && fread(h, 1, 12, f) == 12 && h[8] == 4,
			"no TLS, no code model: still a version 4 object");
		if(f)
			fclose(f);
	}
	unlink(path);

	/* Code model + visibility + the PIC relocations: version 6, still
	 * carrying TLS, negative addends intact. */
	{
		unsigned char tdata[4] = { 9, 9, 9, 9 };
		unsigned char *rrodata;
		long rbsslen, rrodatalen;
		Obj6Reloc prelocs[3];
		int k;

		syms[0].visibility = Obj6Hidden;
		syms[1].visibility = Obj6Protected;
		memset(prelocs, 0, sizeof prelocs);
		for(k = 0; k < 3; k++){
			strcpy(prelocs[k].name, "g");
			prelocs[k].section = Obj6Code;
			prelocs[k].offset = 1 + k;
		}
		prelocs[0].type = RelPCRel32;
		prelocs[0].addend = -8;
		prelocs[1].type = RelGotPCRel32;
		prelocs[1].addend = -4;
		prelocs[2].type = RelPlt32;
		prelocs[2].addend = -4;
		obj6picmode = Obj6Pie;
		obj6tdata = tdata;
		obj6tdatalen = sizeof tdata;
		obj6tbsslen = 12;
		expect(obj6write((char*)path, code, sizeof code, 0, 0, 0, 0, 0, 0, 0, 0, 0,
			syms, 2, prelocs, 3, NULL, NULL, 0) == 0, "obj6write PIE object");
		obj6picmode = Obj6Nopic;
		obj6tdata = 0;
		obj6tdatalen = obj6tbsslen = 0;
		{
			FILE *f = fopen(path, "rb");
			unsigned char h[12] = { 0 };

			expect(f && fread(h, 1, 12, f) == 12 && h[8] == 6,
				"code model: version 6 object");
			if(f)
				fclose(f);
		}
		expect(obj6read((char*)path, &rcode, &rcodelen, &rdata, &rdatalen, &rbsslen,
			&rrodata, &rrodatalen,
			&rinit, &rinitlen, &rfini, &rfinilen,
			&rsyms, &nsyms, &rrelocs, &nrelocs,
			&rfilename, &rlines, &nlines) == 0, "obj6read PIE object");
		expect(obj6picmode == Obj6Pie, "picmode round-tripped");
		expect(obj6tdatalen == 4 && obj6tbsslen == 12 && obj6tdata &&
			memcmp(obj6tdata, tdata, 4) == 0, "TLS survives in a version 6 object");
		expect(rcodelen == sizeof code && memcmp(rcode, code, sizeof code) == 0,
			"version 6 code bytes round-tripped");
		expect(nsyms == 2 && rsyms[0].visibility == Obj6Hidden &&
			rsyms[1].visibility == Obj6Protected, "visibility round-tripped");
		expect(nrelocs == 3 && rrelocs[0].type == RelPCRel32 &&
			rrelocs[1].type == RelGotPCRel32 && rrelocs[2].type == RelPlt32,
			"PIC reloc types round-tripped");
		expect(nrelocs == 3 && rrelocs[0].addend == -8 && rrelocs[1].addend == -4,
			"negative addend round-tripped");
		syms[0].visibility = syms[1].visibility = Obj6Default;
		expect(nsyms == 2 && rsyms[0].size == 0, "version 6 symbols read back size 0");
	}
	unlink(path);

	/* Symbol sizes: version 7, and back. */
	{
		unsigned char *rrodata;
		long rbsslen, rrodatalen;

		syms[1].size = 13;
		expect(obj6write((char*)path, code, sizeof code, data, sizeof data, 0,
			0, 0, 0, 0, 0, 0, syms, 2, relocs, 2, NULL, NULL, 0) == 0, "obj6write sized symbols");
		{
			FILE *f = fopen(path, "rb");
			unsigned char h[12] = { 0 };

			expect(f && fread(h, 1, 12, f) == 12 && h[8] == 7, "sized symbols: version 7 object");
			if(f)
				fclose(f);
		}
		expect(obj6read((char*)path, &rcode, &rcodelen, &rdata, &rdatalen, &rbsslen,
			&rrodata, &rrodatalen, &rinit, &rinitlen, &rfini, &rfinilen,
			&rsyms, &nsyms, &rrelocs, &nrelocs, &rfilename, &rlines, &nlines) == 0,
			"obj6read version 7");
		expect(nsyms == 2 && rsyms[0].size == 0 && rsyms[1].size == 13, "symbol sizes round-tripped");
		expect(nrelocs == 2 && rrelocs[1].addend == 4, "relocations after sized symbols intact");
		syms[1].size = 0;
	}
	unlink(path);

	/* .bss alignment: version 8, and read back as 0 from older objects. */
	{
		unsigned char *rrodata;
		long rbsslen, rrodatalen;

		obj6bssalign = 16;
		expect(obj6write((char*)path, code, sizeof code, data, sizeof data, 24,
			0, 0, 0, 0, 0, 0, syms, 2, relocs, 2, NULL, NULL, 0) == 0, "obj6write bss alignment");
		obj6bssalign = 0;
		{
			FILE *f = fopen(path, "rb");
			unsigned char h[12] = { 0 };

			expect(f && fread(h, 1, 12, f) == 12 && h[8] == 8, "bss alignment: version 8 object");
			if(f)
				fclose(f);
		}
		expect(obj6read((char*)path, &rcode, &rcodelen, &rdata, &rdatalen, &rbsslen,
			&rrodata, &rrodatalen, &rinit, &rinitlen, &rfini, &rfinilen,
			&rsyms, &nsyms, &rrelocs, &nrelocs, &rfilename, &rlines, &nlines) == 0,
			"obj6read version 8");
		expect(obj6bssalign == 16 && rbsslen == 24, "bss alignment round-tripped");
		expect(nsyms == 2 && nrelocs == 2 && rrelocs[1].addend == 4, "version 8 body intact");
		obj6bssalign = 0;	/* obj6read() set it: a side channel, like obj6picmode */
		expect(obj6write((char*)path, code, sizeof code, data, sizeof data, 24,
			0, 0, 0, 0, 0, 0, syms, 2, relocs, 2, NULL, NULL, 0) == 0, "obj6write no bss alignment");
		expect(obj6read((char*)path, &rcode, &rcodelen, &rdata, &rdatalen, &rbsslen,
			&rrodata, &rrodatalen, &rinit, &rinitlen, &rfini, &rfinilen,
			&rsyms, &nsyms, &rrelocs, &nrelocs, &rfilename, &rlines, &nlines) == 0 &&
			obj6bssalign == 0, "older object reads back bss alignment 0");
	}
	unlink(path);

	/* Empty code/data/symtab/reloctab (a header-only object, e.g. a
	 * source file whose only content was type-only declarations) -
	 * obj6write()'s own zero-length writeall() short circuits must
	 * hold, and obj6read() must come back with genuinely empty (not
	 * garbage/uninitialized) tables. */
	expect(obj6write((char*)path, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
		NULL, 0, NULL, 0, NULL, NULL, 0) == 0,
		"obj6write with nothing at all succeeded");
	{
		long rbsslen, rrodatalen;
		unsigned char *rrodata;
	expect(obj6read((char*)path, &rcode, &rcodelen, &rdata, &rdatalen, &rbsslen,
		&rrodata, &rrodatalen,
		&rinit, &rinitlen, &rfini, &rfinilen,
		&rsyms, &nsyms, &rrelocs, &nrelocs,
		&rfilename, &rlines, &nlines) == 0, "obj6read of empty object succeeded");
	expect(rbsslen == 0, "empty object has empty bss");
	expect(rrodatalen == 0, "empty object has empty rodata");
	}
	expect(rcodelen == 0 && rdatalen == 0 && rinitlen == 0 && rfinilen == 0 &&
		nsyms == 0 && nrelocs == 0,
		"empty object round-tripped as empty");
	expect(rfilename != 0 && strcmp(rfilename, "") == 0, "empty filename round-tripped");
	unlink(path);

	/* A file that plainly isn't one of ours (wrong magic) must be
	 * rejected, not misread as a corrupt/empty object. */
	{
		FILE *f = fopen(path, "wb");
		fwrite("not-an-object-file-at-all", 1, 26, f);
		fclose(f);
	}
	{
		long rbsslen, rrodatalen;
		unsigned char *rrodata;
	expect(obj6read((char*)path, &rcode, &rcodelen, &rdata, &rdatalen, &rbsslen,
		&rrodata, &rrodatalen,
		&rinit, &rinitlen, &rfini, &rfinilen,
		&rsyms, &nsyms, &rrelocs, &nrelocs,
		&rfilename, &rlines, &nlines) == -1, "obj6read rejects bad magic");
	}
	unlink(path);

	printf("%d failures\n", failures);
	return failures != 0;
}
