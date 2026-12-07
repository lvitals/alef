/* more than 8 SSE arguments, and integer overflow mixed with SSE arguments */
static double sum10(double a,double b,double c,double d,double e,double f,double g,double h,double i,double j){ return a+2*b+3*c+4*d+5*e+6*f+7*g+8*h+9*i+10*j; }
static double mix(int a,int b,int c,int d,int e,int f,int g,int h,double x,double y,double z,int i9){ return a+b+c+d+e+f+g+h+x*10+y*100+z*1000+i9*10000; }
static double mix2(double a,double b,double c,double d,double e,double f,double g,double h,double i,int k,int l){ return a+b+c+d+e+f+g+h+i*100+k*1000+l*10000; }
int main(void)
{
	if(sum10(1,2,3,4,5,6,7,8,9,10) != 385) return 1;
	if(mix(1,2,3,4,5,6,7,8,0.5,0.25,0.125,9) != 90191) return 2;
	if(mix2(1,2,3,4,5,6,7,8,9,10,11) != 120936) return 3;
	return 0;
}
