/* Real bitwise `&`/`|`/`^` (OLAND/OLOR/OXOR - distinct from the
 * short-circuit `&&`/`||`, OCAND/OCOR, which jumpfalse()/jumptrue()
 * already handled with a completely different codegen shape). New
 * AAND/AOR/AXOR opcodes, same reg-reg shape as AADD/ASUB (six.h's
 * own note - Intel's arithmetic/logical opcode block is one uniform
 * pattern, so the byte form comes for free too). 12 & 10 = 8,
 * 12 | 10 = 14, 12 ^ 10 = 6. Expected: 28. */
extern void exit(int);

void main(void)
{
	int a, b;

	a = 12;
	b = 10;
	exit((a & b) + (a | b) + (a ^ b));
}
