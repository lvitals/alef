#define _POSIX_C_SOURCE 200809L
/* Parse a minimal MEMORY script for alef-ld --format=bin.
 *
 * Example (see the machines/<name>.mem files):
 *
 *   MEMORY
 *   {
 *       ROM  0x0000  32K
 *       RAM  0x8000  32K
 *   }
 *   STACK TOP
 *
 * First MEMORY region receives .text; the second (if any) receives
 * .data/.bss. A single region keeps the legacy contiguous layout.
 * STACK TOP = top of the last region; STACK <addr> = absolute SP.
 * LOAD ROM (the first region): the image holds only that region - code,
 * .rodata and the load image of .data, copied to RAM by the program's
 * startup through __data_load_start/__data_start/__data_end (and .bss
 * cleared through __bss_start/__bss_end), as GNU ld's AT>ROM.
 * FILL <byte> (with LOAD): the image is padded with that byte to the
 * whole first region, as GNU ld's FILL - a cartridge of fixed size.
 * IMAGE <size> (with LOAD and FILL): the image goes on past the first
 * region up to <size> (a mapped ROM). SEGMENT <offset> <address> <size>
 * <object>...: the code and .rodata of those objects run at <address> and
 * are put at <offset> of the image (a segment of a mapped ROM), as GNU
 * ld's sections with their own VMA and LMA; everything is still one link.
 * LOAD <region> AT <offset>: the region lies at <offset> of the IMAGE.
 * RAW <offset> <file>: the bytes of a file at <offset>. No two of them,
 * nor the first region's content, may share a byte.
 * Independent of ISA — machines/ supplies scripts, not backends.
 */
#include "memscript.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static void
seterr(char *err, int errlen, const char *msg)
{
	if(err && errlen > 0){
		strncpy(err, msg, (size_t)errlen - 1);
		err[errlen - 1] = 0;
	}
}

static char *
skipws(char *p)
{
	while(*p == ' ' || *p == '\t' || *p == '\r')
		p++;
	return p;
}

static int
parse_num(char **pp, long *out)
{
	char *p, *end;
	long v, mul;

	p = skipws(*pp);
	if(!isxdigit((unsigned char)*p) && *p != '0')
		return 0;
	v = strtol(p, &end, 0);
	if(end == p)
		return 0;
	mul = 1;
	if(*end == 'K' || *end == 'k'){
		mul = 1024;
		end++;
	}else if(*end == 'M' || *end == 'm'){
		mul = 1024 * 1024;
		end++;
	}
	*out = v * mul;
	*pp = end;
	return 1;
}

static int
tok_eq(const char *p, const char *kw)
{
	size_t n;

	n = strlen(kw);
	if(strncasecmp(p, kw, n) != 0)
		return 0;
	return p[n] == 0 || isspace((unsigned char)p[n]) || p[n] == '{' || p[n] == '}';
}

void
memscript_flat(MemLayout *layout, long org)
{
	memset(layout, 0, sizeof *layout);
	layout->text_base = org;
	layout->data_base = -1;	/* pack after text */
	layout->fill = -1;
	layout->have_data_region = 0;
}

