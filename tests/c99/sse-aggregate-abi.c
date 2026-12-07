/* Aggregates of at most 16 bytes containing float/double travel in SSE
 * registers (one per eightbyte); mixed int/float aggregates use one register
 * of each class. Exercises parameters, returns, nested calls and stack spill. */
struct dd { double a, b; };
struct ff { float a, b; };
struct df { double d; long l; };
struct one { double d; };

static struct dd mkdd(double a, double b) { struct dd r; r.a = a; r.b = b; return r; }
static struct ff mkff(float a, float b) { struct ff r; r.a = a; r.b = b; return r; }
static struct df mkdf(double d, long l) { struct df r; r.d = d; r.l = l; return r; }
static struct one mkone(double d) { struct one r; r.d = d; return r; }

static double sumdd(struct dd x) { return x.a * 10 + x.b; }
static float sumff(struct ff x) { return x.a * 10 + x.b; }
static double sumdf(struct df x) { return x.d + x.l; }
static double sumone(struct one x) { return x.d; }
static struct dd swap(struct dd x) { return mkdd(x.b, x.a); }

/* eight doubles use every SSE register; the aggregate then goes on the stack */
static double spill(double a, double b, double c, double d, double e,
		double f, double g, double h, struct dd x)
{
	return a + b + c + d + e + f + g + h + x.a * 100 + x.b * 1000;
}

static double mixed(long i, struct dd x, long j, struct df y, double z)
{
	return i + x.a * 10 + x.b * 100 + j * 1000 + y.d * 10000 + y.l * 100000 + z * 1000000;
}

int
main(void)
{
	struct dd a = mkdd(2.0, 3.0);
	struct ff b = mkff(4.0f, 5.0f);
	struct df c = mkdf(1.5, 6);
	struct one o = mkone(7.0);

	if (sumdd(a) != 23.0)
		return 1;
	if (sumff(b) != 45.0f)
		return 2;
	if (sumdf(c) != 7.5)
		return 3;
	if (sumone(o) != 7.0)
		return 4;
	if (sumdd(swap(a)) != 32.0)
		return 5;
	if (sumdd(mkdd(1.0, 2.0)) != 12.0)
		return 6;
	if (spill(1, 2, 3, 4, 5, 6, 7, 8, a) != 36 + 200 + 3000)
		return 7;
	if (mixed(1, a, 2, c, 3.0) != 1 + 20 + 300 + 2000 + 15000 + 600000 + 3000000)
		return 8;
	return 0;
}
