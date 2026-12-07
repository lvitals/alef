/*
 * CP/M console runtime for the Z80 family: print, fprint, sprint,
 * snprint, seprint, doprint and the va_list forms, over BDOS function
 * 2 (console output). alefc links build/libcpm-<cpu>.a for every
 * hosted (<cpu>-cpm) link, never for *-bare.
 *
 * Z80 data model: int/uint are 16 bits, so the conversions below take
 * 16-bit arguments: %d %i %u %x %X %o %c %s %% with an optional '-'
 * or '0' flag and a field width; %f %e %g (and a precision) through
 * rtcpm_flt.l, linked only for a program that prints a float. %l/%h
 * are accepted and ignored (a 64-bit long argument is NOT supported).
 * "\n" is sent to the console as CR LF, as CP/M expects.
 */
typedef __builtin_va_list va_list;

extern int __cpm_bdos(int, int);
/* libalef's critical section: a formatted line is not cut by another
 * proc's when the timer preempts (and __cpm_sbuf is one for all) */
extern void __alef_csenter(void);
extern void __alef_csleave(void);
/* %f %e %g: rtcpm_flt.l when the program passes a float to a print
 * function, else the BDOS glue's weak stand-in, which returns 0 */
extern int __cpm_fmtflt(float*, int, int, int, int, int);

byte *__cpm_sbuf;	/* sprint/snprint destination, nil = console */
int __cpm_slim;		/* bytes still available in __cpm_sbuf */

void
__cpm_putch(int c)
{
	if(__cpm_sbuf != nil) {
		if(__cpm_slim > 0) {
			*__cpm_sbuf = c;
			__cpm_sbuf++;
			__cpm_slim--;
		}
		return;
	}
	if(c == 10)
		__cpm_bdos(2, 13);
	__cpm_bdos(2, c);
}

void
__cpm_putpad(int n, int c)
{
	while(n > 0) {
		__cpm_putch(c);
		n--;
	}
}

static void
putnum(uint v, uint base, int upper, int neg, int width, int left, int zero)
{
	byte tmp[8];
	int n, i, d;

	n = 0;
	if(v == 0) {
		tmp[0] = '0';
		n = 1;
	}
	while(v != 0) {
		d = v % base;
		if(d < 10)
			tmp[n] = '0' + d;
		else if(upper)
			tmp[n] = 'A' + d - 10;
		else
			tmp[n] = 'a' + d - 10;
		n++;
		v = v / base;
	}
	i = n + neg;
	if(!left && !zero)
		__cpm_putpad(width - i, ' ');
	if(neg)
		__cpm_putch('-');
	if(!left && zero)
		__cpm_putpad(width - i, '0');
	while(n > 0) {
		n--;
		__cpm_putch(tmp[n]);
	}
	if(left)
		__cpm_putpad(width - i, ' ');
}

