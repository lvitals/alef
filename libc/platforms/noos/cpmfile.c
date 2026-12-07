#ifdef __ALEF_PLATFORM_CPM__
/* CP/M 2.2 stdio backend.  BDOS files are addressed by 36-byte FCBs and
 * transferred through a caller-selected 128-byte DMA record. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <ctype.h>
#include "stdio_impl.h"
#include "libc.h"

enum { CPM_FILES = 8, CPM_REC = 128 };

struct cpm_file {
	unsigned char used, readable, writable, append, binary;
	unsigned char fcb[36];
	unsigned char rec[CPM_REC];
	unsigned long pos, size;
};

static struct cpm_file files[CPM_FILES];

extern int __cpm_bdos(int, int);
extern void __alef_csenter(void);
extern void __alef_csleave(void);

static int bdos_dma(struct cpm_file *c, int fn)
{
	int r;
	__alef_csenter();
	__cpm_bdos(26, (int)c->rec);
	r = __cpm_bdos(fn, (int)c->fcb);
	__alef_csleave();
	return r;
}

static int bdos_fcb(struct cpm_file *c, int fn)
{
	int r;
	__alef_csenter();
	r = __cpm_bdos(fn, (int)c->fcb);
	__alef_csleave();
	return r;
}

static void setrec(struct cpm_file *c, unsigned long n)
{
	c->fcb[33] = n;
	c->fcb[34] = n >> 8;
	c->fcb[35] = n >> 16;
}

static int namefcb(unsigned char *f, const char *s)
{
	int i, n, drive = 0;
	const char *p = s;

	memset(f, 0, 36);
	memset(f+1, ' ', 11);
	if (p[0] && p[1] == ':') {
		int d = toupper((unsigned char)p[0]) - 'A' + 1;
		if (d < 1 || d > 16) return -1;
		drive = d;
		p += 2;
	}
	f[0] = drive;
	for (i=0, n=0; *p && *p!='.'; p++) {
		unsigned char ch = toupper((unsigned char)*p);
		if (ch=='/' || ch=='\\' || ch==':' || ch=='*' || ch=='?' || ch<'!') return -1;
		if (n >= 8) return -1;
		f[1+n++] = ch;
	}
	if (!n) return -1;
	if (*p=='.') p++;
	for (n=0; *p; p++) {
		unsigned char ch = toupper((unsigned char)*p);
		if (ch=='.' || ch=='/' || ch=='\\' || ch==':' || ch=='*' || ch=='?' || ch<'!') return -1;
		if (n >= 3) return -1;
		f[9+n++] = ch;
	}
	return 0;
}

static unsigned long filesize(struct cpm_file *c)
{
	unsigned long n;
	if (bdos_fcb(c, 35) == 0xff) return 0;
	n = c->fcb[33] | ((unsigned long)c->fcb[34]<<8) |
		((unsigned long)c->fcb[35]<<16);
	return n * CPM_REC;
}

static int getrec(struct cpm_file *c, unsigned long n)
{
	setrec(c, n);
	return bdos_dma(c, 33) == 0;
}

static int putrec(struct cpm_file *c, unsigned long n)
{
	setrec(c, n);
	return bdos_dma(c, 34) == 0;
}

size_t __cpm_file_read(FILE *f, unsigned char *buf, size_t len)
{
	struct cpm_file *c = &files[f->fd-3];
	size_t done = 0;
	if (!c->readable) { f->flags |= F_ERR; errno = EBADF; return 0; }
	while (done < len && c->pos < c->size) {
		unsigned long rn = c->pos / CPM_REC;
		unsigned off = c->pos % CPM_REC;
		size_t n = CPM_REC-off;
		if (n > len-done) n = len-done;
		if (n > c->size-c->pos) n = c->size-c->pos;
		if (!getrec(c, rn)) { f->flags |= F_EOF; break; }
		memcpy(buf+done, c->rec+off, n);
		c->pos += n; done += n;
	}
	if (!done && c->pos >= c->size) f->flags |= F_EOF;
	return done;
}

size_t __cpm_file_write(FILE *f, const unsigned char *buf, size_t len)
{
	struct cpm_file *c = &files[f->fd-3];
	size_t done = 0;
	if (!c->writable) { f->flags |= F_ERR; errno = EBADF; return 0; }
	/* stdio asks write(NULL,0) to flush f's buffered prefix. */
	if (f->wpos != f->wbase) {
		const unsigned char *p = f->wbase;
		size_t n = f->wpos-f->wbase;
		f->wpos = f->wbase;
		if (__cpm_file_write(f, p, n) != n) return 0;
	}
	if (c->append) c->pos = c->size;
	while (done < len) {
		unsigned long rn = c->pos / CPM_REC;
		unsigned off = c->pos % CPM_REC;
		size_t n = CPM_REC-off;
		if (n > len-done) n = len-done;
		if (off || n != CPM_REC) {
			if (!getrec(c, rn)) memset(c->rec, 0, CPM_REC);
		}
		memcpy(c->rec+off, buf+done, n);
		if (!putrec(c, rn)) { f->flags |= F_ERR; errno = EIO; break; }
		c->pos += n; done += n;
		if (c->pos > c->size) c->size = c->pos;
	}
	f->wend = f->buf + f->buf_size;
	f->wpos = f->wbase = f->buf;
	return done;
}

