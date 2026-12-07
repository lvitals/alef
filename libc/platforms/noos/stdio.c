/*
 * stdio's backend where there is no operating system: the console is
 * the platform's (libalef's __alef_putc and __alef_getc). Standard
 * output and error write to it, standard input reads it a line at a
 * time, and nothing seeks or closes. CP/M's console ends a line with
 * CR LF.
 */
#include <errno.h>
#include "stdio_impl.h"

void __alef_putc(int);
int __alef_getc(void);

static void conout(const unsigned char *p, size_t n)
{
	for (; n > 0; n--, p++) {
#ifdef __ALEF_PLATFORM_CPM__
		if (*p == '\n')
			__alef_putc('\r');
#endif
		__alef_putc(*p);
	}
}

size_t __stdio_write(FILE *f, const unsigned char *buf, size_t len)
{
	if (f->fd != 1 && f->fd != 2) {
		f->wpos = f->wbase = f->wend = 0;
		f->flags |= F_ERR;
		return 0;
	}
	conout(f->wbase, f->wpos - f->wbase);
	conout(buf, len);
	f->wend = f->buf + f->buf_size;
	f->wpos = f->wbase = f->buf;
	return len;
}

/* the console is a terminal: standard output stays line buffered */
size_t __stdout_write(FILE *f, const unsigned char *buf, size_t len)
{
	f->write = __stdio_write;
	return __stdio_write(f, buf, len);
}

/* up to a line: into buf (all but its last byte when f is buffered),
 * the rest into f's buffer */
size_t __stdio_read(FILE *f, unsigned char *buf, size_t len)
{
	size_t first = len - !!f->buf_size, cnt = 0;
	int c;

	if (f->fd != 0) {
		f->flags |= F_ERR;
		return 0;
	}
	while (cnt < first + f->buf_size) {
		c = __alef_getc();
		if (c < 0)
			break;
		if (cnt < first)
			buf[cnt] = c;
		else
			f->buf[cnt - first] = c;
		cnt++;
		if (c == '\n')
			break;
	}
	if (cnt == 0) {
		f->flags |= F_EOF;
		return 0;
	}
	if (cnt <= first)
		return cnt;
	cnt -= first;
	f->rpos = f->buf;
	f->rend = f->buf + cnt;
	if (f->buf_size)
		buf[len-1] = *f->rpos++;
	return len;
}

off_t __stdio_seek(FILE *f, off_t off, int whence)
{
	errno = ESPIPE;
	return -1;
}

int __stdio_close(FILE *f)
{
	return 0;
}
