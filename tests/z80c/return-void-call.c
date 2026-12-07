/* GNU C: `return f();` in a void function, f void: f runs, then the
 * function returns.
 * expect: 0
 */
static int count;

static void bump(int by) { count += by; }
static void twice(int by) { bump(by); return bump(by); }

int main(void)
{
	twice(3);
	return count == 6 ? 0 : 1;
}
