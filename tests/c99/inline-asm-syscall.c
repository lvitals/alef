static long sc1(long n, long a1){
	unsigned long ret;
	__asm__ __volatile__ ("syscall" : "=a"(ret) : "a"(n), "D"(a1) : "rcx", "r11", "memory");
	return ret;
}
static long sc3(long n, long a1, long a2, long a3){
	unsigned long ret;
	__asm__ __volatile__ ("syscall" : "=a"(ret) : "a"(n), "D"(a1), "S"(a2),
		"d"(a3) : "rcx", "r11", "memory");
	return ret;
}
int main(void){
	char msg[6];
	long n;
	msg[0]='h'; msg[1]='i'; msg[2]='!'; msg[3]='\n';
	n = sc3(1, 1, (long)msg, 4);           /* write(1, msg, 4) */
	if(n != 4) return 1;
	__asm__ __volatile__ ("" ::: "memory");
	return (int)sc1(39, 0) > 0 ? 0 : 2;    /* getpid() > 0 */
}
