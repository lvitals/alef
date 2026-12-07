#ifndef ALEF_TARGET_INFO_H
#define ALEF_TARGET_INFO_H

/*
 * C/Alef data model.  This is deliberately independent of the ISA: an Arch
 * does not determine sizeof(long), pointer representation or alignment.  The
 * target resolver selects a data model through its ABI and exposes it only as
 * a const TargetInfo *.
 */
typedef struct TargetInfo TargetInfo;
typedef enum AlefDataModel {
	ALEF_DM_LP64,
	ALEF_DM_Z80
} AlefDataModel;

struct TargetInfo {
	const char *name;
	unsigned char_bits;

	unsigned char_size;
	unsigned short_size;
	unsigned int_size;
	unsigned long_size;
	unsigned long_long_size;
	unsigned pointer_size;
	unsigned channel_size;
	unsigned float_size;
	unsigned double_size;
	unsigned long_double_size;

	unsigned char_align;
	unsigned short_align;
	unsigned int_align;
	unsigned long_align;
	unsigned long_long_align;
	unsigned pointer_align;
	unsigned channel_align;
	unsigned float_align;
	unsigned double_align;
	unsigned long_double_align;
	unsigned data_align;
	unsigned automatic_base;
	unsigned parameter_base;
	unsigned short_parameter_offset;
	unsigned char_parameter_offset;

	unsigned little_endian;
	unsigned char_signed;
};

const TargetInfo *target_info(AlefDataModel model);

#endif
