/* test driver: t_unarc list|x <outdir> <vol1> [vol2...] */
#include "../app/unarc.h"
#include <stdio.h>
static void on_name(void *c, const char *n, long long s, bool d) { printf("%s\t%lld\t%d\n", n, s, d); }
int main(int argc, char **argv)
{
    UaJob j; memset(&j, 0, sizeof j);
    j.on_name = on_name;
    int rc;
    if (!strcmp(argv[1], "list")) { rc = ua_list((const char *const *)argv + 3, argc - 3, &j); }
    else { rc = ua_extract((const char *const *)argv + 3, argc - 3, argv[2], &j); }
    printf("rc=%d msg=%s\n", rc, j.msg);
    return rc != 0;
}
