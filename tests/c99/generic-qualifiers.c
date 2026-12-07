/* _Generic: qualifiers on pointees are part of the type; top-level qualifiers of the controlling expression are dropped */
#define K(x) _Generic((x), int: 1, const int: 2, int*: 3, const int*: 4, char*: 5, double: 6, float: 7, default: 0)
int main(void){
	int i = 0; const int ci = 0; int *p = &i; const int *cp = &i; char *s = "a"; volatile int vi = 0;
	int r = 0;
	if(K(i) != 1) r |= 1;
	if(K(ci) != 1) r |= 2;      /* lvalue conversion drops const */
	if(K(p) != 3) r |= 4;
	if(K(cp) != 4) r |= 8;
	if(K(s) != 5) r |= 16;
	if(K(1.0) != 6 || K(1.0f) != 7) r |= 32;
	if(K(vi) != 1) r |= 64;
	if(K((long)0) != 0) r |= 128;
	if(_Generic((int)0, int: 10, default: 20) != 10) r |= 256;
	return r ? 1 : 0;
}
