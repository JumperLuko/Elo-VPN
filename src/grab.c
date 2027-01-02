/* SPDX-License-Identifier: GPL-3.0-or-later */
/* enlace-grab: reads the pictures of a shared screen off the graphics card, with
 * OpenGL, as OBS does. GNOME gives them there as they are on the screen; in plain
 * memory it has to paint everything once more, which also goes wrong for windows
 * that an extension bends. It is a program of its own because it brings the driver
 * of the card in: one that crashes or hangs takes only this with it. It does not
 * touch the part of the card that compresses. See grab.h and capture_grab.h.
 *   enlace-grab      on the standard input the socket, as 3 the memory
 * With GRAB_PRETEND, for the tests, any file is a buffer and there is no card. */
#define MESA_EGL_NO_X11_HEADERS
#define EGL_NO_X11
#include "grab.h"
#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/syscall.h>
#include <unistd.h>
static uint8_t *memory;
#define NO(error_) return s->why = __LINE__, s->error = (uint32_t)(error_), 0
static int fits(const struct grab_ask *q)
{
    return q->w && q->h && q->all_w <= 16384 && q->all_h <= 16384 && q->x <= q->all_w && q->y <= q->all_h && q->w <= q->all_w - q->x && q->h <= q->all_h - q->y &&
           (uint64_t)q->w * q->h * 4 <= GRAB_MEMORY;
}
#ifdef GRAB_PRETEND
static int begin(struct grab_say *s) { return s->n = 1, s->ways[0] = 0, 1; }
static int grab(int fd, const struct grab_ask *q, struct grab_say *s)
{
    static int n;
    const char *after = getenv("GRAB_CRASH"), *stop = getenv("GRAB_HANG"), *no = getenv("GRAB_REFUSE");
    size_t all = q->offset + (size_t)q->row * q->all_h;
    off_t is = lseek(fd, 0, SEEK_END);
    if (++n, after && n > atoi(after)) abort();
    if (stop && n > atoi(stop)) pause();
    if (no || is < 0 || (size_t)is < all || q->row < q->all_w * 4) NO(is < 0 ? errno : is);
    uint8_t *m = mmap(0, all, PROT_READ, MAP_SHARED, fd, 0);
    if (m == MAP_FAILED) NO(errno);
    for (uint32_t y = 0; y < q->h; y++) memcpy(memory + (size_t)y * q->w * 4, m + q->offset + (size_t)(q->y + y) * q->row + q->x * 4, q->w * 4);
    return s->turned = 0, munmap(m, all), 1;
}
#else
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GL/glcorearb.h>
#include <dlfcn.h>
#define BGRA 0x80E1 /* GL_BGRA_EXT */
#define AR24 0x34325241 /* DRM_FORMAT_ARGB8888 */
#define XR24 0x34325258
typedef void (*ImageToTexture)(GLenum, EGLImageKHR);
static PFNEGLCREATEIMAGEKHRPROC create_image;
static PFNEGLDESTROYIMAGEKHRPROC destroy_image;
static PFNEGLQUERYDMABUFMODIFIERSEXTPROC ask_ways;
static ImageToTexture to_texture;
/* nothing is linked: a system without OpenGL has this program too, and it only says no */
#define GL(f) f(GENTEXTURES, GenTextures) f(BINDTEXTURE, BindTexture) f(TEXPARAMETERI, TexParameteri) f(GENFRAMEBUFFERS, GenFramebuffers) f(BINDFRAMEBUFFER, BindFramebuffer) \
    f(FRAMEBUFFERTEXTURE2D, FramebufferTexture2D) f(CHECKFRAMEBUFFERSTATUS, CheckFramebufferStatus) f(GENBUFFERS, GenBuffers) f(BINDBUFFER, BindBuffer) f(BUFFERDATA, BufferData) \
    f(READPIXELS, ReadPixels) f(PIXELSTOREI, PixelStorei) f(MAPBUFFERRANGE, MapBufferRange) f(UNMAPBUFFER, UnmapBuffer) f(GETERROR, GetError) f(GETSTRING, GetString) \
    f(GETSTRINGI, GetStringi) f(GETINTEGERV, GetIntegerv) f(FENCESYNC, FenceSync) f(CLIENTWAITSYNC, ClientWaitSync) f(DELETESYNC, DeleteSync)
