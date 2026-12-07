/* Real global variables: a zero-initialized one (counter) written and
 * read from two DIFFERENT functions, plus a scalar-constant-
 * initialized one (base) - proves native.c's globaloff()/six_global()
 * (a real second PT_LOAD, see elf64.c) actually round-trips through
 * the same absolute address from both call sites, not just within one
 * function. Expected: base(100) + counter(2, after two bump() calls
 * starting from 0) = 102. */
extern void exit(int);

int counter;
int base = 100;

void bump(void)
{
	counter = counter + 1;
}

void main(void)
{
	bump();
	bump();
	exit(base + counter);
}
