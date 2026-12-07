static long sc4(long n, long a1, long a2, long a3, long a4){
	unsigned long ret;
	register long r10 __asm__("r10") = a4;
	__asm__ __volatile__ ("syscall" : "=a"(ret) : "a"(n), "D"(a1), "S"(a2),
		"d"(a3), "r"(r10) : "rcx", "r11", "memory");
	return ret;
}
int main(void){
	/* mmap(0, 4096, PROT_READ|WRITE, MAP_PRIVATE|MAP_ANONYMOUS ...) needs a5/a6; use
	 * pipe2-free test: prlimit-free -> use "openat"-less: getcwd(buf,len) has 2 args; use
	 * rt_sigprocmask(SIG_BLOCK=0, NULL, NULL, 8): 4th arg (r10) must be 8 or EINVAL. */
	return sc4(14, 0, 0, 0, 8) == 0 ? 0 : 1;
}
