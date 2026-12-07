int main(void){
	int d[4] = {0,0,0,0}, s[4] = {1,2,3,4}, n = 4, i, j;
	while (n) n--, d[n] = s[n];
	for (i = 0, j = 3; i < j; i++, j--) ;
	if (d[0]+d[1]+d[2]+d[3] != 10) return 1;
	n = 5, i = 7;
	return (n == 5 && i == 7 && j == 1) ? 0 : 2;
}
