/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Included by elod.c, before group.h. The conversations that stay on this PC.
 *
 * A file for each friend and for each group, in a folder that only the service
 * reads. What is written is the line that a window gets, each time that a
 * message is new or changed: so the last line with a key is the one that counts,
 * and a window reads the old ones as it reads the new ones. Nothing is kept in
 * the memory of the service: a window asks for one file at a time.
 *
 * Screens and the use of a PC are not messages, and do not stay. Files are only
 * their names and where they are. Who is no longer a friend takes the
 * conversation along, and a network that is only turned off does not. */
#include <dirent.h>
enum { PAST_LINES = 500, PAST_BYTES = 600000, PAST_FILE = 1 << 20, PAST_LINE = 2 * (CHAT_TEXT + CHAT_PATH) + 700 };
static int past_on = 1, past_told, past_known, past_bad, past_sweep, past_seen; /* told: the person knows that they stay; known: the saved state said so; seen: there was a network in this run */
static char *past_out; /* what the order that is being answered wants to read */
static void group_clear(const uint8_t *net); /* group.h */

static void past_dir(char *to, size_t n) { snprintf(to, n, "%s.chats", state_path); }
/* p and a key: a friend; n and the number of a network */
static void past_name(char *to, size_t n, char kind, const uint8_t *id)
{
    past_dir(to, n);
    size_t at = strlen(to), len = kind == 'p' ? 32 : 8;
    if (at + 3 + 2 * len >= n) { *to = 0; return; }
    to[at++] = '/', to[at++] = kind;
    for (size_t i = 0; i < len; i++) at += (size_t)snprintf(to + at, n - at, "%02x", id[i]);
}
static int past_write(const char *path, int how, const char *b, size_t n)
{
#ifdef _WIN32
    (void)path, (void)how, (void)b, (void)n;
    return -1;
#else
    struct stat st;
    char last = '\n';
    int fd = open(path, O_RDWR | O_CREAT | O_CLOEXEC | O_NOFOLLOW | how, 0600), bad = 0;
    if (fd < 0) return -1;
    /* the light went out in the middle of a line: that one is lost, and not the next */
    if (!fstat(fd, &st) && st.st_size && pread(fd, &last, 1, st.st_size - 1) == 1 && last != '\n' && write(fd, "\n", 1) != 1) bad = 1;
    for (ssize_t k; n && !bad; b += k, n -= (size_t)k) if ((k = write(fd, b, n)) <= 0) { bad = 1; break; }
    return close(fd) || bad ? -1 : 0;
#endif
}
/* The newest lines of a file, each message once, with PRE before each one. 0 =
 * there is nothing. The one who calls frees it. */
static char *past_read(const char *path, const char *pre, size_t *len)
{
    struct stat st;
    FILE *f = *path ? fopen(path, "re") : 0;
    char *b = 0, *out = 0, **l = 0;
    size_t n = 0, total = 0, skip = 0, np = strlen(pre);
    int have = 0;
    if (!f) return 0;
    if (!fstat(fileno(f), &st) && S_ISREG(st.st_mode) && st.st_size > 0) {
        if (st.st_size > 2 * PAST_FILE) skip = (size_t)st.st_size - 2 * PAST_FILE; /* somebody else wrote there */
        n = (size_t)st.st_size - skip, b = malloc(n + 1), l = malloc(PAST_LINES * sizeof *l);
        if (b && l && !fseek(f, (long)skip, SEEK_SET)) n = fread(b, 1, n, f);
        else n = 0;
    }
    fclose(f);
    while (n && b[n - 1] != '\n') n--;
    for (char *end = b + n; n && end > b && have < PAST_LINES;) { /* from the newest one */
        char *s = end - 1, *k;
        while (s > b && s[-1] != '\n') s--;
        size_t ln = (size_t)(end - s) - 1;
        end[-1] = 0, end = s;
        int twice = 0, one = strncmp(s, "{\"net", 5) ? 24 : 42; /* KEY","mine" or KEY","peer":"PEER" */
        if (ln > PAST_LINE || strlen(s) != ln || ln < 60 || *s != '{' || s[ln - 1] != '}' || !(k = strstr(s, "\"key\":\"")) || k - s > 30 || strlen(k) < 60 || strspn(k + 7, "0123456789abcdef") != 16) continue;
        for (int i = 0; i < have && !twice; i++) twice = !strncmp(strstr(l[i], "\"key\":\""), k, (size_t)one);
        if (twice) continue;
        if (total + ln + np + 1 > PAST_BYTES) break;
        l[have++] = s, total += ln + np + 1;
    }
    if (have && (out = malloc(total + 1))) {
        size_t at = 0;
        while (have) at += (size_t)sprintf(out + at, "%s%s\n", pre, l[--have]);
        *len = at;
    }
    free(b), free(l);
    return out;
}
static void past_say(char kind, const uint8_t *id, const char *line)
{
    char path[640], tmp[650];
    struct stat st;
    if (!past_on || !*state_path || strstr(line, "\"state\":\"going\"")) return; /* that one has the word that opens the door of a window */
    past_dir(path, sizeof path);
#ifndef _WIN32
    mkdir(path, 0700);
#endif
    past_name(path, sizeof path, kind, id);
    int bad = !*path || past_write(path, O_APPEND, line, strlen(line));
    if (bad && !past_bad) say("cannot save a conversation: %s", strerror(errno));
    if (bad != past_bad) past_bad = bad, dirty = 1;
    if (bad || stat(path, &st) || st.st_size < PAST_FILE) return;
    size_t n = 0;
    char *b = past_read(path, "", &n);
    snprintf(tmp, sizeof tmp, "%s.new", path);
    if (b && (past_write(tmp, O_TRUNC, b, n) || rename(tmp, path))) unlink(tmp);
    free(b);
}
void chat_keep(const uint8_t id[4], const char *line)
{
    for (int i = 0; i < MAX_PEERS; i++) if (peers[i].used && !memcmp(peers[i].id, id, 4)) { past_say('p', peers[i].card.pub, line); return; }
}
static void group_keep(const uint8_t net[8], const char *line) { past_say('n', net, line); }

