/*
 * The immediate bits of the RISC-V formats are written twice: in
 * isa/tables/riscv64.tab (`imm[12|10:5]`), for alef-as, and in
 * objfmt/riscv_reloc.h, for the relocations alef-ld patches. Both put
 * every value in the same bits.
 */
#include <stdio.h>
#include <string.h>

#include "roles.h"
#include "riscv64.tab.h"
#include "../../objfmt/riscv_reloc.h"

/* v in the fields called imm of the format, the other fields 0 */
static uint32_t
bytable(const char *format, long v)
{
	const TabFormat *f = NULL;
	uint32_t word = 0;
	int i, shift = 0;

	for(i = 0; i < RISCV64_NFORMATS; i++)
		if(!strcmp(riscv64_formats[i].name, format))
			f = &riscv64_formats[i];
	if(f == NULL)
		return 0xffffffffu;
	for(i = f->nfields - 1; i >= 0; i--) {
		if(!strcmp(f->fields[i].name, "imm"))
			word |= isa_field_bits(&f->fields[i], v) << shift;
		shift += f->fields[i].width;
	}
	return word;
}

static int
check(const char *format, long v, const unsigned char *slot)
{
	uint32_t want = riscv_get32le(slot), got = bytable(format, v);

	if(got == want)
		return 0;
	printf("FAIL: format %s, %ld: the table gives %08lx, the linker %08lx\n",
		format, v, (unsigned long)got, (unsigned long)want);
	return 1;
}

int
main(void)
{
	unsigned char slot[4];
	long v;
	int bad = 0;

	for(v = -4096; v < 4096 && bad < 10; v += 2) {
		memset(slot, 0, sizeof slot);
		riscv_patch_branch(slot, (int32_t)v);
		bad += check("B", v, slot);
	}
	for(v = -1048576; v < 1048576 && bad < 10; v += 2) {
		memset(slot, 0, sizeof slot);
		riscv_patch_jal(slot, (int32_t)v);
		bad += check("J", v, slot);
	}
	for(v = -2048; v < 2048 && bad < 10; v++) {
		memset(slot, 0, sizeof slot);
		riscv_patch_lo12i(slot, (uint64_t)v);
		bad += check("I", v, slot);
	}
	for(v = 0; v < 1 << 20 && bad < 10; v++) {
		memset(slot, 0, sizeof slot);
		riscv_patch_hi20(slot, (uint64_t)v << 12);
		bad += check("U", v, slot);
	}
	if(bad == 0)
		printf("ok: riscv64.tab and riscv_reloc.h agree on every immediate\n");
	return bad != 0;
}
