/* 6l's own most basic real job: a real function CALL crossing an
 * object-file boundary - `add()` is only DECLARED here, defined in
 * call_b.l, compiled to a SEPARATE .o and linked in by 6l (obj6.h's
 * own RelPC32 - six_object()'s own externlabel[]/Reloc mechanism,
 * unexercised end to end until 6l existed to actually resolve it).
 * Expected (call_call.exit): add(3,4)+10 = 17. */
extern int add(int, int);
extern void _exit(int);	/* no libc here: alef-cc lowers _exit to exit_group(2) */

void main(void)
{
	_exit(add(3, 4) + 10);
}