int
memscript_load(const char *path, MemLayout *layout, char *err, int errlen)
{
	FILE *f;
	char line[1024];
	char *p, *name;
	int in_memory, lineno, stack_top;
	long base, size, stack_abs;
	MemRegion *r;

	memset(layout, 0, sizeof *layout);
	layout->data_base = -1;
	layout->fill = -1;
	in_memory = 0;
	lineno = 0;
	stack_top = 0;
	stack_abs = 0;

	f = fopen(path, "r");
	if(!f){
		seterr(err, errlen, "cannot open script");
		return -1;
	}
	while(fgets(line, sizeof line, f)){
		lineno++;
		p = skipws(line);
		if(*p == 0 || *p == '#' || *p == '\n')
			continue;
		if(tok_eq(p, "MEMORY")){
			p = skipws(p + 6);
			if(*p == '{')
				in_memory = 1;
			else
				in_memory = 1;	/* expect '{' on next line */
			continue;
		}
		if(*p == '{'){
			in_memory = 1;
			continue;
		}
		if(*p == '}'){
			in_memory = 0;
			continue;
		}
		if(tok_eq(p, "LOAD")){
			char *q;

			p = skipws(p + 4);
			for(q = p; *q && !isspace((unsigned char)*q); q++)
				;
			if(*q){
				*q++ = 0;
				q = skipws(q);
			}
			if(layout->nregions < 1 || strcmp(p, layout->regions[0].name) != 0){
				fclose(f);
				snprintf(err, (size_t)errlen,
					"line %d: LOAD names the first MEMORY region (the code's)", lineno);
				return -1;
			}
			layout->load_in_text = 1;
			/* LOAD ROM AT <offset>: where the region lies in the image */
			if(tok_eq(q, "AT")){
				q = skipws(q + 2);
				if(!parse_num(&q, &layout->load_at) || layout->load_at < 0){
					fclose(f);
					snprintf(err, (size_t)errlen, "line %d: LOAD ... AT: expected an offset", lineno);
					return -1;
				}
			}
			continue;
		}
		if(tok_eq(p, "FILL")){
			long v;

			p = skipws(p + 4);
			if(!parse_num(&p, &v) || v < 0 || v > 0xFF){
				fclose(f);
				snprintf(err, (size_t)errlen, "line %d: FILL: expected a byte value", lineno);
				return -1;
			}
			layout->fill = (int)v;
			continue;
		}
		if(tok_eq(p, "IMAGE")){
			p = skipws(p + 5);
			if(!parse_num(&p, &layout->image_size) || layout->image_size <= 0){
				fclose(f);
				snprintf(err, (size_t)errlen, "line %d: IMAGE: expected a size", lineno);
				return -1;
			}
			continue;
		}
		if(tok_eq(p, "SEGMENT")){
			MemSegment *s;
			char *q;
			int ok;

			if(layout->nsegs >= (int)(sizeof layout->segs / sizeof layout->segs[0])){
				fclose(f);
				snprintf(err, (size_t)errlen, "line %d: too many SEGMENT", lineno);
				return -1;
			}
			s = &layout->segs[layout->nsegs++];
			p = skipws(p + 7);
			ok = parse_num(&p, &s->fileoff);
			p = skipws(p);
			ok = ok && parse_num(&p, &s->vma);
			p = skipws(p);
			ok = ok && parse_num(&p, &s->size) && s->size > 0;
			if(!ok){
				fclose(f);
				snprintf(err, (size_t)errlen, "line %d: SEGMENT: expected offset, address and size", lineno);
				return -1;
			}
			p = skipws(p);
			for(q = p + strlen(p); q > p && isspace((unsigned char)q[-1]); q--)
				;
			*q = 0;
			if(*p == 0 || strlen(p) >= sizeof s->objs){
				fclose(f);
				snprintf(err, (size_t)errlen, "line %d: SEGMENT: expected its objects", lineno);
				return -1;
			}
			strcpy(s->objs, p);
			continue;
		}
		if(tok_eq(p, "RAW")){
			MemRaw *raw;
			char *q;

			if(layout->nraws >= (int)(sizeof layout->raws / sizeof layout->raws[0])){
				fclose(f);
				snprintf(err, (size_t)errlen, "line %d: too many RAW", lineno);
				return -1;
			}
			raw = &layout->raws[layout->nraws++];
			p = skipws(p + 3);
			if(!parse_num(&p, &raw->fileoff)){
				fclose(f);
				snprintf(err, (size_t)errlen, "line %d: RAW: expected an offset", lineno);
				return -1;
			}
			p = skipws(p);
			for(q = p + strlen(p); q > p && isspace((unsigned char)q[-1]); q--)
				;
			*q = 0;
			if(*p == 0 || strlen(p) >= sizeof raw->path){
				fclose(f);
				snprintf(err, (size_t)errlen, "line %d: RAW: expected a file", lineno);
				return -1;
			}
			strcpy(raw->path, p);
			continue;
		}
		if(tok_eq(p, "STACK")){
			p = skipws(p + 5);
			if(tok_eq(p, "TOP")){
				stack_top = 1;
				continue;
			}
			if(!parse_num(&p, &stack_abs)){
				fclose(f);
				seterr(err, errlen, "STACK: expected TOP or address");
				return -1;
			}
			layout->stack = stack_abs;
			continue;
		}
		if(!in_memory){
			fclose(f);
			snprintf(err, (size_t)errlen, "line %d: expected MEMORY block", lineno);
			return -1;
		}
		if(layout->nregions >= (int)(sizeof layout->regions / sizeof layout->regions[0])){
			fclose(f);
			seterr(err, errlen, "too many MEMORY regions");
			return -1;
		}
		/* name base size */
		name = p;
		while(*p && !isspace((unsigned char)*p))
			p++;
		if(*p)
			*p++ = 0;
		p = skipws(p);
		if(!parse_num(&p, &base)){
			fclose(f);
			snprintf(err, (size_t)errlen, "line %d: bad region base", lineno);
			return -1;
		}
		p = skipws(p);
		if(!parse_num(&p, &size)){
			fclose(f);
			snprintf(err, (size_t)errlen, "line %d: bad region size", lineno);
			return -1;
		}
		r = &layout->regions[layout->nregions++];
		{
			size_t i, n = sizeof r->name - 1;
			for(i = 0; i < n && name[i]; i++)
				r->name[i] = name[i];
			r->name[i] = 0;
		}
		r->base = base;
		r->size = size;
	}
	fclose(f);

	if(layout->nregions < 1){
		seterr(err, errlen, "MEMORY script needs at least one region");
		return -1;
	}
	layout->text_base = layout->regions[0].base;
	layout->text_limit = layout->regions[0].size
		? layout->regions[0].base + layout->regions[0].size : 0;
	if(layout->nregions >= 2){
		layout->data_base = layout->regions[1].base;
		layout->data_limit = layout->regions[1].size
			? layout->regions[1].base + layout->regions[1].size : 0;
		layout->have_data_region = 1;
	}else{
		layout->data_base = -1;
		layout->have_data_region = 0;
		layout->data_limit = layout->text_limit;
	}
	if(layout->load_in_text && !layout->have_data_region){
		seterr(err, errlen, "LOAD needs a second MEMORY region for .data/.bss");
		return -1;
	}
	if(layout->fill >= 0 && (!layout->load_in_text || layout->regions[0].size == 0)){
		seterr(err, errlen, "FILL needs LOAD and a sized first region");
		return -1;
	}
	if((layout->image_size || layout->nsegs || layout->nraws) && layout->fill < 0){
		seterr(err, errlen, "IMAGE, SEGMENT and RAW need LOAD and FILL");
		return -1;
	}
	if(layout->load_at && !layout->image_size){
		seterr(err, errlen, "LOAD ... AT needs IMAGE");
		return -1;
	}
	if(layout->image_size && layout->image_size < layout->load_at + layout->regions[0].size){
		seterr(err, errlen, "IMAGE is smaller than the first region");
		return -1;
	}
	if(stack_top){
		r = &layout->regions[layout->nregions - 1];
		if(r->size == 0){
			seterr(err, errlen, "STACK TOP needs a sized region");
			return -1;
		}
		/* Top of region as initial SP (empty stack grows down). */
		layout->stack = r->base + r->size;
	}
	return 0;
}
