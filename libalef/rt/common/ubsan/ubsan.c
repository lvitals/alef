/*
 * Undefined-behavior sanitizer runtime: the __ubsan_handle_* entry points
 * of the common UBSan ABI that `alefc -fsanitize=undefined` code calls
 * when a check fails (alef-cc/middle/lower.c emits the checks and their
 * static records).  Reports go to stderr in the usual form
 *
 *	file:line: runtime error: signed integer overflow: ...
 *
 * once per source location.  The plain entries return and the program
 * carries on; the _abort entries (-fno-sanitize-recover) end it.
 * UBSAN_OPTIONS understands halt_on_error=0|1 and exitcode=N.
 *
 * Needs only write(), getenv(), snprintf() (floats) and _exit(): it is
 * linked into programs built against Alef's own libc as well as the
 * host's.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

typedef uintptr_t ValueHandle;

typedef struct SourceLocation {
	const char *file;
	uint32_t line;
	uint32_t column;	/* ~0: already reported */
} SourceLocation;

typedef struct TypeDescriptor {
	uint16_t kind;		/* 0 integer, 1 float, 0xffff other */
	uint16_t info;		/* integer: log2(bit width) << 1 | signed */
	char name[1];
} TypeDescriptor;

typedef struct OverflowData {
	SourceLocation loc;
	const TypeDescriptor *type;
} OverflowData;

typedef struct ShiftOutOfBoundsData {
	SourceLocation loc;
	const TypeDescriptor *lhs;
	const TypeDescriptor *rhs;
} ShiftOutOfBoundsData;

typedef struct TypeMismatchData {
	SourceLocation loc;
	const TypeDescriptor *type;
	unsigned char logalign;
	unsigned char kind;
} TypeMismatchData;

typedef struct VLABoundData {
	SourceLocation loc;
	const TypeDescriptor *type;
} VLABoundData;

typedef struct InvalidValueData {
	SourceLocation loc;
	const TypeDescriptor *type;
} InvalidValueData;

typedef struct FloatCastOverflowData {
	SourceLocation loc;
	const TypeDescriptor *from;
	const TypeDescriptor *to;
} FloatCastOverflowData;

typedef struct OutOfBoundsData {
	SourceLocation loc;
	const TypeDescriptor *array;
	const TypeDescriptor *index;
} OutOfBoundsData;

typedef struct PointerOverflowData {
	SourceLocation loc;
} PointerOverflowData;

typedef struct UnreachableData {
	SourceLocation loc;
} UnreachableData;

typedef struct InvalidBuiltinData {
	SourceLocation loc;
	unsigned char kind;	/* 0 ctz, 1 clz */
} InvalidBuiltinData;

enum { Bufsize = 512 };

typedef struct Buf {
	char s[Bufsize];
	int n;
} Buf;

static void
puts_(Buf *b, const char *s)
{
	while(*s && b->n < Bufsize - 1)
		b->s[b->n++] = *s++;
}

static void
putu(Buf *b, uint64_t v)
{
	char d[24];
	int i;

	i = 0;
	do
		d[i++] = (char)('0' + v % 10);
	while((v /= 10) != 0);
	while(i > 0 && b->n < Bufsize - 1)
		b->s[b->n++] = d[--i];
}

static void
puti(Buf *b, int64_t v)
{
	if(v < 0) {
		puts_(b, "-");
		putu(b, -(uint64_t)v);
	} else
		putu(b, (uint64_t)v);
}

static int
isint(const TypeDescriptor *t)
{
	return t->kind == 0;
}

static int
issigned(const TypeDescriptor *t)
{
	return isint(t) && (t->info & 1) != 0;
}

static unsigned
bits(const TypeDescriptor *t)
{
	return 1u << (t->info >> 1);
}

/* The value of an integer of type t: in the handle when it fits. */
static uint64_t
raw(const TypeDescriptor *t, ValueHandle v)
{
	unsigned w;

	w = bits(t);
	if(w > sizeof(ValueHandle) * 8) {
		if(w == 64)
			return *(const uint64_t*)v;
		return *(const uint32_t*)v;
	}
	if(w < 64)
		v &= ((uint64_t)1 << w) - 1;
	return (uint64_t)v;
}

static int64_t
sval(const TypeDescriptor *t, ValueHandle v)
{
	uint64_t r;
	unsigned w;

	r = raw(t, v);
	w = bits(t);
	if(w < 64 && (r >> (w - 1)) & 1)
		r |= ~(uint64_t)0 << w;
	return (int64_t)r;
}

static int
negative(const TypeDescriptor *t, ValueHandle v)
{
	return issigned(t) && sval(t, v) < 0;
}

