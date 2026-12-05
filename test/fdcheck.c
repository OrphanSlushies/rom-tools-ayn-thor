#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <dirent.h>
int __real_close(int); int __real_closedir(DIR *);
int __wrap_close(int fd) { int r = __real_close(fd); if (r < 0 && errno == EBADF) { fprintf(stderr, "DOUBLE CLOSE fd=%d\n", fd); abort(); } return r; }
int __wrap_closedir(DIR *d) { if (!d) { fprintf(stderr, "closedir(NULL)\n"); abort(); } return __real_closedir(d); }