off_t __cpm_file_seek(FILE *f, off_t off, int whence)
{
	struct cpm_file *c = &files[f->fd-3];
	long base, p;
	if (whence==SEEK_SET) base=0;
	else if (whence==SEEK_CUR) base=c->pos;
	else if (whence==SEEK_END) base=c->size;
	else { errno=EINVAL; return -1; }
	p = base + off;
	if (p < 0) { errno=EINVAL; return -1; }
	c->pos = p;
	f->flags &= ~F_EOF;
	return p;
}

int __cpm_file_close(FILE *f)
{
	struct cpm_file *c = &files[f->fd-3];
	int r;
	/* CP/M records do not carry a byte length.  Text files use the
	 * conventional ^Z marker, which lets a later fopen recover the exact
	 * logical EOF instead of exposing padding from the final record. */
	if (c->writable && !c->binary) {
		unsigned long save = c->pos;
		unsigned char z = 0x1a;
		c->append = 0;
		c->pos = c->size;
		__cpm_file_write(f, &z, 1);
		c->pos = save;
	}
	r = bdos_fcb(c, 16);
	c->used = 0;
	if (r == 0xff) { errno=EIO; return -1; }
	return 0;
}

FILE *__cpm_fopen(const char *name, const char *mode)
{
	struct cpm_file *c = 0;
	FILE *f;
	int i, rd, wr, create, trunc, append;
	if (!mode || !strchr("rwa", *mode)) { errno=EINVAL; return 0; }
	rd = *mode=='r' || strchr(mode,'+')!=0;
	wr = *mode!='r' || strchr(mode,'+')!=0;
	create = *mode=='w' || *mode=='a'; trunc = *mode=='w'; append = *mode=='a';
	for (i=0; i<CPM_FILES; i++) if (!files[i].used) { c=&files[i]; break; }
	if (!c) { errno=EMFILE; return 0; }
	memset(c,0,sizeof *c);
	if (namefcb(c->fcb,name)<0) { errno=EINVAL; return 0; }
	if (trunc) {
		bdos_fcb(c,19);
		if (bdos_fcb(c,22)==0xff) { errno=EIO; return 0; }
	} else if (bdos_fcb(c,15)==0xff) {
		if (!create || bdos_fcb(c,22)==0xff) { errno=ENOENT; return 0; }
	}
	c->used=1; c->readable=rd; c->writable=wr; c->append=append;
	c->binary=strchr(mode,'b')!=0;
	c->size=filesize(c); c->pos=append ? c->size : 0;
	if (!c->binary && c->size) {
		unsigned long at;
		for (at=0; at<c->size; at+=CPM_REC) {
			unsigned j;
			if (!getrec(c,at/CPM_REC)) break;
			for (j=0; j<CPM_REC && at+j<c->size; j++)
				if (c->rec[j]==0x1a) { c->size=at+j; at=c->size; break; }
		}
		c->pos=append ? c->size : 0;
	}
	if (!(f=malloc(sizeof *f + UNGET + BUFSIZ))) { bdos_fcb(c,16); c->used=0; return 0; }
	memset(f,0,sizeof *f);
	if (!rd) f->flags|=F_NORD;
	if (!wr) f->flags|=F_NOWR;
	if (append) f->flags|=F_APP;
	f->fd=3+i; f->buf=(unsigned char *)f+sizeof *f+UNGET; f->buf_size=BUFSIZ;
	f->lbf=EOF; f->read=__cpm_file_read; f->write=__cpm_file_write;
	f->seek=__cpm_file_seek; f->close=__cpm_file_close;
	if (!libc.threaded) f->lock=-1;
	return __ofl_add(f);
}
#endif
