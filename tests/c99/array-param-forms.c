int sum(char (*p)[4], int n);
int sum(char (*p)[4], int n){ int i, j, t = 0; for(i=0;i<n;i++) for(j=0;j<4;j++) t += p[i][j]; return t; }
int rs(int a[restrict], int n){ int i, t = 0; for(i=0;i<n;i++) t += a[i]; return t; }
int st(int a[static 3]){ return a[0]+a[1]+a[2]; }
int main(void){ char m[2][4] = {{1,2,3,4},{5,6,7,8}}; int v[3] = {1,2,3};
	return sum(m,2) == 36 && rs(v,3) == 6 && st(v) == 6 ? 0 : 1; }