static void
putval(Buf *b, const TypeDescriptor *t, ValueHandle v)
{
	if(issigned(t))
		puti(b, sval(t, v));
	else
		putu(b, raw(t, v));
}

static void
putptr(Buf *b, uintptr_t p)
{
	char d[2 * sizeof p];
	int i;

	puts_(b, "0x");
	i = 0;
	do
		d[i++] = "0123456789abcdef"[p & 15];
	while((p >>= 4) != 0);
	while(i > 0 && b->n < Bufsize - 1)
		b->s[b->n++] = d[--i];
}

/* A float of type t: in the handle when it fits, as its bits. */
static void
putfloat(Buf *b, const TypeDescriptor *t, ValueHandle v)
{
	char s[64];
	double d;

	if(t->info == 32) {
		float f;
		uint32_t u = (uint32_t)v;

		memcpy(&f, &u, sizeof f);
		d = f;
	} else if(t->info == 64 && sizeof v >= 8) {
		uint64_t u = (uint64_t)v;

		memcpy(&d, &u, sizeof d);
	} else if(t->info == 64)
		memcpy(&d, (const void*)v, sizeof d);
	else
		d = (double)*(const long double*)v;
	snprintf(s, sizeof s, "%g", d);
	puts_(b, s);
}

static void
puttype(Buf *b, const TypeDescriptor *t)
{
	puts_(b, "'");
	puts_(b, t->name);
	puts_(b, "'");
}

/* UBSAN_OPTIONS=name=value[:,  ]...: value of name, or def. */
static long
option(const char *name, long def)
{
	const char *p, *e;
	size_t n;

	p = getenv("UBSAN_OPTIONS");
	if(p == NULL)
		return def;
	n = strlen(name);
	while(*p) {
		while(*p == ':' || *p == ',' || *p == ' ')
			p++;
		e = p;
		while(*e && *e != ':' && *e != ',' && *e != ' ')
			e++;
		if((size_t)(e - p) > n && strncmp(p, name, n) == 0 && p[n] == '=') {
			if(!strncmp(p + n + 1, "true", 4))
				return 1;
			if(!strncmp(p + n + 1, "false", 5))
				return 0;
			return strtol(p + n + 1, NULL, 0);
		}
		p = e;
	}
	return def;
}

/* Start a report at loc; 0 when that location was already reported. */
static int
begin(Buf *b, SourceLocation *loc)
{
	uint32_t old;

	old = loc->column;
	if(old == ~(uint32_t)0)
		return 0;
	loc->column = ~(uint32_t)0;
	b->n = 0;
	puts_(b, loc->file != NULL ? loc->file : "<unknown>");
	puts_(b, ":");
	putu(b, loc->line);
	if(old != 0) {
		puts_(b, ":");
		putu(b, old);
	}
	puts_(b, ": runtime error: ");
	return 1;
}

static void
end(Buf *b, int fatal)
{
	b->s[b->n++] = '\n';
	(void)!write(2, b->s, (size_t)b->n);
	if(fatal || option("halt_on_error", 0))
		_exit((int)option("exitcode", 1));
}

static void
overflow(OverflowData *d, ValueHandle x, ValueHandle y, const char *op, int fatal)
{
	Buf b;

	if(!begin(&b, &d->loc)) {
		if(fatal)
			_exit((int)option("exitcode", 1));
		return;
	}
	puts_(&b, issigned(d->type) ? "signed" : "unsigned");
	puts_(&b, " integer overflow: ");
	putval(&b, d->type, x);
	puts_(&b, op);
	putval(&b, d->type, y);
	puts_(&b, " cannot be represented in type ");
	puttype(&b, d->type);
	end(&b, fatal);
}

static void
negate(OverflowData *d, ValueHandle x, int fatal)
{
	Buf b;

	if(!begin(&b, &d->loc)) {
		if(fatal)
			_exit((int)option("exitcode", 1));
		return;
	}
	puts_(&b, "negation of ");
	putval(&b, d->type, x);
	puts_(&b, " cannot be represented in type ");
	puttype(&b, d->type);
	puts_(&b, "; cast to an unsigned type to negate this value to itself");
	end(&b, fatal);
}

static void
divrem(OverflowData *d, ValueHandle x, ValueHandle y, int fatal)
{
	Buf b;

	if(!begin(&b, &d->loc)) {
		if(fatal)
			_exit((int)option("exitcode", 1));
		return;
	}
	if(raw(d->type, y) == 0)
		puts_(&b, "division by zero");
	else {
		puts_(&b, "division of ");
		putval(&b, d->type, x);
		puts_(&b, " by -1 cannot be represented in type ");
		puttype(&b, d->type);
	}
	end(&b, fatal);
}

