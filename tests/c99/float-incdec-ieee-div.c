static double zero(void){ return 0.0; }
int main(void){
	double d = 5.5, old;
	float f = 1.25f, oldf;
	double *p = &d;
	d--; if(d != 4.5) return 1;
	++d; if(d != 5.5) return 2;
	old = d++; if(old != 5.5 || d != 6.5) return 3;
	old = --d; if(old != 5.5 || d != 5.5) return 4;
	f++; if(f != 2.25f) return 5;
	oldf = f--; if(oldf != 2.25f || f != 1.25f) return 6;
	(*p)++; if(d != 6.5) return 7;
	/* IEEE: division by zero is defined in C */
	{ double inf = 1.0/0.0, nan = 0.0/0.0, z = zero();
	  if(!(inf > 1e308)) return 8;
	  if(nan == nan) return 9;
	  if(1.0/z != inf) return 10; }
	return 0;
}
