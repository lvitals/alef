/* C99: long long with unsigned int stays signed when uint fits in llong.
 * SQLite SMALLEST_INT64 depends on this; wrong unsigned compare breaks LIMIT. */
typedef long long i64;
#define LARGEST_INT64  (0xffffffff|(((i64)0x7fffffff)<<32))
#define SMALLEST_INT64 (((i64)-1) - LARGEST_INT64)

static int fail;
#define CHECK(c) do { if(!(c)) fail = 1; } while(0)

int main(void)
{
	i64 i;

	CHECK(LARGEST_INT64 == 9223372036854775807LL);
	CHECK(SMALLEST_INT64 == -9223372036854775807LL-1);

	i = 1;
	CHECK(i > SMALLEST_INT64);
	if(i > SMALLEST_INT64) i--;
	CHECK(i == 0);

	i = 5;
	if(i > SMALLEST_INT64) i--;
	CHECK(i == 4);

	/* Same-rank signed/unsigned long still goes unsigned */
	{
		long long s = -1;
		unsigned long long u = 1;
		CHECK((s < u) == 0); /* -1 promoted to ullong is huge */
	}

	return fail;
}
