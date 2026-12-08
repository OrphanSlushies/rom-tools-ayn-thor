/* plat.h: the small part of the C library the app uses.
   On Android the declarations are written out here (the build has no NDK headers; these are the
   stable bionic arm64 ABI). On the desktop test build the system headers are used. */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdarg.h>
#include <stdbool.h>

#if defined(__ANDROID__) && !defined(ROMTOOLS_NDK)   /* with the official NDK (ROMTOOLS_NDK) its real headers are used */
typedef long ssize_t;
typedef long off_t;
typedef long time_t;
typedef unsigned int mode_t;
struct timespec { time_t tv_sec; long tv_nsec; };
struct stat {
    unsigned long st_dev, st_ino; unsigned int st_mode, st_nlink, st_uid, st_gid;
    unsigned long st_rdev, __pad1; long st_size; int st_blksize, __pad2; long st_blocks;
    struct timespec st_atim, st_mtim, st_ctim; unsigned int __u4, __u5;
};
struct dirent { uint64_t d_ino; int64_t d_off; unsigned short d_reclen; unsigned char d_type; char d_name[256]; };
struct statvfs {
    unsigned long f_bsize, f_frsize; uint64_t f_blocks, f_bfree, f_bavail, f_files, f_ffree, f_favail;
    unsigned long f_fsid, f_flag, f_namemax; uint32_t __r[6];
};
struct tm { int tm_sec, tm_min, tm_hour, tm_mday, tm_mon, tm_year, tm_wday, tm_yday, tm_isdst; long tm_gmtoff; const char *tm_zone; };
typedef struct DIR DIR;
typedef long pthread_t;
typedef struct { int32_t v[16]; } pthread_mutex_t;   /* bionic uses 40 bytes; zero = initializer */
#define PTHREAD_MUTEX_INITIALIZER {{0}}

void *malloc(size_t); void *calloc(size_t, size_t); void *realloc(void *, size_t); void free(void *);
void *memcpy(void *, const void *, size_t); void *memmove(void *, const void *, size_t);
void *memset(void *, int, size_t); int memcmp(const void *, const void *, size_t);
size_t strlen(const char *); int strcmp(const char *, const char *); int strncmp(const char *, const char *, size_t);
int strcasecmp(const char *, const char *); int strncasecmp(const char *, const char *, size_t);
char *strchr(const char *, int); char *strrchr(const char *, int); char *strstr(const char *, const char *);
int snprintf(char *, size_t, const char *, ...); int vsnprintf(char *, size_t, const char *, va_list);
void qsort(void *, size_t, size_t, int (*)(const void *, const void *));
long strtol(const char *, char **, int); long long strtoll(const char *, char **, int);
char *strerror(int); char *strdup(const char *);
void *bsearch(const void *, const void *, size_t, size_t, int (*)(const void *, const void *));
float sinf(float); float cosf(float);
int open(const char *, int, ...); int close(int); ssize_t read(int, void *, size_t); ssize_t write(int, const void *, size_t);
off_t lseek(int, off_t, int); ssize_t pread(int, void *, size_t, off_t); ssize_t pwrite(int, const void *, size_t, off_t); int fsync(int);
int rename(const char *, const char *); int unlink(const char *); int mkdir(const char *, mode_t); int rmdir(const char *);
int stat(const char *, struct stat *); int lstat(const char *, struct stat *); int fstat(int, struct stat *);
DIR *opendir(const char *); struct dirent *readdir(DIR *); int closedir(DIR *);
int statvfs(const char *, struct statvfs *);
int *__errno(void);
#define errno (*__errno())
int pthread_create(pthread_t *, const void *, void *(*)(void *), void *); int pthread_detach(pthread_t);
int pthread_mutex_lock(pthread_mutex_t *); int pthread_mutex_unlock(pthread_mutex_t *);
int usleep(unsigned int); int clock_gettime(int, struct timespec *);
time_t time(time_t *); struct tm *localtime_r(const time_t *, struct tm *);
int pipe2(int *, int);
#define O_RDONLY 0
#define O_WRONLY 1
#define O_RDWR 2
#define O_CREAT 0100
#define O_EXCL 0200
#define O_TRUNC 01000
#define O_APPEND 02000
#define O_NONBLOCK 04000
#define O_CLOEXEC 02000000
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2
#define S_IFMT 0170000
#define S_IFDIR 0040000
#define S_IFREG 0100000
#define S_ISDIR(m) (((m) & S_IFMT) == S_IFDIR)
#define S_ISREG(m) (((m) & S_IFMT) == S_IFREG)
#define DT_DIR 4
#define DT_REG 8
#define ENOENT 2
#define EINTR 4
#define EEXIST 17
#define EXDEV 18
#define ENOSPC 28
#define EAGAIN 11
#define CLOCK_MONOTONIC 1
/* zlib (a public NDK library) */
typedef struct {
    const unsigned char *next_in; unsigned avail_in; unsigned long total_in;
    unsigned char *next_out; unsigned avail_out; unsigned long total_out;
    const char *msg; void *state; void *zalloc, *zfree, *opaque;
    int data_type; unsigned long adler, reserved;
} z_stream;
int inflateInit2_(z_stream *, int, const char *, int); int inflate(z_stream *, int); int inflateEnd(z_stream *);
unsigned long crc32(unsigned long, const unsigned char *, unsigned);
#define inflateInit2(s, w) inflateInit2_((s), (w), "1.2.13", (int)sizeof(z_stream))
#define Z_OK 0
#define Z_STREAM_END 1
#define Z_BUF_ERROR (-5)
#define Z_NO_FLUSH 0
#else
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdio.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>
#include <time.h>
#include <pthread.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <zlib.h>
#include <math.h>
#endif

static inline double now_s(void) {
    struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + t.tv_nsec / 1e9;
}
