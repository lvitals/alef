/* union Tag tag; tag.x ? tag.x : y - musl vfprintf arg.p ternary */
union arg { void *p; unsigned long i; };
static void *pick(union arg arg, void *fallback)
{
	return arg.p ? arg.p : fallback;
}
int main(void)
{
	union arg a;
	char *s = "ok";
	a.p = s;
	return pick(a, 0) == (void *)s && pick(a, s) == (void *)s ? 0 : 1;
}
