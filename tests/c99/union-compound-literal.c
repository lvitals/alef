typedef unsigned long uint64_t;
#define asuint64(f) ((union{double _f; uint64_t _i;}){f})._i
#define asdouble(i) ((union{uint64_t _i; double _f;}){i})._f
#define swapi(v) ((union{unsigned a; int b;}){v}).b
int main(void){
	double x = 1.0;
	if(asuint64(x) != 0x3ff0000000000000UL) return 1;
	if(asdouble(0x4000000000000000UL) != 2.0) return 2;
	if(swapi(7u) != 7) return 3;
	return 0;
}
