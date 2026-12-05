/* ABI probe: the sizes, field offsets and constants the app relies on. test.sh compiles this twice for
   the Thor, once with the hand-written declarations (app/plat.h, app/android_main.c) and once with the
   official NDK headers, and the two lists must be identical. Only built to LLVM IR, never linked. */
#include "../app/android_main.c"
#define O(t, m) (unsigned long)__builtin_offsetof(t, m)
const unsigned long romtools_abi_probe[] = {
    sizeof(struct stat), O(struct stat, st_mode), O(struct stat, st_size), O(struct stat, st_mtim), O(struct stat, st_dev),
    sizeof(struct dirent), O(struct dirent, d_type), O(struct dirent, d_name),
    sizeof(struct statvfs), O(struct statvfs, f_frsize), O(struct statvfs, f_blocks), O(struct statvfs, f_bavail),
    sizeof(struct timespec), sizeof(struct tm), O(struct tm, tm_yday), O(struct tm, tm_gmtoff),
    sizeof(z_stream), O(z_stream, avail_in), O(z_stream, next_out), O(z_stream, avail_out), O(z_stream, msg), O(z_stream, adler),
    sizeof(off_t), sizeof(time_t), sizeof(ssize_t), sizeof(mode_t),
    O_RDONLY, O_WRONLY, O_RDWR, O_CREAT, O_EXCL, O_TRUNC, O_APPEND, O_NONBLOCK, O_CLOEXEC, SEEK_SET, SEEK_END,
    S_IFMT, S_IFDIR, S_IFREG, DT_DIR, DT_REG, ENOENT, EINTR, EEXIST, EXDEV, ENOSPC, EAGAIN, CLOCK_MONOTONIC,
    Z_OK, Z_STREAM_END, Z_BUF_ERROR, Z_NO_FLUSH,
    sizeof(ANativeWindow_Buffer), O(ANativeWindow_Buffer, bits), sizeof(ARect),
    sizeof(ANativeActivityCallbacks), O(ANativeActivityCallbacks, onConfigurationChanged), O(ANativeActivityCallbacks, onLowMemory),
    O(ANativeActivity, vm), O(ANativeActivity, internalDataPath), O(ANativeActivity, sdkVersion), O(ANativeActivity, assetManager), O(ANativeActivity, obbPath),
    sizeof(struct sigaction), O(struct sigaction, sa_flags), O(struct sigaction, sa_mask), O(siginfo_t, si_addr), sizeof(stack_t), O(stack_t, ss_size),
    sizeof(struct itimerspec), SA_SIGINFO, SA_ONSTACK,
    WINDOW_FORMAT_RGBA_8888, WINDOW_FORMAT_RGBX_8888, WINDOW_FORMAT_RGB_565, AWINDOW_FLAG_KEEP_SCREEN_ON, AWINDOW_FLAG_FULLSCREEN,
    AINPUT_EVENT_TYPE_KEY, AINPUT_EVENT_TYPE_MOTION, AINPUT_SOURCE_CLASS_POINTER, AINPUT_SOURCE_CLASS_JOYSTICK, ALOOPER_EVENT_INPUT,
};
/* the hand-written mutex may be larger than bionic's (never smaller) */
const unsigned long romtools_abi_min[] = { sizeof(pthread_mutex_t) };
