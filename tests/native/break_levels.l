/* break N / continue N leave N nested compounds (loops, switch) */
extern void exit(int);

void
main(void)
{
	int i, j, n, r;

	r = 0;
	n = 0;
	for(i = 0; i < 5; i++){
		for(j = 0; j < 5; j++){
			if(j == 3)
				continue 2;
			if(i == 3)
				break 2;
			n++;
		}
		n += 100;
	}
	if(n != 9 || i != 3 || j != 0)
		r = r | 1;

	n = 0;
	for(i = 0; i < 4; i++){
		switch(i){
		case 0:
			n += 1;
			break;
		case 2:
			n += 10;
			break 2;	/* leaves the switch and the loop */
		default:
			n += 100;
		}
		n += 1000;
	}
	if(n != 2111 || i != 2)
		r = r | 2;

	n = 0;
	while(1){
		while(1){
			while(1){
				n++;
				break 3;
			}
			n += 100;
		}
		n += 1000;
	}
	if(n != 1)
		r = r | 4;

	i = 0;
	n = 0;
	do {
		i++;
		for(j = 0; j < 3; j++){
			if(j == 1)
				continue 2;
			n += 1;
		}
		n += 1000;
	} while(i < 3);
	if(n != 3)
		r = r | 8;
	exit(r);
}
