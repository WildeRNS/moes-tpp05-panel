/* Voice assistant client for the MOES TPP05 panel.
 *
 * Chain: arecord (16 kHz mono, test_mic1 = ch0, a real mic; test_mic3 is a
 *        playback reference) -> local wake word / TCP fallback
 *        -> HA WebSocket assist_pipeline/run (STT -> conversation -> TTS)
 *        -> download TTS audio -> gst-play-1.0/aplay.
 */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <stdarg.h>
#include <stdint.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <fcntl.h>
#include <math.h>
#include <ctype.h>
#include <pthread.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <netdb.h>
#include <arpa/inet.h>

#include "assistant.h"
#include "wake/wake_local.h"

extern const unsigned char wake_chime_wav[];
extern const unsigned int wake_chime_wav_len;

#define A_WAKE_TCP_PORT_DEFAULT 10710
#define A_WS_TIMEOUT 5
#define A_PIPELINE_FILE "/tuya/data/ui/assistant_pipeline"

static char g_ha_host[64];
static int  g_ha_port = 8123;
static char g_ha_token[512];
static char g_wake_host[64];
static int  g_wake_port = A_WAKE_TCP_PORT_DEFAULT;
static pthread_mutex_t g_pipeline_mu = PTHREAD_MUTEX_INITIALIZER;
static char g_pipeline_id[64];

static void alog(const char * fmt, ...)
{
    char msg[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);
    fprintf(stderr, "assistant: %s\n", msg);
    fflush(stderr);
}

/* ---------------- chosen Assist pipeline (set by HA integration) ---------------- */

static int pipeline_id_valid(const char * id)
{
    size_t n = strlen(id);
    if(n == 0 || n >= sizeof g_pipeline_id) return 0;
    for(size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)id[i];
        if(!isalnum(c) && c != '_' && c != '-' && c != '.') return 0;
    }
    return 1;
}

void assistant_pipeline_load(void)
{
    FILE * f = fopen(A_PIPELINE_FILE, "r");
    if(!f) { alog("pipeline: preferred (no selection file)"); return; }
    char line[128] = {0};
    if(!fgets(line, sizeof line, f)) line[0] = 0;
    fclose(f);
    size_t n = strlen(line);
    while(n && (line[n - 1] == '\n' || line[n - 1] == '\r' || line[n - 1] == ' ' || line[n - 1] == '\t')) line[--n] = 0;
    char * p = line;
    while(*p == ' ' || *p == '\t') p++;
    if(!pipeline_id_valid(p)) {
        pthread_mutex_lock(&g_pipeline_mu);
        g_pipeline_id[0] = 0;
        pthread_mutex_unlock(&g_pipeline_mu);
        alog("pipeline: preferred (empty/invalid selection file)");
        return;
    }
    pthread_mutex_lock(&g_pipeline_mu);
    snprintf(g_pipeline_id, sizeof g_pipeline_id, "%s", p);
    pthread_mutex_unlock(&g_pipeline_mu);
    alog("pipeline: %s (loaded)", p);
}

int assistant_set_pipeline(const char * id)
{
    if(!id) id = "";
    if(id[0] && !pipeline_id_valid(id)) return 0;
    pthread_mutex_lock(&g_pipeline_mu);
    snprintf(g_pipeline_id, sizeof g_pipeline_id, "%s", id);
    pthread_mutex_unlock(&g_pipeline_mu);
    FILE * f = fopen(A_PIPELINE_FILE ".tmp", "w");
    if(!f) { alog("pipeline: cannot write selection file"); return 0; }
    if(id[0]) fprintf(f, "%s\n", id);
    int ok = fflush(f) == 0 && !ferror(f);
    fclose(f);
    if(!ok) { unlink(A_PIPELINE_FILE ".tmp"); return 0; }
    chmod(A_PIPELINE_FILE ".tmp", 0600);
    if(rename(A_PIPELINE_FILE ".tmp", A_PIPELINE_FILE) != 0) {
        unlink(A_PIPELINE_FILE ".tmp");
        alog("pipeline: cannot store selection file");
        return 0;
    }
    alog("pipeline: %s (selected)", id[0] ? id : "preferred");
    return 1;
}

