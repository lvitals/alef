/*
 * What vfprintf.c and fmt_fp.c share: the modifier flags (unsigned long:
 * '0' is bit 16, past a 16-bit int), the value of the L length prefix
 * fmt_fp reads, and fmt_fp itself.
 */
#define MAX(a,b) ((a)>(b) ? (a) : (b))
#define MIN(a,b) ((a)<(b) ? (a) : (b))

/* Convenient bit representation for modifier flags, which all fall
 * within 31 codepoints of the space character. */

#define ALT_FORM   (1UL<<'#'-' ')
#define ZERO_PAD   (1UL<<'0'-' ')
#define LEFT_ADJ   (1UL<<'-'-' ')
#define PAD_POS    (1UL<<' '-' ')
#define MARK_POS   (1UL<<'+'-' ')
#define GROUPED    (1UL<<'\''-' ')

#define FLAGMASK (ALT_FORM|ZERO_PAD|LEFT_ADJ|PAD_POS|MARK_POS|GROUPED)

/* vfprintf.c's BIGLPRE, the L prefix: what fmt_fp's ps is compared to */
#define PRINTF_BIGLPRE 5

hidden int __fmt_fp(FILE *, long double, int, int, unsigned long, int, int);
#ifdef __ALEF_STDIO_ON_DEMAND
hidden char *__printf_strerror(int);
#endif
