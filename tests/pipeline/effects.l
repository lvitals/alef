#include <alef.h>

int open(byte*, int, int);
int write(int, byte*, int);
int close(int);

void
main(void)
{
	int fd;
	byte *payload;

	print("pipeline stdout\n");
	fprint(2, "pipeline stderr\n");
	payload = "persistent side effect\n";
	fd = open("pipeline-effect.txt", 577, 0644);
	if(fd < 0)
		terminate("open failed");
	if(write(fd, payload, 23) != 23)
		terminate("write failed");
	close(fd);
}