static void
shift(ShiftOutOfBoundsData *d, ValueHandle x, ValueHandle y, int fatal)
{
	Buf b;

	if(!begin(&b, &d->loc)) {
		if(fatal)
			_exit((int)option("exitcode", 1));
		return;
	}
	if(negative(d->rhs, y)) {
		puts_(&b, "shift exponent ");
		putval(&b, d->rhs, y);
		puts_(&b, " is negative");
	} else if(raw(d->rhs, y) >= bits(d->lhs)) {
		puts_(&b, "shift exponent ");
		putval(&b, d->rhs, y);
		puts_(&b, " is too large for ");
		putu(&b, bits(d->lhs));
		puts_(&b, "-bit type ");
		puttype(&b, d->lhs);
	} else if(negative(d->lhs, x)) {
		puts_(&b, "left shift of negative value ");
		putval(&b, d->lhs, x);
	} else {
		puts_(&b, "left shift of ");
		putval(&b, d->lhs, x);
		puts_(&b, " by ");
		putval(&b, d->rhs, y);
		puts_(&b, " places cannot be represented in type ");
		puttype(&b, d->lhs);
	}
	end(&b, fatal);
}

static const char *const accesses[] = {
	"load of", "store to", "reference binding to", "member access within",
	"member call on", "constructor call on", "downcast of", "downcast of",
	"upcast of", "cast to virtual base of", "_Nonnull binding to",
	"dynamic operation on"
};

static void
mismatch(TypeMismatchData *d, ValueHandle p, int fatal)
{
	Buf b;
	uintptr_t align;

	align = (uintptr_t)1 << d->logalign;
	if(p != 0 && (p & (align - 1)) == 0)
		return;		/* only null and misalignment are checked */
	if(!begin(&b, &d->loc)) {
		if(fatal)
			_exit((int)option("exitcode", 1));
		return;
	}
	puts_(&b, d->kind < sizeof accesses / sizeof accesses[0] ? accesses[d->kind] : "access to");
	if(p == 0)
		puts_(&b, " null pointer of type ");
	else {
		puts_(&b, " misaligned address ");
		putptr(&b, p);
		puts_(&b, " for type ");
	}
	puttype(&b, d->type);
	if(p != 0) {
		puts_(&b, ", which requires ");
		putu(&b, align);
		puts_(&b, " byte alignment");
	}
	end(&b, fatal);
}

static void
vlabound(VLABoundData *d, ValueHandle v, int fatal)
{
	Buf b;

	if(!begin(&b, &d->loc)) {
		if(fatal)
			_exit((int)option("exitcode", 1));
		return;
	}
	puts_(&b, "variable length array bound evaluates to non-positive value ");
	putval(&b, d->type, v);
	end(&b, fatal);
}

static void
invalidvalue(InvalidValueData *d, ValueHandle v, int fatal)
{
	Buf b;

	if(!begin(&b, &d->loc)) {
		if(fatal)
			_exit((int)option("exitcode", 1));
		return;
	}
	puts_(&b, "load of value ");
	putval(&b, d->type, v);
	puts_(&b, ", which is not a valid value for type ");
	puttype(&b, d->type);
	end(&b, fatal);
}

static void
floatcast(FloatCastOverflowData *d, ValueHandle v, int fatal)
{
	Buf b;

	if(!begin(&b, &d->loc)) {
		if(fatal)
			_exit((int)option("exitcode", 1));
		return;
	}
	putfloat(&b, d->from, v);
	puts_(&b, " is outside the range of representable values of type ");
	puttype(&b, d->to);
	end(&b, fatal);
}

static void
outofbounds(OutOfBoundsData *d, ValueHandle i, int fatal)
{
	Buf b;

	if(!begin(&b, &d->loc)) {
		if(fatal)
			_exit((int)option("exitcode", 1));
		return;
	}
	puts_(&b, "index ");
	putval(&b, d->index, i);
	puts_(&b, " out of bounds for type ");
	puttype(&b, d->array);
	end(&b, fatal);
}

static void
pointeroverflow(PointerOverflowData *d, ValueHandle base, ValueHandle result, int fatal)
{
	Buf b;

	if(!begin(&b, &d->loc)) {
		if(fatal)
			_exit((int)option("exitcode", 1));
		return;
	}
	if(base == 0 && result == 0)
		puts_(&b, "applying zero offset to null pointer");
	else if(base == 0) {
		puts_(&b, "applying non-zero offset ");
		puti(&b, (int64_t)result);
		puts_(&b, " to null pointer");
	} else if(result == 0) {
		puts_(&b, "applying non-zero offset to non-null pointer ");
		putptr(&b, base);
		puts_(&b, " produced null pointer");
	} else {
		if(((intptr_t)base >= 0) == ((intptr_t)result >= 0))
			puts_(&b, base > result ? "addition of unsigned offset to " :
				"subtraction of unsigned offset from ");
		else
			puts_(&b, "pointer index expression with base ");
		putptr(&b, base);
		puts_(&b, " overflowed to ");
		putptr(&b, result);
	}
	end(&b, fatal);
}