/* every file of somebody who is not there any more, or all of them */
static void past_clean(int all)
{
    char d[560], path[840];
    past_dir(d, sizeof d);
    DIR *o = opendir(d);
    if (!o) return;
    for (struct dirent *e; (e = readdir(o));) {
        uint8_t id[32];
        const char *s = e->d_name + 1;
        size_t n = *e->d_name == 'p' ? 32 : *e->d_name == 'n' ? 8 : 0;
        int there = 0;
        if (*e->d_name == '.') continue;
        if (n && strlen(s) == 2 * n && unhex(&s, id, (int)n) == (int)n) {
            if (n == 32) there = known_friend(id) || blocked(id);
            for (int i = 0; i < MAX_NETS && n == 8; i++) there |= nets[i].used && (nets[i].state == N_MEMBER || nets[i].state == N_PAUSED) && !memcmp(nets[i].id, id, 8);
        }
        if (all || !there) snprintf(path, sizeof path, "%s/%s", d, e->d_name), unlink(path);
    }
    closedir(o);
}
/* on | off | erase | seen | read WHO | clear WHO: a friend or a network */
static const char *past_order(char *l)
{
    char *who = strchr(l, ' '), path[640];
    if (who) *who++ = 0;
    if (!strcmp(l, "on") || !strcmp(l, "off") || !strcmp(l, "seen")) {
        if (*l != 's') past_on = l[1] == 'n';
        past_told = 1, past_bad = 0, dirty = 1;
        return save_state() ? "save" : NULL;
    }
    if (!strcmp(l, "erase")) return past_clean(1), chat_clear(0), group_clear(0), chat_tell(-1, "cleared -\n"), dirty = 1, NULL;
    if (!who) return "command";
    struct peer *p = peer_find(who);
    struct net *t = p ? 0 : net_by_id(who);
    if (!p && !t) return "unknown";
    past_name(path, sizeof path, p ? 'p' : 'n', p ? p->card.pub : t->id);
    if (!strcmp(l, "read")) {
        size_t n;
        free(past_out), past_out = past_read(path, "past ", &n);
        return NULL;
    }
    if (strcmp(l, "clear")) return "command";
    if (unlink(path) && errno != ENOENT) return "save";
    if (p) chat_clear(p->id);
    else group_clear(t->id);
    snprintf(path, sizeof path, "cleared %02x%02x%02x%02x\n", p ? p->id[0] : t->id[0], p ? p->id[1] : t->id[1], p ? p->id[2] : t->id[2], p ? p->id[3] : t->id[3]);
    return chat_tell(-1, path), dirty = 1, NULL;
}
static void past_save(FILE *f) { fprintf(f, "history %d %d\n", past_on, past_told), past_sweep = 1; }
static int past_load(const char *l)
{
    if (strncmp(l, "history ", 8)) return 0;
    past_known = sscanf(l + 8, "%d %d", &past_on, &past_told) == 2;
    return 1;
}
static int64_t past_tick(void)
{
    int nets_ = 0;
    for (int i = 0; i < MAX_NETS; i++) nets_ |= nets[i].used && (nets[i].state == N_MEMBER || nets[i].state == N_PAUSED);
    if (!past_known) past_known = 1, past_told = !nets_; /* who had networks before this version counted on the opposite */
    past_seen |= nets_;
    if (past_sweep && past_seen) past_sweep = 0, past_clean(0);
    return now + 3600000;
}
static void past_json(char *b, size_t cap, size_t *at)
{
    size_t n = *at;
    ADD(",\"history\":{\"on\":%s,\"told\":%s%s}", past_on ? "true" : "false", past_told ? "true" : "false", past_bad ? ",\"bad\":true" : "");
    *at = n;
}
