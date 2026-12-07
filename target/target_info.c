#include "target_info.h"

static const TargetInfo models[] = {
	[ALEF_DM_LP64] = {
		"lp64", 8,
		1, 2, 4, 8, 8, 8, 8, 4, 8, 16,
		1, 2, 4, 8, 8, 8, 8, 4, 8, 16, 4,
		0, 0, 0, 0,
		1, 0
	},
	[ALEF_DM_Z80] = {
		/* no alignment: the processor has none, and its compilers
		 * (SDCC, z88dk) lay structures out byte by byte */
		"alef-z80", 8,
		1, 2, 2, 4, 8, 2, 2, 4, 8, 8,
		1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
		0, 0, 0, 0,
		1, 0
	}
};

const TargetInfo *
target_info(AlefDataModel model)
{
	if(model < ALEF_DM_LP64 || model > ALEF_DM_Z80)
		return 0;
	return &models[model];
}
