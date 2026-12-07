/* struct Tag { } Tag[1]; + sizeof Tag - musl builtin_tls */
static struct builtin_tls {
	char c;
	void *space[4];
} builtin_tls[1];
int main(void)
{
	builtin_tls[0].c = 7;
	return sizeof(builtin_tls) >= sizeof(struct builtin_tls)
		&& builtin_tls[0].c == 7 ? 0 : 1;
}
