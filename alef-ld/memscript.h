/* Memory-map / linker script for raw (--format=bin) images.
 * ISA-agnostic: boards describe ROM/RAM; backends stay untouched. */
#ifndef ALEF_MEMSCRIPT_H
#define ALEF_MEMSCRIPT_H

typedef struct MemRegion MemRegion;
struct MemRegion {
	char name[32];
	long base;
	long size;	/* 0 = unbounded */
};

/* SEGMENT <offset> <address> <size> <object>...: the code and .rodata of
 * those objects run at <address> and lie at <offset> of the image (a
 * segment of a mapped ROM, or code for another page); their .data and
 * .bss stay with the others. */
typedef struct MemSegment MemSegment;
struct MemSegment {
	long fileoff;
	long vma;
	long size;
	char objs[512];	/* the object names (their last path component), space separated */
};

/* RAW <offset> <file>: the bytes of a file at <offset> of the image */
typedef struct MemRaw MemRaw;
struct MemRaw {
	long fileoff;
	char path[512];
};

typedef struct MemLayout MemLayout;
struct MemLayout {
	MemRegion regions[8];
	int nregions;
	long text_base;	/* VMA for code */
	long text_limit;	/* text_base + region size; 0 = no check */
	long data_base;	/* VMA for data/bss; -1 = pack after text */
	long data_limit;
	long stack;	/* initial SP; 0 = unset */
	int have_data_region;
	/* LOAD <region>: the image is that region only (a ROM). It holds the
	 * code, .rodata and the load image of .data, which the program's
	 * startup copies to RAM (__data_load_start -> __data_start ..
	 * __data_end) before clearing .bss (__bss_start .. __bss_end). */
	int load_in_text;
	/* FILL <byte>: the LOAD image is padded with it to the size of its
	 * region (a cartridge ROM of fixed size); -1 = not padded. */
	int fill;
	/* IMAGE <size> (with LOAD and FILL): the whole image, past the first
	 * region (a mapped ROM); 0 = the first region */
	long image_size;
	/* LOAD <region> AT <offset>: the offset of the region in the image */
	long load_at;
	MemSegment segs[64];
	int nsegs;
	MemRaw raws[64];
	int nraws;
};

/* Fill *layout from path. Returns 0 on success, -1 on error (message in err). */
int memscript_load(const char *path, MemLayout *layout, char *err, int errlen);

/* Default contiguous layout at org (legacy --org= behaviour). */
void memscript_flat(MemLayout *layout, long org);

#endif
