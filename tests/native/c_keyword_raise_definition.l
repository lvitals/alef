int raise(int sig)
{
	return sig;
}

int main(void)
{
	return raise(0);
}
