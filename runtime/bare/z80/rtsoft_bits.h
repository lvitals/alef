/*
 * Shared Z80 soft-runtime primitives: byte-level helpers over the
 * 8-byte __z80_acc/op/tmp scratch cells (defined once, in
 * rtsoft_data.l). Their bodies are one archive member of their own
 * (rtsoft_bits.l), linked once by whichever wide-arithmetic or
 * soft-float member needs them, instead of a private copy in each.
 *
 * IMPORTANT: never subscript __z80_acc/op/tmp (or pointers into them)
 * with `p[i]`. The Z80 backend promotes int indices to long via those
 * same scratch cells, which would clobber the value being read or
 * written. Walk with pointer increments instead.
 */
typedef unsigned char u8;

extern u8 __z80_acc[8];
extern u8 __z80_op[8];
extern u8 __z80_tmp[8];

void	__z80_bcopy8(u8 *dst, u8 *src);
void	__z80_bclear8(u8 *p);
int	__z80_biszero8(u8 *p);
u8*	__z80_bskip(u8 *p, int n);
int	__z80_bcmp_u8(u8 *a, u8 *b);
void	__z80_bsetbit(u8 *p, int bit);
int	__z80_bgetbit(u8 *p, int bit);
void	__z80_bshl1(u8 *p);
void	__z80_bshr1(u8 *p);
void	__z80_badd8(u8 *dst, u8 *a, u8 *b);
void	__z80_bsub8(u8 *dst, u8 *a, u8 *b);
void	__z80_bnot8(u8 *p);
void	__z80_bneg8(u8 *p);
u8*	__z80_accbyte(int off);
u8*	__z80_opbyte(int off);
