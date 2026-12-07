int main(void){
	int a = -3, b = 7; unsigned u = 0xfffffff0u;
	if(a / 2 != -1) return 1;       /* C truncates toward zero */
	if(b / 2 != 3) return 2;
	if(u / 16 != 0x0fffffffu) return 3;
	if((-7) / 4 != -1) return 4;
	return 0;
}
