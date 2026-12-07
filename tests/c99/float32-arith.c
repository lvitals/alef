static float addf(float a, float b){ return a + b; }
static float mulf(float a, float b){ return a * b; }
float gf = 2.5f;
static float sfield;
struct S { float a; float b; int c; };
int main(void){
	float x = 1.5f, y = 2.25f, z;
	double d;
	struct S s;
	z = addf(x, y);                          /* 3.75 */
	if(z != 3.75f) return 1;
	if(mulf(x, y) != 3.375f) return 2;
	d = z;                                    /* float -> double */
	if(d != 3.75) return 3;
	z = d * 2.0;                              /* double -> float */
	if(z != 7.5f) return 4;
	if((int)z != 7) return 5;                 /* float -> int */
	z = (float)5;                             /* int -> float */
	if(z != 5.0f) return 6;
	if(gf != 2.5f) return 7;
	gf = gf + 1.0f;  if(gf != 3.5f) return 8;
	s.a = 1.25f; s.b = 2.5f; s.c = 9;
	if(s.a + s.b != 3.75f || s.c != 9) return 9;
	if(sizeof(s) != 12) return 10;
	sfield = -x;  if(sfield != -1.5f) return 11;
	x += 1.0f; if(x != 2.5f) return 12;
	x /= 2.0f; if(x != 1.25f) return 13;
	x *= 4.0; if(x != 5.0f) return 14;       /* mixed precision compound */
	if(!(x > 4.0f)) return 15;
	return 0;
}
