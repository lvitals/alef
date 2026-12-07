typedef unsigned int uint32_t;
#define asuint(f) ((union{float _f; uint32_t _i;}){f})._i
#define asfloat(i) ((union{uint32_t _i; float _f;}){i})._f
#include <stdarg.h>
static double first(int n, ...){ va_list ap; double v; va_start(ap, n); v = va_arg(ap, double); va_end(ap); return v; }
int main(void){
	float x = 1.0f;
	if(asuint(x) != 0x3f800000) return 1;
	if(asfloat(0x40000000) != 2.0f) return 2;
	if(asuint(-2.0f) != 0xc0000000) return 3;
	if(first(1, 2.5f) != 2.5) return 4;      /* float promoted to double through ... */
	return 0;
}
