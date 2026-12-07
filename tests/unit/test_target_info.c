#include <stdio.h>

#include "../../target/target_info.h"

static int checks;
static int failures;

static void
check(int condition, const char *message)
{
	checks++;
	if(!condition) {
		fprintf(stderr, "FAIL: %s\n", message);
		failures++;
	}
}

int
main(void)
{
	const TargetInfo *lp64, *z80;

	lp64 = target_info(ALEF_DM_LP64);
	z80 = target_info(ALEF_DM_Z80);
	check(lp64 != NULL, "LP64 model exists");
	check(z80 != NULL, "Z80 model exists");
	check(target_info((AlefDataModel)99) == NULL, "unknown model is rejected");
	check(lp64->char_bits == 8 && lp64->char_size == 1, "LP64 byte model");
	check(lp64->short_size == 2 && lp64->int_size == 4, "LP64 short/int sizes");
	check(lp64->long_size == 8 && lp64->long_long_size == 8, "LP64 long sizes");
	check(lp64->pointer_size == 8 && lp64->pointer_align == 8, "LP64 pointers");
	check(z80->char_bits == 8 && z80->char_size == 1, "Z80 byte model");
	check(z80->short_size == 2 && z80->int_size == 2, "Z80 short/int sizes");
	check(z80->long_size == 4 && z80->long_long_size == 8, "Z80 long 32, long long 64");
	check(z80->pointer_size == 2 && z80->pointer_align == 1, "Z80 pointers, not aligned");
	check(z80->short_align == 1 && z80->long_align == 1 && z80->double_align == 1 &&
		z80->data_align == 1, "Z80 structures laid out byte by byte");
	check(z80->long_double_size == z80->double_size, "Z80 long double is double");
	check(lp64->little_endian && z80->little_endian, "current models are little endian");
	check(lp64->automatic_base == 0 && lp64->parameter_base == 0,
		"LP64 frame bases preserve the current ABI");
	check(lp64->short_parameter_offset == 0 && lp64->char_parameter_offset == 0,
		"LP64 narrow parameter offsets preserve the current ABI");
	check(z80->automatic_base == 0 && z80->parameter_base == 0,
		"Z80 frame bases preserve the current ABI");
	check(!lp64->char_signed && !z80->char_signed, "Alef plain char is unsigned");
	check(lp64 == target_info(ALEF_DM_LP64), "model is stable and immutable");
	printf("test_target_info: %d checks, %d failed\n", checks, failures);
	return failures != 0;
}
