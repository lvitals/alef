/* (x == c1) == c2 must compare the 0/1 result of the inner comparison.
 * tree.c once reassociated it as x == (c1 == c2), which is only valid
 * for associative operators; == is commutative but not associative.
 * Also covers the long expression over several live pointers that an
 * early back-end miscomputed. */
static int fail;
#define CHECK(c) do { if(!(c)) fail = 1; } while(0)

int main(void)
{
	const char *p0, *p1, *p2;
	int v0 = 3, r;

	CHECK(((v0 == 3) == 1) == 1);
	CHECK((1 == (v0 == 3)) == 1);
	CHECK((v0 == 4) == 0);
	CHECK((v0 == 3) == 2 ? 0 : 1);
	CHECK((v0 < 4) == 1);
	CHECK(((v0 != 3) == 1) == 0);
	CHECK(((v0 == 3) == (v0 == 3)) == 1);

	p0 = "MOVE"; p1 = "LOADK"; p2 = "GETGLOBAL";
	r = (p0[0]=='M') + (p0[1]=='O') + (p0[2]=='V') + (p0[3]=='E');
	r = r + ((p1[0]=='L') + (p1[1]=='O') + (p1[2]=='A') + (p1[3]=='D') + (p1[4]=='K'))*8;
	r = r + (p2[0]=='G')*512;
	CHECK(r == 556);
	return fail;
}
