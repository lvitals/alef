/* Calling through a function POINTER, and taking a function's own
 * address as a value (real C's function-to-pointer decay) - two
 * features that necessarily arrive together: nothing can call through
 * a function-pointer variable/struct member without SOMETHING having
 * put a real function's address into it first.
 *
 * ldo.c's own real trigger (unmodified Lua 5.4), `g->panic(L);` -
 * `panic` a `lua_CFunction`-typed struct member, not a directly-named
 * function. type.c's own `case OCALL` already rewrites any callee
 * whose type is "pointer to function" into `OIND(pointer-expression)`
 * - docall() (native.c) used to fatal() on ANY non-ONAME callee,
 * unconditionally. Fixed by evaluating the pointer expression and
 * calling through it (ACALLR, new - CALL r/m64) instead, keeping the
 * computed address in R10 (a real SysV call-clobbered scratch,
 * outside argregs[]) across the argument-register pop sequence.
 *
 * Separately, `fp = add;`/`callthrough(add, ...)` (a bare function
 * name used as a plain value - type2.c's own tyaddr() auto-decays
 * this into OADDR(name) long before codegen) used to silently compute
 * the WRONG address: gen_expr()'s own OADDR case fell into its
 * existing Global-class branch (globaladdr()/globals[] - real DATA
 * storage, which a function has none of; confirmed by testing, it
 * read back the DATA segment's own base address instead). Fixed with
 * ALEAPC (new - LEA reg,[rip+label]), reusing the exact same rel32-
 * from-labeloff[] machinery a CALL to the same function already uses.
 *
 * Covers: a plain function-pointer parameter (`callthrough`) and a
 * function pointer stored in a struct member (`callmember`, the exact
 * shape ldo.c's own `g->panic` is).
 *
 * Expected: callthrough(add,3,4)=7; o.op=mul; 7*100 +
 * callmember(&o,5,6)(=30) = 730; 730 mod 256 = 218. */
extern void exit(int);

typedef struct
{
	int (*op)(int, int);
} Ops;

int callthrough(int (*fp)(int, int), int a, int b)
{
	return fp(a, b);
}

int callmember(Ops *o, int a, int b)
{
	return o->op(a, b);
}

int add(int a, int b) { return a + b; }
int mul(int a, int b) { return a * b; }

void main(void)
{
	Ops o;
	int r;

	r = callthrough(add, 3, 4);
	o.op = mul;
	r = r*100 + callmember(&o, 5, 6);

	exit(r % 256);
}
