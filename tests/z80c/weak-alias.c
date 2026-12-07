/*
 * musl's weak_alias(old, new): another name for a function this unit
 * defines, strong or weak; a weak one yields to a strong definition
 * elsewhere - here there is none, so it is used.
 * expect: 0
 */
#define strong_alias(old, new) \
	extern __typeof(old) new __attribute__((__alias__(#old)))
#define weak_alias(old, new) \
	extern __typeof(old) new __attribute__((__weak__, __alias__(#old)))

static int real(int x) { return x + 1; }
static int nothing(void) { return 0; }

strong_alias(real, other);
weak_alias(nothing, maybe);

int main(void)
{
	if(other(41) != 42)
		return 1;
	return maybe();
}
