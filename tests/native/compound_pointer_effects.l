/* *E op= r with side effects in E (p++, ++p, calls, indexing): E is evaluated once; pointer ++ steps by the element size */
extern void exit(int);
int calls;
int arr[4];
int *pp;
struct S { int *p; };
struct S ss;
int idx(void){ calls = calls + 1; return 1; }
int *ptr(void){ calls = calls + 1; return &arr[2]; }
int *(*fp)(void);
void main(void){
	int r; int *p; int i; int t[3];
	r = 0;
	p = &arr[0];
	*p++ += 5;               /* arr[0]=5, p=&arr[1] */
	if(arr[0] != 5 || p != &arr[1]) r |= 1;
	*++p += 7;               /* p=&arr[2]; arr[2]=7 */
	if(arr[2] != 7 || p != &arr[2]) r |= 2;
	calls = 0;
	*(&arr[0] + idx()) += 3;
	if(arr[1] != 3 || calls != 1) r |= 4;
	ss.p = &arr[0];
	*ss.p++ -= 1;
	if(arr[0] != 4 || ss.p != &arr[1]) r |= 8;
	calls = 0; fp = ptr;
	*((*fp)()) += 10;
	if(arr[2] != 17 || calls != 1) r |= 16;
	i = 0;
	t[0] = t[1] = t[2] = 0;
	t[i++] += 4;
	if(t[0] != 4 || i != 1) r |= 32;
	exit(r);
}