static void
invalidbuiltin(InvalidBuiltinData *d, int fatal)
{
	Buf b;

	if(!begin(&b, &d->loc)) {
		if(fatal)
			_exit((int)option("exitcode", 1));
		return;
	}
	puts_(&b, "passing zero to ");
	puts_(&b, d->kind == 0 ? "ctz()" : "clz()");
	puts_(&b, ", which is not a valid argument");
	end(&b, fatal);
}

void
__ubsan_handle_builtin_unreachable(UnreachableData *d)
{
	Buf b;

	if(begin(&b, &d->loc)) {
		puts_(&b, "execution reached an unreachable program point");
		end(&b, 1);
	}
	_exit((int)option("exitcode", 1));
}

void __ubsan_handle_add_overflow(OverflowData *d, ValueHandle x, ValueHandle y) { overflow(d, x, y, " + ", 0); }
void __ubsan_handle_add_overflow_abort(OverflowData *d, ValueHandle x, ValueHandle y) { overflow(d, x, y, " + ", 1); }
void __ubsan_handle_sub_overflow(OverflowData *d, ValueHandle x, ValueHandle y) { overflow(d, x, y, " - ", 0); }
void __ubsan_handle_sub_overflow_abort(OverflowData *d, ValueHandle x, ValueHandle y) { overflow(d, x, y, " - ", 1); }
void __ubsan_handle_mul_overflow(OverflowData *d, ValueHandle x, ValueHandle y) { overflow(d, x, y, " * ", 0); }
void __ubsan_handle_mul_overflow_abort(OverflowData *d, ValueHandle x, ValueHandle y) { overflow(d, x, y, " * ", 1); }
void __ubsan_handle_negate_overflow(OverflowData *d, ValueHandle x) { negate(d, x, 0); }
void __ubsan_handle_negate_overflow_abort(OverflowData *d, ValueHandle x) { negate(d, x, 1); }
void __ubsan_handle_divrem_overflow(OverflowData *d, ValueHandle x, ValueHandle y) { divrem(d, x, y, 0); }
void __ubsan_handle_divrem_overflow_abort(OverflowData *d, ValueHandle x, ValueHandle y) { divrem(d, x, y, 1); }
void __ubsan_handle_shift_out_of_bounds(ShiftOutOfBoundsData *d, ValueHandle x, ValueHandle y) { shift(d, x, y, 0); }
void __ubsan_handle_shift_out_of_bounds_abort(ShiftOutOfBoundsData *d, ValueHandle x, ValueHandle y) { shift(d, x, y, 1); }
void __ubsan_handle_type_mismatch_v1(TypeMismatchData *d, ValueHandle p) { mismatch(d, p, 0); }
void __ubsan_handle_type_mismatch_v1_abort(TypeMismatchData *d, ValueHandle p) { mismatch(d, p, 1); }
void __ubsan_handle_vla_bound_not_positive(VLABoundData *d, ValueHandle v) { vlabound(d, v, 0); }
void __ubsan_handle_vla_bound_not_positive_abort(VLABoundData *d, ValueHandle v) { vlabound(d, v, 1); }
void __ubsan_handle_load_invalid_value(InvalidValueData *d, ValueHandle v) { invalidvalue(d, v, 0); }
void __ubsan_handle_load_invalid_value_abort(InvalidValueData *d, ValueHandle v) { invalidvalue(d, v, 1); }
void __ubsan_handle_float_cast_overflow(FloatCastOverflowData *d, ValueHandle v) { floatcast(d, v, 0); }
void __ubsan_handle_float_cast_overflow_abort(FloatCastOverflowData *d, ValueHandle v) { floatcast(d, v, 1); }
void __ubsan_handle_out_of_bounds(OutOfBoundsData *d, ValueHandle i) { outofbounds(d, i, 0); }
void __ubsan_handle_out_of_bounds_abort(OutOfBoundsData *d, ValueHandle i) { outofbounds(d, i, 1); }
void __ubsan_handle_pointer_overflow(PointerOverflowData *d, ValueHandle x, ValueHandle r) { pointeroverflow(d, x, r, 0); }
void __ubsan_handle_pointer_overflow_abort(PointerOverflowData *d, ValueHandle x, ValueHandle r) { pointeroverflow(d, x, r, 1); }
void __ubsan_handle_invalid_builtin(InvalidBuiltinData *d) { invalidbuiltin(d, 0); }
void __ubsan_handle_invalid_builtin_abort(InvalidBuiltinData *d) { invalidbuiltin(d, 1); }
