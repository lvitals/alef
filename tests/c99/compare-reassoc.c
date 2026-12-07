/* only associative operators may be reassociated with constants; comparisons never */

volatile int v = 3, w = 4, a = 2, b = 2, c = 1;
int main(void){
	if((v != 3) == 1) return 1;
	if(!((v == 3) != 0)) return 2;
	if((v < 3) == 1) return 3;
	if((v > 3) != 0) return 4;
	if(!((a == b) == c)) return 5;
	if(!((v != 4) == 1)) return 6;
	if(!((v+1)+2 == 6) || !((v*2)*3 == 18)) return 7;
	if(((v&6)&3) != 2 || ((v|4)|1) != 7) return 8;
	if(((v^1)^2) != 0 || ((v-1)-1) != 1) return 9;
	return 0;
}