void assistant_pipeline_get(char * out, size_t n)
{
    if(!out || n == 0) return;
    pthread_mutex_lock(&g_pipeline_mu);
    snprintf(out, n, "%s", g_pipeline_id);
    pthread_mutex_unlock(&g_pipeline_mu);
}

/* ---------------- sockets ---------------- */

static int tcp_connect(const char * host, int port, int io_timeout)
{
    struct addrinfo hints; memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    char ps[16]; snprintf(ps, sizeof ps, "%d", port);
    struct addrinfo * res = NULL;
    if(getaddrinfo(host, ps, &hints, &res) != 0 || !res) return -1;
    int fd = -1;
    for(struct addrinfo * ai = res; ai; ai = ai->ai_next) {
        fd = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
        if(fd < 0) continue;
        int flags = fcntl(fd, F_GETFL, 0);
        fcntl(fd, F_SETFL, flags | O_NONBLOCK);
        int rc = connect(fd, ai->ai_addr, ai->ai_addrlen);
        if(rc != 0 && errno == EINPROGRESS) {
            fd_set wf; FD_ZERO(&wf); FD_SET(fd, &wf);
            struct timeval tv = { 3, 0 };
            rc = select(fd + 1, NULL, &wf, NULL, &tv);
            if(rc > 0) {
                int err = 0; socklen_t el = sizeof err;
                getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &el);
                if(err == 0) rc = 0; else { errno = err; rc = -1; }
            } else rc = -1;
        }
        if(rc == 0) {
            fcntl(fd, F_SETFL, flags);
            struct timeval tv = { io_timeout, 0 };
            setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
            setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
            break;
        }
        close(fd); fd = -1;
    }
    freeaddrinfo(res);
    return fd;
}

static bool send_all(int fd, const void * buf, size_t n)
{
    const unsigned char * p = buf;
    while(n > 0) {
        ssize_t r = send(fd, p, n, MSG_NOSIGNAL);
        if(r < 0) {
            if(errno == EINTR) continue;
            return false;
        }
        p += r; n -= (size_t)r;
    }
    return true;
}

static bool recv_exact(int fd, void * buf, size_t n)
{
    unsigned char * p = buf;
    while(n > 0) {
        ssize_t r = recv(fd, p, n, 0);
        if(r <= 0) {
            if(r < 0 && errno == EINTR) continue;
            return false;
        }
        p += r; n -= (size_t)r;
    }
    return true;
}

/* ---------------- JSON helpers ---------------- */