#define HAVE(T, n) static PFNGL##T##PROC gl##n;
GL(HAVE)
static PFNEGLGETPROCADDRESSPROC find;
static PFNEGLGETERRORPROC egl_error;
static EGLDisplay d;
static GLuint texture, frame, buffer;
static size_t room;
static GLenum order = GL_RGBA;
static int has(const char *all, const char *one)
{
    size_t n = strlen(one);
    for (const char *p = all; p && (p = strstr(p, one)); p += n) if ((p == all || p[-1] == ' ') && (!p[n] || p[n] == ' ')) return 1;
    return 0;
}
static int ways(EGLint of, uint64_t *to, int most) /* those that can also be painted on, which is how they are read */
{
    EGLuint64KHR w[256];
    EGLBoolean only[256];
    EGLint n = 0;
    int k = 0;
    if (!ask_ways(d, of, 256, w, only, &n)) return 0;
    for (int i = 0; i < n && k < most; i++) if (!only[i]) to[k++] = w[i];
    return k;
}
static int begin(struct grab_say *s)
{
    void *l = dlopen("libEGL.so.1", RTLD_NOW | RTLD_LOCAL);
    if (!l || !(find = (PFNEGLGETPROCADDRESSPROC)dlsym(l, "eglGetProcAddress"))) NO(0);
#define E(T, n) PFN##T##PROC n = (PFN##T##PROC)dlsym(l, #n); if (!n) NO(0);
    E(EGLQUERYSTRING, eglQueryString) E(EGLINITIALIZE, eglInitialize) E(EGLBINDAPI, eglBindAPI) E(EGLCREATECONTEXT, eglCreateContext) E(EGLMAKECURRENT, eglMakeCurrent)
    egl_error = (PFNEGLGETERRORPROC)dlsym(l, "eglGetError");
    if (!egl_error) NO(0);
    PFNEGLGETPLATFORMDISPLAYEXTPROC display = (PFNEGLGETPLATFORMDISPLAYEXTPROC)find("eglGetPlatformDisplayEXT");
    /* the same card as the desktop: the one that it says to its programs */
    const char *card = getenv("GRAB_CARD"); /* the tests */
    void *g = card ? dlopen("libgbm.so.1", RTLD_NOW) : 0;
    void *(*device)(int) = g ? (void *(*)(int))dlsym(g, "gbm_create_device") : 0;
    if (!display || (d = device ? display(EGL_PLATFORM_GBM_KHR, device(open(card, O_RDWR | O_CLOEXEC)), 0) : display(EGL_PLATFORM_WAYLAND_EXT, EGL_DEFAULT_DISPLAY, 0)) == EGL_NO_DISPLAY) NO(0);
    if (!eglInitialize(d, 0, 0)) NO(egl_error());
    const char *e = eglQueryString(d, EGL_EXTENSIONS);
    if (!has(e, "EGL_EXT_image_dma_buf_import_modifiers") || !has(e, "EGL_KHR_surfaceless_context") || !has(e, "EGL_KHR_no_config_context")) NO(0);
    const EGLint three[] = {EGL_CONTEXT_MAJOR_VERSION_KHR, 3, EGL_NONE};
    EGLContext c;
    if (!eglBindAPI(EGL_OPENGL_ES_API) || (c = eglCreateContext(d, EGL_NO_CONFIG_KHR, EGL_NO_CONTEXT, three)) == EGL_NO_CONTEXT || !eglMakeCurrent(d, EGL_NO_SURFACE, EGL_NO_SURFACE, c)) NO(egl_error());
#define FIND(T, n) if (!(gl##n = (PFNGL##T##PROC)find("gl" #n))) NO(0);
    GL(FIND)
    create_image = (PFNEGLCREATEIMAGEKHRPROC)find("eglCreateImageKHR"), destroy_image = (PFNEGLDESTROYIMAGEKHRPROC)find("eglDestroyImageKHR");
    ask_ways = (PFNEGLQUERYDMABUFMODIFIERSEXTPROC)find("eglQueryDmaBufModifiersEXT"), to_texture = (ImageToTexture)find("glEGLImageTargetTexture2DOES");
    /* the driver of NVIDIA does not wait by itself until the desktop is done with a picture */
    const char *who = (const char *)glGetString(GL_VENDOR);
    if (!create_image || !destroy_image || !ask_ways || !to_texture || !who || !strncmp(who, "NVIDIA", 6)) NO(0);
    GLint n = 0;
    glGetIntegerv(GL_NUM_EXTENSIONS, &n);
    for (GLint i = 0; i < n; i++) if (!strcmp((const char *)glGetStringi(GL_EXTENSIONS, (GLuint)i), "GL_EXT_read_format_bgra")) order = BGRA;
    uint64_t a[256], b[256];
    int na = ways(AR24, a, 256), nb = ways(XR24, b, 256);
    for (int i = 0; i < na; i++) for (int k = 0; k < nb && s->n < GRAB_WAYS; k++) if (a[i] == b[k]) { s->ways[s->n++] = a[i]; break; }
    glGenTextures(1, &texture), glGenFramebuffers(1, &frame), glGenBuffers(1, &buffer);
    if (s->n && !glGetError()) return 1;
    NO(s->n);
}
static int grab(int fd, const struct grab_ask *q, struct grab_say *s)
{
    const EGLint is[] = {EGL_WIDTH, (EGLint)q->all_w, EGL_HEIGHT, (EGLint)q->all_h, EGL_LINUX_DRM_FOURCC_EXT, AR24, EGL_DMA_BUF_PLANE0_FD_EXT, fd, EGL_DMA_BUF_PLANE0_OFFSET_EXT, (EGLint)q->offset,
        EGL_DMA_BUF_PLANE0_PITCH_EXT, (EGLint)q->row, EGL_DMA_BUF_PLANE0_MODIFIER_LO_EXT, (EGLint)(uint32_t)q->way, EGL_DMA_BUF_PLANE0_MODIFIER_HI_EXT, (EGLint)(uint32_t)(q->way >> 32), EGL_NONE};
    const size_t all = (size_t)q->w * q->h * 4;
    EGLImageKHR i = create_image(d, EGL_NO_CONTEXT, EGL_LINUX_DMA_BUF_EXT, 0, is);
    if (i == EGL_NO_IMAGE_KHR) NO(egl_error());
    int ok = 0;
    GLenum e, is_it = 0;
    glBindTexture(GL_TEXTURE_2D, texture), glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST), to_texture(GL_TEXTURE_2D, i);
    glBindFramebuffer(GL_FRAMEBUFFER, frame), glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    if (!(e = glGetError()) && (is_it = glCheckFramebufferStatus(GL_FRAMEBUFFER)) == GL_FRAMEBUFFER_COMPLETE) {
        glBindBuffer(GL_PIXEL_PACK_BUFFER, buffer), glPixelStorei(GL_PACK_ALIGNMENT, 4);
        if (room != all) glBufferData(GL_PIXEL_PACK_BUFFER, (GLsizeiptr)all, 0, GL_STREAM_READ), room = all;
        glReadPixels((GLint)q->x, (GLint)q->y, (GLsizei)q->w, (GLsizei)q->h, order, GL_UNSIGNED_BYTE, 0); /* the card does it by itself, from here to there */
        GLsync done = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
        GLenum now = done ? glClientWaitSync(done, GL_SYNC_FLUSH_COMMANDS_BIT, 2000000000) : GL_WAIT_FAILED;
        if (done) glDeleteSync(done);
        const void *m = now == GL_ALREADY_SIGNALED || now == GL_CONDITION_SATISFIED ? glMapBufferRange(GL_PIXEL_PACK_BUFFER, 0, (GLsizeiptr)all, GL_MAP_READ_BIT) : 0;
        if (m) memcpy(memory, m, all), ok = glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
        glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0), destroy_image(d, i);
    s->turned = order == GL_RGBA;
    if (!e) e = glGetError();
    if (ok && !e) return 1;
    NO(e ? e : is_it);
}
#endif
static int say(struct grab_say *s) { return send(0, s, sizeof *s, MSG_NOSIGNAL) == (ssize_t)sizeof *s; }
int main(void)
{
    struct grab_say s = {'F', 0, 0, 0, 0, {0}};
#ifdef __NR_close_range
    syscall(__NR_close_range, 4, ~0u, 0); /* nothing else came along */
#endif
    prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0);
    memory = mmap(0, GRAB_MEMORY, PROT_READ | PROT_WRITE, MAP_SHARED, 3, 0);
    if (memory == MAP_FAILED || !begin(&s)) s.what = 'X', s.n = 0;
    if (!say(&s) || s.what == 'X') return 3;
    for (;;) {
        struct grab_ask q;
        struct iovec v = {&q, sizeof q};
        union { char b[CMSG_SPACE(sizeof(int))]; struct cmsghdr h; } c;
        struct msghdr m = {0, 0, &v, 1, c.b, sizeof c.b, 0};
        ssize_t n = recvmsg(0, &m, MSG_CMSG_CLOEXEC);
        int fd = -1;
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return 0; /* the window hung up */
        struct cmsghdr *h = CMSG_FIRSTHDR(&m);
        if (h && h->cmsg_level == SOL_SOCKET && h->cmsg_type == SCM_RIGHTS && h->cmsg_len == CMSG_LEN(sizeof fd)) memcpy(&fd, CMSG_DATA(h), sizeof fd);
        memset(&s, 0, sizeof s), s.what = n == (ssize_t)sizeof q && fd >= 0 && fits(&q) && grab(fd, &q, &s) ? 'D' : 'X';
        if (fd >= 0) close(fd);
        if (!say(&s)) return 0;
    }
}
