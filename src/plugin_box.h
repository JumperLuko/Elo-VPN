/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Where a plugin runs on Linux: a program that others wrote, as the same user
 * but with less than the user has. Of the files it has its own folder, and the
 * programs and libraries of the system to read. It cannot talk to the desktop,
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

inline bool allow(int set, uint64_t handled, const char *path, uint64_t what)
{
    int fd = ::open(path, O_PATH | O_CLOEXEC);
    if (fd < 0) return true; // this system does not have it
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
    if (v < 1) return false;
    rules r{ALL_1, 0, v > 5 ? 3u /* other programs: their sockets, their signals */ : 0u};
    if (v > 1) r.files |= REFER;
    if (v > 2) r.files |= TRUNCATE;
    if (v > 4) r.files |= IOCTL_DEV;
    int set = int(syscall(CREATE, &r, v < 4 ? 8 : v < 6 ? 16 : 24, 0));
    if (set < 0) return false;
    bool ok = allow(set, r.files, program, SEE) && allow(set, r.files, data, r.files & ~uint64_t(EXECUTE));
    for (const char *p : {"/usr", "/lib", "/lib64", "/bin", "/sbin", "/etc/ld.so.cache"}) ok = ok && allow(set, r.files, p, SEE);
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
    return false;
#endif
    static const int never[] = {
        __NR_ptrace, __NR_process_vm_readv, __NR_process_vm_writev, __NR_bpf, __NR_perf_event_open, __NR_userfaultfd, __NR_keyctl, __NR_add_key, __NR_request_key,
        __NR_unshare, __NR_setns, __NR_mount, __NR_umount2, __NR_pivot_root, __NR_chroot, __NR_kexec_load, __NR_init_module, __NR_finit_module, __NR_delete_module,
        __NR_tkill, __NR_rt_sigqueueinfo, __NR_rt_tgsigqueueinfo, __NR_setpriority, __NR_sched_setscheduler,
        425, 426, 427, /* io_uring: calls that are not seen here */
        434, 438, 424, /* pidfd: open, take a handle, signal */
        428, 429, 430, 431, 432, 433, 442, /* the new ways to mount */
#ifdef __NR_kcmp
        __NR_kcmp,
#endif
    };
    enum { N = sizeof never / sizeof *never };
    sock_filter f[2 * N + 40];
    unsigned short n = 0;
    auto put = [&](unsigned short code, unsigned k, unsigned char yes = 0, unsigned char no = 0) { f[n++] = {code, yes, no, k}; };
    auto load = [&](size_t at) { put(BPF_LD | BPF_W | BPF_ABS, unsigned(at)); };
    auto same = [&](unsigned k, unsigned char yes, unsigned char no) { put(BPF_JMP | BPF_JEQ | BPF_K, k, yes, no); };
    auto says = [&](unsigned k) { put(BPF_RET | BPF_K, k); };
    const unsigned refuse = SECCOMP_RET_ERRNO | EPERM, first = offsetof(seccomp_data, args);
    load(offsetof(seccomp_data, arch)), same(here, 1, 0), says(SECCOMP_RET_KILL_PROCESS);
    load(offsetof(seccomp_data, nr));
#ifdef __x86_64__
    put(BPF_JMP | BPF_JGE | BPF_K, 0x40000000, 0, 1), says(SECCOMP_RET_KILL_PROCESS); // the same calls by other numbers (x32)
#endif
    for (int c : never) same(unsigned(c), 0, 1), says(refuse);
    if (network) { // IPv4 and IPv6, not raw, and what asks the system for its addresses; never the sockets of other programs
        same(__NR_socket, 0, 9), load(first), same(AF_INET, 2, 0), same(AF_INET6, 1, 0), same(AF_NETLINK, 3, 4);
        load(first + 8), put(BPF_ALU | BPF_AND | BPF_K, 15), same(SOCK_RAW, 1, 0), says(SECCOMP_RET_ALLOW), says(refuse);
    } else same(__NR_socket, 0, 1), says(refuse);
    const std::pair<int, unsigned> own[] = {{__NR_kill, ::getpid()}, {__NR_tgkill, ::getpid()}, {__NR_prlimit64, 0}}; // only on itself, as abort() does
    for (auto [c, who] : own) same(unsigned(c), 0, 4), load(first), same(who, 1, 0), says(refuse), says(SECCOMP_RET_ALLOW);
    says(SECCOMP_RET_ALLOW);
    sock_fprog p{n, f};
    return !prctl(PR_SET_SECCOMP, SECCOMP_MODE_FILTER, &p, 0, 0);
}
// In the child, after fork() and before the program: only calls to the system.
inline bool close_all(int talk)
{
    if (::dup2(talk, 0) != 0 || ::dup2(talk, 1) != 1) return false;
    int none = ::open("/dev/null", O_RDWR | O_CLOEXEC);
    if (none < 0 || ::dup2(none, 2) != 2) return false;
    if (syscall(436 /* close_range */, 3u, ~0u, 0)) for (int i = 3; i < 65536; i++) ::close(i);
    rlimit no = {0, 0}, few = {4096, 4096}, now; // tor wants 1000
    if (!getrlimit(RLIMIT_NOFILE, &now) && now.rlim_max < few.rlim_max) few.rlim_cur = few.rlim_max = now.rlim_max;
    sigset_t s;
    sigemptyset(&s), sigprocmask(SIG_SETMASK, &s, nullptr);
    prctl(PR_SET_PDEATHSIG, SIGKILL); // it never outlives the window
    return !setrlimit(RLIMIT_CORE, &no) && !setrlimit(RLIMIT_NOFILE, &few);
}
}
