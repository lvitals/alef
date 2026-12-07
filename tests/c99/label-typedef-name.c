/* Label whose spelling equals a typedef (separate namespaces). */
typedef int L;
int
main(void)
{
	goto L;
	L:
		return 0;
}
