#include <dlfcn.h>
#include <stdio.h>
int main(int argc, char **argv)
{
    void *lib;
    int (*foreign)(int);
    if(argc != 2) return 2;
    lib = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
    if(!lib){ fprintf(stderr, "%s\n", dlerror()); return 1; }
    *(void **)(&foreign) = dlsym(lib, "foreign");
    if(!foreign || foreign(12) != 42) return 1;
    return dlclose(lib) != 0;
}
