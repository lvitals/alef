/* while - the backward-jump path (loop top) plus the forward one
 * (loop exit) in gen_stmt()'s OWHILE case, and a nested `{ }` block
 * body (OBLOCK inside the loop, not a bare statement). */
extern void exit(int);

void
main(void)
{
	int sum;
	int i;

	sum = 0;
	i = 1;
	while(i <= 5) {
		sum = sum + i;
		i = i + 1;
	}
	exit(sum);
}
