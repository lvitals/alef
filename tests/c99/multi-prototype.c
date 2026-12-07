static double pz(double), qz(double);
long ta(), tb(int);
int main(void){ return (int)(pz(2.0) + qz(3.0)) == 11 && ta() == 5 && tb(2) == 4 ? 0 : 1; }
static double pz(double x){ return x*x; }
static double qz(double x){ return x*x - 2.0; }
long ta(){ return 5; }
long tb(int x){ return x*2; }
