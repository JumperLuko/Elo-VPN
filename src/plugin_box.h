/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Where a plugin runs on Linux: a program that others wrote, as the same user
 * but with less than the user has. Of the files it has its own folder, and its
 * executable and selected system files. It cannot talk to the desktop,
 * to the service of Elo or to other programs, and without "network" it has no
 * Internet either. Landlock does the files and seccomp the rest; no root is
 * needed. Without them the plugin does not start. */
#pragma once
#include <cerrno>
#include <csignal>
#include <cstddef>
#include <cstdint>
#include <fcntl.h>
#include <linux/audit.h>
#include <linux/filter.h>
#include <linux/seccomp.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <utility>

namespace plugin_box {
// The headers of the system may be older than its kernel.
enum { CREATE = 444, ADD_RULE, RESTRICT };
enum : uint64_t { EXECUTE = 1, WRITE_FILE = 2, READ_FILE = 4, READ_DIR = 8, ALL_1 = (1 << 13) - 1, REFER = 1 << 13, TRUNCATE = 1 << 14, IOCTL_DEV = 1 << 15,
                  SEE = EXECUTE | READ_FILE | READ_DIR };
struct rules { uint64_t files, net, scoped; };
struct __attribute__((packed)) path_rule { uint64_t allowed; int32_t parent; };

// Can this system keep a plugin apart?
inline long version() { return syscall(CREATE, nullptr, 0, 1); }
inline bool available()
{
#if defined(__x86_64__) || defined(__aarch64__)
    return version() >= 3 && prctl(PR_GET_SECCOMP, 0, 0, 0, 0) >= 0;
#else
    return false;
#endif
}

inline bool allow(int set, uint64_t handled, const char *path, uint64_t what)
{
    int fd = ::open(path, O_PATH | O_CLOEXEC);
    if (fd < 0) return errno == ENOENT;
    struct stat s;
    if (::fstat(fd, &s) || !S_ISDIR(s.st_mode)) what &= EXECUTE | WRITE_FILE | READ_FILE | TRUNCATE | IOCTL_DEV; // the others are for folders
    path_rule r{what & handled, fd};
    bool ok = !syscall(ADD_RULE, set, 1 /* a path */, &r, 0);
    ::close(fd);
    return ok;
}
// data: the only place where it writes
inline bool files(const char *program, const char *data, bool network)
{
    long v = version();
    if (v < 3) return false; // Need protection against truncation too.
    rules r{ALL_1 | REFER | TRUNCATE, 0, v > 5 ? 3u /* other programs: their sockets, their signals */ : 0u};
    if (v > 4) r.files |= IOCTL_DEV;
    int set = int(syscall(CREATE, &r, v < 4 ? 8 : v < 6 ? 16 : 24, 0));
    if (set < 0) return false;
    bool ok = !chdir(data) && allow(set, r.files, program, SEE) && allow(set, r.files, data, r.files & ~uint64_t(EXECUTE));
    for (const char *p : {"/dev/null", "/dev/zero", "/dev/urandom", "/dev/random"}) ok = ok && allow(set, r.files, p, READ_FILE | WRITE_FILE);
    for (const char *p : {"/etc/resolv.conf", "/etc/hosts", "/etc/nsswitch.conf", "/etc/gai.conf", "/etc/ssl", "/etc/pki", "/etc/ca-certificates", "/run/systemd/resolve", "/etc/localtime"})
        ok = ok && (!network || allow(set, r.files, p, READ_FILE | READ_DIR));
    ok = ok && !prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) && !syscall(RESTRICT, set, 0);
    ::close(set);
    return ok;
}
// What reaches other programs, the kernel or, without network, the Internet.
inline bool calls(bool network)
{
#if defined __x86_64__
    const unsigned here = AUDIT_ARCH_X86_64;
#elif defined __aarch64__
    const unsigned here = AUDIT_ARCH_AARCH64;
#else
    const unsigned here = 0;
    return false;
#endif
    // Like enlace-media, allow threads and reject unrecognised calls by default.
    // Landlock limits openat and permits execution only of this static plugin.
    static const int fine[] = {
        __NR_execve, __NR_read, __NR_write, __NR_readv, __NR_writev, __NR_pread64, __NR_pwrite64, __NR_close,
        __NR_lseek, __NR_fstat, __NR_openat, __NR_fcntl, __NR_getdents64, __NR_mkdirat, __NR_unlinkat, __NR_renameat2,
        __NR_fsync, __NR_fdatasync, __NR_ftruncate, __NR_mmap, __NR_munmap, __NR_mprotect, __NR_mremap, __NR_madvise, __NR_brk,
        __NR_futex, __NR_set_tid_address, __NR_set_robust_list, __NR_rseq, __NR_exit, __NR_exit_group, __NR_rt_sigaction,
        __NR_rt_sigprocmask, __NR_rt_sigreturn, __NR_sigaltstack, __NR_rt_sigsuspend, __NR_sched_yield, __NR_sched_getaffinity,
        __NR_clock_gettime, __NR_clock_nanosleep, __NR_nanosleep, __NR_gettimeofday, __NR_getrandom, __NR_getpid, __NR_gettid,
        __NR_getuid, __NR_geteuid, __NR_getgid, __NR_getegid, __NR_restart_syscall, __NR_ppoll, __NR_pselect6,
#ifdef __x86_64__
        __NR_arch_prctl, __NR_poll, __NR_pause,
#endif
    };
    static const int net[] = {
        __NR_connect, __NR_bind, __NR_getsockname, __NR_getpeername, __NR_sendto, __NR_recvfrom,
        __NR_setsockopt, __NR_getsockopt, __NR_shutdown
    };
    sock_filter f[2 * (sizeof fine + sizeof net) / sizeof(int) + 48];
    unsigned short n = 0;
    auto put = [&](unsigned short code, unsigned k, unsigned char yes = 0, unsigned char no = 0) { f[n++] = {code, yes, no, k}; };
    auto load = [&](size_t at) { put(BPF_LD | BPF_W | BPF_ABS, unsigned(at)); };
    auto same = [&](unsigned k, unsigned char yes, unsigned char no) { put(BPF_JMP | BPF_JEQ | BPF_K, k, yes, no); };
    auto says = [&](unsigned k) { put(BPF_RET | BPF_K, k); };
    const unsigned refuse = SECCOMP_RET_ERRNO | EPERM, first = offsetof(seccomp_data, args);
    load(offsetof(seccomp_data, arch)), same(here, 1, 0), says(SECCOMP_RET_KILL_PROCESS);
    load(offsetof(seccomp_data, nr));
    for (int c : fine) same(unsigned(c), 0, 1), says(SECCOMP_RET_ALLOW);
    same(__NR_clone3, 0, 1), says(SECCOMP_RET_ERRNO | ENOSYS); // glibc falls back to clone
    same(__NR_clone, 0, 4), load(first);
    put(BPF_JMP | BPF_JSET | BPF_K, 0x10000 /* CLONE_THREAD */, 0, 1), says(SECCOMP_RET_ALLOW), says(refuse);
    const std::pair<int, unsigned> own[] = {{__NR_tgkill, ::getpid()}, {__NR_prlimit64, 0}};
    for (auto [c, who] : own) same(unsigned(c), 0, 4), load(first), same(who, 1, 0), says(refuse), says(SECCOMP_RET_ALLOW);
    if (network) {
        for (int c : net) same(unsigned(c), 0, 1), says(SECCOMP_RET_ALLOW);
        same(__NR_socket, 1, 0), says(refuse);
        load(first), same(AF_INET, 2, 0), same(AF_INET6, 1, 0), says(refuse);
        load(first + 8), put(BPF_ALU | BPF_AND | BPF_K, 15);
        same(SOCK_STREAM, 1, 0), same(SOCK_DGRAM, 0, 1), says(SECCOMP_RET_ALLOW);
    }
    says(refuse);
    sock_fprog p{n, f};
    return !prctl(PR_SET_SECCOMP, SECCOMP_MODE_FILTER, &p, 0, 0);
}
// In the child, after fork() and before the program: only calls to the system.
inline bool close_all(int talk)
{
    if (::dup2(talk, 0) != 0 || ::dup2(talk, 1) != 1) return false;
    int none = ::open("/dev/null", O_RDWR | O_CLOEXEC);
    if (none < 0 || ::dup2(none, 2) != 2) return false;
    if (syscall(436 /* close_range */, 3u, ~0u, 0)) return false;
    rlimit no = {0, 0}, few = {256, 256}, now;
    if (!getrlimit(RLIMIT_NOFILE, &now) && now.rlim_max < few.rlim_max) few.rlim_cur = few.rlim_max = now.rlim_max;
    sigset_t s;
    sigemptyset(&s), sigprocmask(SIG_SETMASK, &s, nullptr);
    rlimit memory = {512u << 20, 512u << 20}, space = {64u << 20, 64u << 20};
    return !prctl(PR_SET_PDEATHSIG, SIGKILL) && !setrlimit(RLIMIT_AS, &memory) && !setrlimit(RLIMIT_FSIZE, &space)
        && !setrlimit(RLIMIT_CORE, &no) && !setrlimit(RLIMIT_NOFILE, &few);
}
}
