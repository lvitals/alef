/*
 * The binary64 soft-float members' shared declarations: the
 * pack/unpack and classification helpers (rtsoft_fbits.l) and the
 * entry points one member calls in another.
 */
void	__z80_fpack(u8 *dst, int sign, int exp, u8 *sig53);
void	__z80_funpack(u8 *a, int *sign, int *exp, u8 *sig);
int	__z80_fisnan(u8 *a);
int	__z80_fisinf(u8 *a);
int	__z80_fiszero(u8 *a);
void	Inf(int s);
void	__z80_dneg(void);
void	__z80_u2d(void);
void	__z80_dadd(void);
void	__z80_f2d(void);
void	__z80_d2f(void);