static void
vfmt(byte *fmt, va_list ap)
{
	int c, width, prec, left, zero, len, v;
	byte *s;
	float d;

	while(*fmt) {
		c = *fmt;
		fmt++;
		if(c != '%') {
			__cpm_putch(c);
			continue;
		}
		width = 0;
		left = 0;
		zero = 0;
		for(;;) {
			if(*fmt == '-')
				left = 1;
			else if(*fmt == '0')
				zero = 1;
			else
				break;
			fmt++;
		}
		while(*fmt >= '0' && *fmt <= '9') {
			width = width * 10 + (*fmt - '0');
			fmt++;
		}
		prec = -1;
		if(*fmt == '.') {
			fmt++;
			prec = 0;
			while(*fmt >= '0' && *fmt <= '9') {
				prec = prec * 10 + (*fmt - '0');
				fmt++;
			}
		}
		while(*fmt == 'l' || *fmt == 'h')
			fmt++;
		c = *fmt;
		if(c == 0)
			break;
		fmt++;
		switch(c) {
		case 'd':
		case 'i':
			v = va_arg(ap, int);
			if(v < 0)
				putnum(0 - v, 10, 0, 1, width, left, zero);
			else
				putnum(v, 10, 0, 0, width, left, zero);
			break;
		case 'u':
			putnum(va_arg(ap, uint), 10, 0, 0, width, left, zero);
			break;
		case 'x':
			putnum(va_arg(ap, uint), 16, 0, 0, width, left, zero);
			break;
		case 'X':
			putnum(va_arg(ap, uint), 16, 1, 0, width, left, zero);
			break;
		case 'o':
			putnum(va_arg(ap, uint), 8, 0, 0, width, left, zero);
			break;
		case 'c':
			__cpm_putch(va_arg(ap, int));
			break;
		case 's':
			s = va_arg(ap, byte*);
			if(s == nil)
				s = "(null)";
			len = 0;
			while(s[len])
				len++;
			if(!left)
				__cpm_putpad(width - len, ' ');
			while(*s) {
				__cpm_putch(*s);
				s++;
			}
			if(left)
				__cpm_putpad(width - len, ' ');
			break;
		case 'f':
		case 'e':
		case 'g':
		case 'E':
		case 'G':
			d = va_arg(ap, float);
			if(!__cpm_fmtflt(&d, c, width, prec, left, zero))
				__cpm_putch('?');
			break;
		default:
			__cpm_putch(c);
			break;
		}
	}
}

void
print(byte *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	__alef_csenter();
	__cpm_sbuf = nil;
	vfmt(fmt, ap);
	__alef_csleave();
	va_end(ap);
}

int
fprint(int fd, byte *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	__alef_csenter();
	__cpm_sbuf = nil;
	vfmt(fmt, ap);
	__alef_csleave();
	va_end(ap);
	return 0;
}

byte*
sprint(byte *buf, byte *fmt, ...)
{
	va_list ap;
	byte *end;

	va_start(ap, fmt);
	__alef_csenter();
	__cpm_sbuf = buf;
	__cpm_slim = 32767;
	vfmt(fmt, ap);
	end = __cpm_sbuf;
	*end = 0;
	__cpm_sbuf = nil;
	__alef_csleave();
	va_end(ap);
	return end;
}

int
snprint(byte *buf, int n, byte *fmt, ...)
{
	va_list ap;
	byte *end;

	if(n <= 0)
		return 0;
	va_start(ap, fmt);
	__alef_csenter();
	__cpm_sbuf = buf;
	__cpm_slim = n - 1;
	vfmt(fmt, ap);
	end = __cpm_sbuf;
	*end = 0;
	__cpm_sbuf = nil;
	__alef_csleave();
	va_end(ap);
	return end - buf;
}

byte*
vseprint(byte *buf, byte *e, byte *fmt, va_list ap)
{
	byte *end;

	if(buf >= e)
		return buf;
	__alef_csenter();
	__cpm_sbuf = buf;
	__cpm_slim = e - buf - 1;
	vfmt(fmt, ap);
	end = __cpm_sbuf;
	*end = 0;
	__cpm_sbuf = nil;
	__alef_csleave();
	return end;
}

byte*
doprint(byte *buf, byte *e, byte *fmt, va_list ap)
{
	return vseprint(buf, e, fmt, ap);
}

byte*
seprint(byte *buf, byte *e, byte *fmt, ...)
{
	va_list ap;
	byte *end;

	va_start(ap, fmt);
	end = vseprint(buf, e, fmt, ap);
	va_end(ap);
	return end;
}

int
vsnprint(byte *buf, int n, byte *fmt, va_list ap)
{
	if(n <= 0)
		return 0;
	return vseprint(buf, buf + n, fmt, ap) - buf;
}

int
vfprint(int fd, byte *fmt, va_list ap)
{
	__alef_csenter();
	__cpm_sbuf = nil;
	vfmt(fmt, ap);
	__alef_csleave();
	return 0;
}
