typedef unsigned long uint64_t;
int main(void){
	uint64_t big = 0xffffffffffffffffULL;
	if(0xffffffffffffffffULL < 1) return 1;          /* unsigned compare: false */
	if(-1ULL < 1) return 2;
	if((0xffffffffffffffffULL >> 1) != 0x7fffffffffffffffUL) return 3;
	if(big / 2 != 0x7fffffffffffffffUL) return 4;    /* runtime division */
	if(0xffffffffffffffffULL / 2 != 0x7fffffffffffffffUL) return 5;   /* folded */
	return 0;
}
