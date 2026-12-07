/* C keeps struct/union/enum tags apart from ordinary identifiers
 * (functions, variables, typedefs): the same spelling may name both. */
#include <sys/stat.h>
#include <sys/statvfs.h>

struct foo { int foo; };
union foo2 { int x; };
enum foo3 { A = 3 };
struct foo *foo;
typedef struct bar bar;
struct bar { int val; };

struct stat;
int stat(const char *, struct stat *);

static int fail;
#define CHECK(c) do { if(!(c)) fail = 1; } while(0)

static int twice(int *p) { return *p * 2; }

static int f(char **arg)
{
	struct stat sb;
	int att;

	att = stat(*arg, &sb);
	CHECK(sb.st_mode != 0 || att != 0);
	return att;
}

static int g(char *path)
{
	struct statvfs stat;		/* variable named like the tag */

	return statvfs(path, &stat) + (stat.f_bsize == 0);
}

int main(void)
{
	struct foo v;
	union foo2 foo2;
	enum foo3 foo3;
	bar b;
	struct bar bb;
	struct tm { int tm_sec; } tm;
	char *path = "/";
	int n = 4;

	v.foo = 1;
	foo = &v;
	CHECK(foo->foo == 1);
	foo2.x = 2;
	foo3 = A;
	CHECK(foo2.x == 2 && foo3 == 3);
	b.val = 5;
	bb.val = 6;
	CHECK(b.val + bb.val == 11);
	tm.tm_sec = 7;
	CHECK((&tm)->tm_sec == 7);
	CHECK(twice(&n) == 8);
	CHECK(f(&path) == 0);
	CHECK(g(path) == 0);
	return fail;
}
