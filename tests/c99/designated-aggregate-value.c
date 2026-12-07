/* A designated aggregate member initialised by a compound literal, a
 * conditional of aggregates, or a call (not only by a variable). */
typedef struct { unsigned long start, end; } R;
typedef struct { int count; R range; unsigned long pos; } C;
static R mk(void){ R r = {5, 6}; return r; }
int main(void)
{
	int k = 1;
	R z = {3, 4};
	C a = { .count = 1, .range = (R){.start=1,.end=2}, .pos = 5 };
	C b = { .count = 1, .pos = 5, .range = k ? (R){.start=7,.end=8} : z };
	C c = { .pos = 9, .range = mk() };
	return !(a.range.end == 2 && a.pos == 5 && b.range.start == 7 && c.range.end == 6 && c.pos == 9);
}
