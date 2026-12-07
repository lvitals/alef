/* See funcptr_a.l. Expected (funcptr_call.exit... funcptr_a.exit): a
 * table entry pointing at a cross-file function, called through it -
 * triple(5) = 15. */
extern int triple(int);
extern void _exit(int);	/* no libc here: alef-cc lowers _exit to exit_group(2) */

typedef struct { char *name; int (*fn)(int); } Reg;

static const Reg regs[] = {
	{"triple", triple},
	{0, 0}
};

void main(void)
{
	_exit(regs[0].fn(5));
}