static bool jget(const char * json, const char * key, char * out, size_t n)
{
    char pat[96];
    snprintf(pat, sizeof pat, "\"%s\"", key);
    const char * p = strstr(json, pat);
    if(!p) return false;
    p += strlen(pat);
    while(*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
    if(*p != ':') return false;
    p++;
    while(*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
    size_t o = 0;
    if(*p == '"') {
        p++;
        while(*p && *p != '"' && o < n - 1) {
            if(*p == '\\' && p[1]) p++;
            out[o++] = *p++;
        }
    } else {
        while(*p && *p != ',' && *p != '}' && *p != ']' && o < n - 1) out[o++] = *p++;
    }
    out[o] = 0;
    return true;
}

static int jget_int(const char * json, const char * key, int def)
{
    char v[32];
    if(!jget(json, key, v, sizeof v)) return def;
    return atoi(v);
}

static bool jget_plain_speech(const char * json, char * out, size_t n)
{
    const char * p = strstr(json, "\"plain\"");
    if(!p) return false;
    return jget(p, "speech", out, n);
}

static void assist_ui_fail(const char * text)
{
    if(text && text[0]) assistant_ui_set_heard(text);
    assistant_ui_set_state(ASSIST_UI_ERROR);
}

/* ---------------- WebSocket client ---------------- */

static int ws_open(void)
{
    int fd = tcp_connect(g_ha_host, g_ha_port, A_WS_TIMEOUT);
    if(fd < 0) return -1;
    char req[512];
    int rn = snprintf(req, sizeof req,
        "GET /api/websocket HTTP/1.1\r\n"
        "Host: %s:%d\r\n"
        "Upgrade: websocket\r\n"
        "Connection: Upgrade\r\n"
        "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n"
        "Sec-WebSocket-Version: 13\r\n\r\n",
        g_ha_host, g_ha_port);
    if(rn <= 0 || !send_all(fd, req, (size_t)rn)) { close(fd); return -1; }
    char hdr[2048]; size_t hl = 0;
    while(hl < sizeof hdr - 1) {
        char c;
        ssize_t r = recv(fd, &c, 1, 0);
        if(r <= 0) break;
        hdr[hl++] = c;
        if(hl >= 4 && memcmp(hdr + hl - 4, "\r\n\r\n", 4) == 0) break;
    }
    hdr[hl] = 0;
    if(!strstr(hdr, " 101 ")) { close(fd); return -1; }
    return fd;
}

static bool ws_send(int fd, int opcode, const unsigned char * data, size_t len)
{
    unsigned char hdr[14];
    size_t hl = 0;
    hdr[hl++] = (unsigned char)(0x80 | opcode);
    if(len < 126) {
        hdr[hl++] = (unsigned char)(0x80 | len);
    } else if(len < 65536) {
        hdr[hl++] = 0x80 | 126;
        hdr[hl++] = (unsigned char)(len >> 8);
        hdr[hl++] = (unsigned char)(len & 0xFF);
    } else {
        hdr[hl++] = 0x80 | 127;
        for(int i = 7; i >= 0; i--) hdr[hl++] = (unsigned char)((uint64_t)len >> (8 * i));
    }
    unsigned char mask[4];
    mask[0] = (unsigned char)(rand() & 0xFF);
    mask[1] = (unsigned char)(rand() & 0xFF);
    mask[2] = (unsigned char)(rand() & 0xFF);
    mask[3] = (unsigned char)(rand() & 0xFF);
    memcpy(hdr + hl, mask, 4); hl += 4;
    if(!send_all(fd, hdr, hl)) return false;
    if(len == 0) return true;
    unsigned char * tmp = malloc(len);
    if(!tmp) return false;
    for(size_t i = 0; i < len; i++) tmp[i] = data[i] ^ mask[i & 3];
    bool ok = send_all(fd, tmp, len);
    free(tmp);
    return ok;
}

/* returns opcode, payload malloc'ed (null-terminated), length; -1 on error */
static int ws_read_frame(int fd, unsigned char ** payload, size_t * out_len, int * out_fin)
{
    unsigned char h[2];
    if(!recv_exact(fd, h, 2)) return -1;
    *out_fin = (h[0] & 0x80) != 0;
    int op = h[0] & 0x0F;
    bool masked = (h[1] & 0x80) != 0;
    uint64_t len = h[1] & 0x7F;
    if(len == 126) {
        unsigned char b[2];
        if(!recv_exact(fd, b, 2)) return -1;
        len = ((uint64_t)b[0] << 8) | b[1];
    } else if(len == 127) {
        unsigned char b[8];
        if(!recv_exact(fd, b, 8)) return -1;
        len = 0;
        for(int i = 0; i < 8; i++) len = (len << 8) | b[i];
    }
    if(len > 4 * 1024 * 1024) return -1;
    unsigned char mask[4] = {0, 0, 0, 0};
    if(masked && !recv_exact(fd, mask, 4)) return -1;
    unsigned char * p = malloc((size_t)len + 1);
    if(!p) return -1;
    if(len > 0 && !recv_exact(fd, p, (size_t)len)) { free(p); return -1; }
    if(masked) for(uint64_t i = 0; i < len; i++) p[i] ^= mask[i & 3];
    p[len] = 0;
    *payload = p;
    *out_len = (size_t)len;
    return op;
}

/* Returns text message as malloc'ed string (caller frees), -1 error, -2 close. */
static int ws_read_text(int fd, char ** out)
{
    char * acc = NULL;
    size_t acclen = 0;
    *out = NULL;
    for(;;) {
        unsigned char * pl = NULL; size_t len = 0; int fin = 0;
        int op = ws_read_frame(fd, &pl, &len, &fin);
        if(op < 0) { free(acc); return -1; }
        if(op == 8) { free(pl); free(acc); return -2; }
        if(op == 9) { ws_send(fd, 10, pl, len); free(pl); continue; }
        if(op == 10) { free(pl); continue; }
        if(op == 1 || op == 0) {
            if(op == 1) { free(acc); acc = NULL; acclen = 0; }
            char * na = realloc(acc, acclen + len + 1);
            if(!na) { free(pl); free(acc); return -1; }
            acc = na;
            memcpy(acc + acclen, pl, len);
            acclen += len;
            acc[acclen] = 0;
            free(pl);
            if(fin) { *out = acc; return (int)acclen; }
            continue;
        }
        free(pl);
    }
}

static bool ws_auth(int fd)
{
    char * t = NULL;
    int r = ws_read_text(fd, &t);
    if(r < 0) { free(t); return false; }
    bool ok = false;
    if(t && strstr(t, "auth_required")) {
        char req[900];
        snprintf(req, sizeof req, "{\"type\":\"auth\",\"access_token\":\"%s\"}", g_ha_token);
        free(t); t = NULL;
        if(!ws_send(fd, 1, (const unsigned char *)req, strlen(req))) return false;
        r = ws_read_text(fd, &t);
        if(r < 0) { free(t); return false; }
        ok = t && strstr(t, "auth_ok");
    } else if(t && strstr(t, "auth_ok")) {
        ok = true;
    }
    free(t);
    return ok;
}

/* ---------------- microphone (arecord child process) ---------------- */

static int mic_start(int * fd_out, pid_t * pid_out)
{
    int p[2];
    if(pipe(p) != 0) return -1;
    pid_t pid = fork();
    if(pid < 0) { close(p[0]); close(p[1]); return -1; }
    if(pid == 0) {
        int dn = open("/dev/null", O_RDWR);
        if(dn >= 0) { dup2(dn, 0); dup2(dn, 2); if(dn > 2) close(dn); }
        dup2(p[1], 1);
        close(p[0]); close(p[1]);
        execl("/bin/arecord", "arecord", "-q", "-D", "test_mic1", "-f", "S16_LE",
              "-r", "16000", "-c", "1", "-t", "raw", (char *)NULL);
        _exit(127);
    }
    close(p[1]);
    int fl = fcntl(p[0], F_GETFL, 0);
    fcntl(p[0], F_SETFL, fl | O_NONBLOCK);
    *fd_out = p[0];
    *pid_out = pid;
    return 0;
}

static void mic_stop(int fd, pid_t pid)
{
    if(pid > 0) {
        kill(pid, SIGTERM);
        int st = 0;
        for(int i = 0; i < 20; i++) {
            pid_t r = waitpid(pid, &st, WNOHANG);
            if(r == pid || r < 0) { pid = -1; break; }
            usleep(25000);
        }
        if(pid > 0) { kill(pid, SIGKILL); waitpid(pid, &st, 0); }
    }
    if(fd >= 0) close(fd);
}

/* ---------------- wake-word stream ---------------- */

static int wake_stream_loop(int mic_fd, int wfd)
{
    for(;;) {
        if(!assistant_listen_allowed()) return 0;
        fd_set rfds; FD_ZERO(&rfds);
        FD_SET(mic_fd, &rfds);
        FD_SET(wfd, &rfds);
        int maxfd = mic_fd > wfd ? mic_fd : wfd;
        struct timeval tv = { 0, 100000 };
        int r = select(maxfd + 1, &rfds, NULL, NULL, &tv);
        if(r < 0) { if(errno == EINTR) continue; return 0; }
        if(r == 0) continue;
        if(FD_ISSET(wfd, &rfds)) {
            char b[128];
            ssize_t n = recv(wfd, b, sizeof b - 1, 0);
            if(n > 0) {
                b[n] = 0;
                if(strstr(b, "DETECT")) return 1;
            } else if(n == 0) return 0;
            else if(errno != EAGAIN && errno != EWOULDBLOCK) return 0;
        }
        if(FD_ISSET(mic_fd, &rfds)) {
            unsigned char pcm[640];
            ssize_t n = read(mic_fd, pcm, sizeof pcm);
            if(n > 0) {
                if(!send_all(wfd, pcm, (size_t)n)) return 0;
            } else if(n == 0) return 0;
            else if(errno != EAGAIN && errno != EWOULDBLOCK) return 0;
        }
    }
}

/* ---------------- local wake-word stream ---------------- */

static int wake_local_stream_loop(int mic_fd)
{
    /* Optional live capture for tuning: touch /tmp/wake_dump.flag to append
       mic audio to /tmp/wake_live.raw while a wake session is listening. */
    FILE * dbg = NULL;
    if(access("/tmp/wake_dump.flag", F_OK) == 0) dbg = fopen("/tmp/wake_live.raw", "ab");
    int ret = 0;
    for(;;) {
        if(!assistant_listen_allowed()) break;
        fd_set rfds; FD_ZERO(&rfds);
        FD_SET(mic_fd, &rfds);
        struct timeval tv = { 0, 100000 };
        int r = select(mic_fd + 1, &rfds, NULL, NULL, &tv);
        if(r < 0) { if(errno == EINTR) continue; break; }
        if(r == 0) continue;
        int16_t pcm[320];
        ssize_t n = read(mic_fd, pcm, sizeof pcm);
        if(n > 0) {
            if(dbg) { fwrite(pcm, 1, (size_t)n, dbg); fflush(dbg); }
            if(wake_local_process(pcm, (int)(n / 2))) { ret = 1; break; }
        } else if(n == 0) break;
        else if(errno != EAGAIN && errno != EWOULDBLOCK) break;
    }
    if(dbg) fclose(dbg);
    return ret;
}

/* ---------------- TTS download + playback ---------------- */

static void tts_download_play(const char * url, const char * mime)
{
    if(!url || !url[0]) return;
    const char * path = url;
    if(strncmp(path, "http://", 7) == 0) {
        const char * slash = strchr(path + 7, '/');
        if(slash) path = slash;
    }
    int fd = tcp_connect(g_ha_host, g_ha_port, 5);
    if(fd < 0) { alog("tts: connect failed"); return; }
    char req[1200];
    int rn = snprintf(req, sizeof req,
        "GET %s HTTP/1.1\r\nHost: %s:%d\r\nAuthorization: Bearer %s\r\nConnection: close\r\n\r\n",
        path, g_ha_host, g_ha_port, g_ha_token);
    if(rn <= 0 || !send_all(fd, req, (size_t)rn)) { close(fd); return; }
    char hdr[2048]; size_t hl = 0;
    while(hl < sizeof hdr - 1) {
        char c;
        ssize_t r = recv(fd, &c, 1, 0);
        if(r <= 0) break;
        hdr[hl++] = c;
        if(hl >= 4 && memcmp(hdr + hl - 4, "\r\n\r\n", 4) == 0) break;
    }
    hdr[hl] = 0;
    if(!strstr(hdr, " 200")) { alog("tts: http error"); close(fd); return; }
    const char * ext = "mp3";
    if(mime && strstr(mime, "wav")) ext = "wav";
    else if(mime && strstr(mime, "ogg")) ext = "ogg";
    char fname[128];
    snprintf(fname, sizeof fname, "/tmp/tpp05_tts.%s", ext);
    FILE * f = fopen(fname, "wb");
    if(!f) { alog("tts: cannot open %s", fname); close(fd); return; }
    unsigned char buf[4096];
    long total = 0;
    for(;;) {
        ssize_t r = recv(fd, buf, sizeof buf, 0);
        if(r <= 0) break;
        fwrite(buf, 1, (size_t)r, f);
        total += (long)r;
        if(total > 8 * 1024 * 1024) break;
    }
    fclose(f);
    close(fd);
    alog("tts saved %s (%ld bytes)", fname, total);
    int vol = assistant_volume_pct();
    if(vol < 0) vol = 0;
    if(vol > 100) vol = 100;
    if(vol <= 0) {
        alog("tts muted");
        unlink(fname);
        return;
    }
    char cmd[384];
    snprintf(cmd, sizeof cmd, "gst-play-1.0 --no-interactive --volume=%.2f %s >/dev/null 2>&1",
             vol / 100.0, fname);
    int rc = system(cmd);
    if(rc != 0) {
        alog("gst-play rc=%d, trying aplay", rc);
        snprintf(cmd, sizeof cmd, "aplay -q %s >/dev/null 2>&1", fname);
        rc = system(cmd);
    }
    alog("tts played rc=%d vol=%d%%", rc, vol);
    unlink(fname);
}

/* ---------------- one HA Assist interaction ---------------- */

static void assistant_interaction(int mic_fd)
{
    if(!assistant_mic_enabled()) { alog("assistant: mic disabled before interaction"); assistant_ui_set_state(ASSIST_UI_IDLE); return; }

    int wsfd = ws_open();
    if(wsfd < 0) { alog("ws open failed"); assist_ui_fail("Немає зв'язку з Home Assistant"); return; }
    if(!ws_auth(wsfd)) { alog("ws auth failed"); close(wsfd); assist_ui_fail("Помилка авторизації Home Assistant"); return; }

    char pid[80];
    assistant_pipeline_get(pid, sizeof pid);
    char pfield[112] = {0};
    if(pid[0]) snprintf(pfield, sizeof pfield, "\"pipeline\":\"%s\",", pid);
    alog("run pipeline=%s", pid[0] ? pid : "preferred");
    char req[640];
    int rn = snprintf(req, sizeof req,
        "{\"id\":1,\"type\":\"assist_pipeline/run\",\"start_stage\":\"stt\",\"end_stage\":\"tts\","
        "%s\"input\":{\"sample_rate\":16000},\"timeout\":75}", pfield);
    if(rn <= 0 || !ws_send(wsfd, 1, (const unsigned char *)req, strlen(req))) {
        close(wsfd);
        assist_ui_fail("Немає зв'язку з Home Assistant");
        return;
    }

    int handler = -1;
    for(int i = 0; i < 20 && handler < 0; i++) {
        char * t = NULL;
        int r = ws_read_text(wsfd, &t);
        if(r < 0) { alog("ws read (setup) r=%d", r); free(t); close(wsfd); assist_ui_fail("Немає зв'язку з Home Assistant"); return; }
        if(t) {
            if(strstr(t, "\"success\": false") || strstr(t, "\"success\":false")) {
                alog("pipeline error: %.200s", t);
                free(t); close(wsfd); assist_ui_fail("Не вдалося запустити асистента"); return;
            }
            if(strstr(t, "stt_binary_handler_id")) handler = jget_int(t, "stt_binary_handler_id", -1);
            free(t);
        }
    }
    if(handler < 0) { alog("no stt handler id"); close(wsfd); assist_ui_fail("Не вдалося запустити асистента"); return; }

    char tts_url[600] = {0};
    char tts_mime[64] = {0};
    int sending = 1;
    int speech_seen = 0;
    time_t t_start = time(NULL);
    bool closed = false;
    int ui_cancelled = 0;
    int ui_failed = 0;
    while(!closed) {
        if(!assistant_mic_enabled()) { alog("assistant: mic disabled, aborting interaction"); ui_cancelled = 1; break; }
        if(time(NULL) - t_start > 90) { alog("pipeline wall timeout"); ui_failed = 1; assist_ui_fail("Не дочекався відповіді"); break; }
        fd_set rfds; FD_ZERO(&rfds);
        FD_SET(wsfd, &rfds);
        int maxfd = wsfd;
        if(sending) { FD_SET(mic_fd, &rfds); if(mic_fd > maxfd) maxfd = mic_fd; }
        struct timeval tv = { 0, 50000 };
        int r = select(maxfd + 1, &rfds, NULL, NULL, &tv);
        if(r < 0) { if(errno == EINTR) continue; alog("select err"); ui_failed = 1; assist_ui_fail("Помилка зв'язку"); break; }
        if(r == 0) {
            if(sending && !speech_seen && time(NULL) - t_start >= 8) {
                alog("no speech after wake, aborting");
                ui_failed = 1;
                assist_ui_fail("Не почув, спробуй ще");
                unsigned char empty = (unsigned char)handler;
                ws_send(wsfd, 2, &empty, 1);
                closed = true;
            }
            continue;
        }
        if(sending && FD_ISSET(mic_fd, &rfds)) {
            unsigned char pcm[640];
            ssize_t n = read(mic_fd, pcm, sizeof pcm);
            if(n > 0) {
                int16_t * s = (int16_t *)pcm;
                int cnt = (int)(n / 2);
                long long sum = 0;
                for(int i = 0; i < cnt; i++) { long long v = s[i]; sum += v * v; }
                double rms = cnt > 0 ? sqrt((double)sum / cnt) : 0.0;
                if(rms > 40.0) speech_seen = 1;
                if(!speech_seen && time(NULL) - t_start >= 8) {
                    alog("no speech after wake, aborting");
                    ui_failed = 1;
                    assist_ui_fail("Не почув, спробуй ще");
                    unsigned char empty = (unsigned char)handler;
                    ws_send(wsfd, 2, &empty, 1);
                    closed = true;
                    continue;
                }
                unsigned char out[641];
                out[0] = (unsigned char)handler;
                memcpy(out + 1, pcm, (size_t)n);
                if(!ws_send(wsfd, 2, out, (size_t)n + 1)) { alog("ws audio send failed"); closed = true; }
            } else if(n == 0) {
                sending = 0;
            }
        }
        if(FD_ISSET(wsfd, &rfds)) {
            char * t = NULL;
            int rr = ws_read_text(wsfd, &t);
            if(rr < 0) { alog("ws closed/error r=%d", rr); free(t); if(!ui_failed) { ui_failed = 1; assist_ui_fail("Помилка зв'язку"); } break; }
            if(t) {
                if(strstr(t, "\"run-end\"")) {
                    closed = true;
                } else if(strstr(t, "\"stt-end\"")) {
                    sending = 0;
                    char txt[300];
                    if(jget(t, "text", txt, sizeof txt)) { alog("heard: %s", txt); assistant_ui_set_heard(txt); }
                    assistant_ui_set_state(ASSIST_UI_THINKING);
                } else if(strstr(t, "\"intent-end\"")) {
                    char sp[420];
                    if(jget_plain_speech(t, sp, sizeof sp)) { alog("answer: %s", sp); assistant_ui_set_answer(sp); }
                } else if(strstr(t, "\"tts-end\"")) {
                    sending = 0;
                    jget(t, "url", tts_url, sizeof tts_url);
                    jget(t, "mime_type", tts_mime, sizeof tts_mime);
                    alog("tts url: %s", tts_url);
                }
                free(t);
            }
        }
    }
    close(wsfd);
    if(ui_cancelled) { assistant_ui_set_state(ASSIST_UI_IDLE); return; }
    if(tts_url[0]) {
        assistant_ui_set_state(ASSIST_UI_SPEAKING);
        tts_download_play(tts_url, tts_mime);
        assistant_ui_set_state(ASSIST_UI_IDLE);
    } else if(!ui_failed) {
        alog("no tts url");
        assist_ui_fail("Немає відповіді");
    }
}

/* ---------------- wake feedback chime ---------------- */

static int g_chime_ok = 0;
static int g_chime_vol = -1;

static void wake_chime_prepare(void)
{
    int vol = assistant_volume_pct();
    if(vol < 0) vol = 0;
    if(vol > 100) vol = 100;
    if(g_chime_ok && g_chime_vol == vol) return;
    unsigned char * buf = (unsigned char *)malloc(wake_chime_wav_len);
    if(!buf) { alog("chime: out of memory"); return; }
    memcpy(buf, wake_chime_wav, wake_chime_wav_len);
    if(vol < 100) {
        /* embedded chime is 44-byte RIFF/WAVE header + 16-bit mono PCM */
        for(size_t i = 44; i + 1 < wake_chime_wav_len; i += 2) {
            int16_t s;
            memcpy(&s, buf + i, 2);
            int32_t v = (int32_t)s * vol / 100;
            if(v > 32767) v = 32767;
            else if(v < -32768) v = -32768;
            int16_t o = (int16_t)v;
            memcpy(buf + i, &o, 2);
        }
    }
    FILE * f = fopen("/tmp/tpp05_chime.wav", "wb");
    if(!f) { free(buf); alog("chime: cannot write /tmp/tpp05_chime.wav"); return; }
    size_t w = fwrite(buf, 1, wake_chime_wav_len, f);
    fclose(f);
    free(buf);
    g_chime_ok = (w == wake_chime_wav_len);
    if(g_chime_ok) g_chime_vol = vol;
}

static void wake_chime_play(void)
{
    int vol = assistant_volume_pct();
    if(vol <= 0) { alog("wake chime muted"); return; }
    wake_chime_prepare();
    if(!g_chime_ok) return;
    int rc = system("aplay -q /tmp/tpp05_chime.wav >/dev/null 2>&1");
    if(rc != 0) rc = system("gst-play-1.0 --quiet --no-interactive /tmp/tpp05_chime.wav >/dev/null 2>&1");
    alog("wake chime rc=%d vol=%d%%", rc, vol);
}

static void mic_drain(int fd)
{
    unsigned char buf[2048];
    for(;;) {
        ssize_t n = read(fd, buf, sizeof buf);
        if(n <= 0) break;
    }
}

/* ---------------- thread ---------------- */

static void * assistant_thread(void * arg)
{
    (void)arg;
    signal(SIGPIPE, SIG_IGN);
    wake_chime_prepare();
    int local_wake = wake_local_init();
    if(local_wake == 0) alog("wake word: local detector");
    else alog("wake word: local init failed, using %s:%d", g_wake_host, g_wake_port);
    int was_listening = 0;
    for(;;) {
        if(!g_ha_host[0] || !g_ha_token[0]) { sleep(5); continue; }
        if(!assistant_listen_allowed()) {
            if(was_listening) { alog("listening off (switch or schedule)"); was_listening = 0; }
            sleep(1);
            continue;
        }
        if(!was_listening) { alog("listening on"); was_listening = 1; }
        int mic_fd = -1; pid_t mic_pid = -1;
        if(mic_start(&mic_fd, &mic_pid) != 0) {
            alog("arecord start failed");
            sleep(3);
            continue;
        }
        int detected = 0;
        if(local_wake == 0) {
            wake_local_reset();
            detected = wake_local_stream_loop(mic_fd);
        } else {
            int wfd = tcp_connect(g_wake_host, g_wake_port, 2);
            if(wfd < 0) {
                alog("wake service %s:%d unreachable", g_wake_host, g_wake_port);
                mic_stop(mic_fd, mic_pid);
                sleep(5);
                continue;
            }
            detected = wake_stream_loop(mic_fd, wfd);
            close(wfd);
        }
        if(!detected) {
            mic_stop(mic_fd, mic_pid);
            sleep(1);
            continue;
        }
        alog("wake word detected");
        assistant_ui_set_state(ASSIST_UI_LISTENING);
        assistant_on_wake();
        wake_chime_play();
        usleep(80000);
        mic_drain(mic_fd);
        assistant_interaction(mic_fd);
        mic_stop(mic_fd, mic_pid);
        sleep(1);
    }
    return NULL;
}

void assistant_start(const char * ha_host, int ha_port, const char * ha_token,
                     const char * wake_host, int wake_port)
{
    snprintf(g_ha_host, sizeof g_ha_host, "%s", ha_host ? ha_host : "");
    g_ha_port = ha_port > 0 ? ha_port : 8123;
    snprintf(g_ha_token, sizeof g_ha_token, "%s", ha_token ? ha_token : "");
    snprintf(g_wake_host, sizeof g_wake_host, "%s", wake_host && wake_host[0] ? wake_host : "192.168.10.51");
    g_wake_port = wake_port > 0 ? wake_port : A_WAKE_TCP_PORT_DEFAULT;
    srand((unsigned int)time(NULL));
    pthread_t th;
    if(pthread_create(&th, NULL, assistant_thread, NULL) == 0) pthread_detach(th);
    else alog("pthread_create failed");
}
