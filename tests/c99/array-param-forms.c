int sum(char (*p)[4], int n);
int sum(char (*p)[4], int n){ int i, j, t = 0; for(i=0;i<n;i++) for(j=0;j<4;j++) t += p[i][j]; return t; }
int rs(int a[restrict], int n){ int i, t = 0; for(i=0;i<n;i++) t += a[i]; return t; }
int st(int a[static 3]){ return a[0]+a[1]+a[2]; }
unsigned long long first(unsigned long long a[2]){ return a[0]; }
/* unnamed, of a type of three words */
unsigned long long last(unsigned long long [], int);
unsigned long long first(unsigned long long [2]);
unsigned long long last(unsigned long long a[], int n){ return a[n - 1]; }
int main(void){ char m[2][4] = {{1,2,3,4},{5,6,7,8}}; int v[3] = {1,2,3};
	unsigned long long w[2] = {7, 9};
	return sum(m,2) == 36 && rs(v,3) == 6 && st(v) == 6 && last(w,2) == 9 && first(w) == 7 ? 0 : 1; }
