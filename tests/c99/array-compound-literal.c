struct P{int a; int b;};
int sum(struct P *p, int n){ int i, t = 0; for(i=0;i<n;i++) t += p[i].a * 10 + p[i].b; return t; }
int main(void){
	unsigned short *u = (unsigned short [3]){ 7, 8, 9 };
	int *v = (int[]){ 1, 2, 3, 4 };
	int t = sum((struct P[]){ {1,2}, {3,4} }, 2);
	if(u[2] != 9 || u[0] != 7) return 1;
	if(v[3] != 4) return 2;
	return t == 12 + 34 ? 0 : 3;
}
