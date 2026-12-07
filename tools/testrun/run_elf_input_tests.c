/* Interoperate with real host ELF objects without delegating the link. */
#include "util.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void
run(char **args)
{
    int status;
    if(tr_run_timeout(args, &status, NULL, 60) != 0 || status != 0){
        fprintf(stderr, "FAIL: ELF input command %s\n", args[0]);
        exit(1);
    }
}

int
main(int argc, char **argv)
{
    char work[TR_MaxPath], obj[TR_MaxPath], archive[TR_MaxPath], exe[TR_MaxPath];
    char bad[TR_MaxPath], log[TR_MaxPath], text[4096];
    char loader[TR_MaxPath], shared[TR_MaxPath];
    char *cc, *ar;
    int i, j, k, status;
    FILE *f;
    unsigned char truncated[] = {127, 'E', 'L', 'F', 2, 1, 1};
    if(argc != 2) return 2;
    cc = getenv("HOST_CC"); if(!cc || !*cc) cc = "cc";
    ar = getenv("AR"); if(!ar || !*ar) ar = "ar";
    if(tr_mkdtemp(work, sizeof work, "/tmp/alef-elf-input") != 0) return 1;
    if(!tr_join(obj, sizeof obj, work, "/foreign.o") ||
       !tr_join(archive, sizeof archive, work, "/foreign.a") ||
       !tr_join(exe, sizeof exe, work, "/test") ||
       !tr_join(bad, sizeof bad, work, "/bad.o") ||
       !tr_join(log, sizeof log, work, "/bad.log") ||
       !tr_join(loader, sizeof loader, work, "/loader") ||
       !tr_join(shared, sizeof shared, work, "/foreign.so")) return 1;
    {
        char *compile[] = {cc, "tests/link/elf-input-loader.c", "-ldl", "-o", loader, NULL};
        run(compile);
    }
    for(i = 0; i < 2; i++){
        char *compile[] = {cc, "-fPIC", "-O0", "-ffunction-sections", "-fdata-sections",
            i ? "-fno-plt" : "-fplt", "-c", "tests/link/elf-input-foreign.c", "-o", obj, NULL};
        char *pack[] = {ar, "rcs", archive, obj, NULL};
        run(compile);
        run(pack);
        for(j = 0; j < 2; j++)
            for(k = 0; k < 2; k++){
                char *link[] = {argv[1], j ? "-no-pie" : "-pie",
                    "tests/link/elf-input-main.c", k ? archive : obj, "-o", exe, NULL};
                char *execute[] = {exe, NULL};
                run(link);
                run(execute);
            }
        {
            char *link[] = {argv[1], "-shared", "-fPIC", "tests/link/elf-input-main.c", archive, "-o", shared, NULL};
            char *execute[] = {loader, shared, NULL};
            run(link);
            run(execute);
        }
    }
    f = fopen(bad, "wb");
    if(!f) return 1;
    fwrite(truncated, 1, sizeof truncated, f);
    fclose(f);
    {
        char *link[] = {argv[1], "tests/link/elf-input-main.c", bad, "-o", exe, NULL};
        if(tr_run(link, &status, log) != 0 || status == 0 ||
           tr_readfile(log, text, sizeof text) < 0 || !strstr(text, "ELF64")){
            fprintf(stderr, "FAIL: malformed ELF input was not diagnosed\n");
            return 1;
        }
    }
    tr_rmtree(work);
    puts("10 ELF object/archive/shared-library interoperability cases and malformed-input rejection passed");
    return 0;
}
