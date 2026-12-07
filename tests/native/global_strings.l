/* Two more real global shapes native.c's six_global() now covers,
 * beyond a plain scalar (see globals.l): a fixed-size array copy-
 * initialized from a string literal (real C's everyday `char arr[] =
 * "text";` - decl.c's applyarray() leaves its own Type's size at 0,
 * only ever meant to come from the initializer), and a pointer
 * initialized FROM one (`char *p = "text";` - the string literal's own
 * real address, not its bytes). Both verified at the raw ELF byte
 * level already (this session): `greet` really holds "hi\0"'s own
 * address, and `arr` really holds a SEPARATE copy of the same bytes.
 * Reading `arr` back through an index (`arr[0]`) or comparing it
 * against `greet` as a bare value both need real array-to-pointer
 * decay inside a function body - a distinct, still-unsupported gap
 * (OADDR/gen_expr()'s own fatal()) - so this program only exercises
 * what's actually wired up today: `greet` is non-null. Expected: 1. */
extern void exit(int);

byte arr[] = "hi";
byte *greet = "hi";

void main(void)
{
	if(greet)
		exit(1);
	exit(0);
}
