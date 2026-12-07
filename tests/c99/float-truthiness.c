static int t(double x){ if(x) return 1; return 0; }
static int tf(float x){ return x ? 1 : 0; }
static int tl(long double x){ if(x) return 1; return 0; }
static int nt(double x){ return !x; }
static int both(long double x, double y){ return x && y; }
static int either(float x, long double y){ return x || y; }
int main(void){
	double z = 0.0, nz = -0.0, one = 1.0, nan = 0.0/z;
	if(t(z) || t(nz)) return 1;              /* -0.0 is false */
	if(!t(one) || !t(nan)) return 2;         /* NaN is true */
	if(tf(0.0f) || !tf(0.5f)) return 3;
	if(tl(0.0L) || tl(-0.0L) || !tl(1e-4000L)) return 4;
	if(!nt(nz) || nt(one)) return 5;
	if(both(1.0L, 0.0) || !both(1.0L, 2.0)) return 6;
	if(either(0.0f, 0.0L) || !either(0.0f, 3.0L)) return 7;
	return 0;
}
