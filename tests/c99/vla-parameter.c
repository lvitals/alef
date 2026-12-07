/* Array parameters whose dimension names an earlier parameter (glibc regexec: regmatch_t pmatch[nmatch]) decay to pointers. */
extern int g(unsigned long n, int a[n], int f);
int g(unsigned long n, int a[n], int f) { return a[0] + (int)n + f; }
int h(int n, int a[static n]);
int main(void){ int x[3] = {1,2,3}; return g(3, x, 4) != 8; }
