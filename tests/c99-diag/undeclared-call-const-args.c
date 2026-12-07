/* Must be rejected, not crash: a call of an undeclared function whose
 * arguments are constant expressions (left without a type by the error). */
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned long u32;
u8 page, bank;
inline void fill(u8 value)
{
	undeclared(0, page * 256 + bank * (u16)((u32)(8) * (8) * 256 / (256)), 256, value);
}
void use(void)
{
	fill(1);
}
