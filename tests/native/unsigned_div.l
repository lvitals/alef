/* Unsigned division/modulo used to always emit signed IDIV (six.h's
 * OLD single AIDIV opcode) regardless of the real operand type -
 * amd64's IDIV treats a dividend with its own top bit set as
 * NEGATIVE, so an `unsigned long` value like ULONG_MAX (all bits set,
 * every real "biggest unsigned value" idiom's own shape) divided by a
 * small positive constant silently came out 0 instead of the real,
 * huge unsigned quotient - confirmed for real: llimits.h's own
 * trigger, unmodified Lua 5.4's `MAX_SIZET / (sizeof(Value)+1)`.
 *
 * Expected: exit(3) - `(ULONG_MAX/9) % 251` computed the real,
 * correctly-unsigned way; the old signed-IDIV bug would have made the
 * dividend read as -1, giving a quotient of 0 and this whole
 * expression 0 instead. */
extern void exit(int);

void main(void)
{
	unsigned long big, q;

	big = ~(unsigned long)0;
	q = big / 9;
	exit((int)(q % 251));
}
