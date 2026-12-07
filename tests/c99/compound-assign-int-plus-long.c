/* int lvalue += long RHS must widen with movsxd, not movsxw.
 * Crossing 0x7fff used to wrap via a 16-bit sign extend (SQLite sorter). */
struct S {
	int iMemory;
	char pad[4];
};

static int fail;
#define CHECK(c) do { if(!(c)) fail = 1; } while(0)

static void add_round8(struct S *p, long nReq)
{
	p->iMemory += (((nReq) + 7) & ~7);
}

int main(void)
{
	struct S s;
	int i;

	s.iMemory = 0x7ff0;
	add_round8(&s, 40); /* ROUND8(40)=40 → 0x7ff0+40 = 0x8018 */
	CHECK(s.iMemory == 0x8018);

	s.iMemory = 0x8000;
	add_round8(&s, 24);
	CHECK(s.iMemory == 0x8000 + 24);

	s.iMemory = 0;
	for(i = 0; i < 2000; i++)
		add_round8(&s, 40);
	CHECK(s.iMemory == 2000 * 40);

	/* unsigned int += long: 32-bit load already zero-extends */
	{
		unsigned int u = 0x8000u;
		u += (long)40;
		CHECK(u == 0x8000u + 40u);
	}

	return fail;
}
