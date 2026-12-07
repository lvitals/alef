/* A local designated aggregate initializer whose last designator moves
 * backwards must not let implicit zero filling overwrite members which were
 * initialized earlier.  This is the reduced form of vix's Iterator literal. */
extern void exit(int);

typedef struct Fields Fields;
struct Fields {
	long a;
	long b;
	long c;
	long d;
	long e;
};

void main(void)
{
	Fields f;
	int r;

	f = (Fields){ .e = 5, .d = 4, .a = 1, .b = 2, .c = 3 };
	r = 0;
	if(f.a == 1) r += 1;
	if(f.b == 2) r += 2;
	if(f.c == 3) r += 4;
	if(f.d == 4) r += 8;
	if(f.e == 5) r += 16;
	exit(r);
}
