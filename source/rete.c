#include "rete.h"
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <poll.h>
#include <netdb.h>
#include <sys/socket.h>

static int s_usi; static Mutex s_m;                          // lo usano anche insieme: collegamento, notifiche e controllo in sottofondo
bool rete_socket(bool acceso) {
    bool ok = true; mutexLock(&s_m);
    if (acceso) { if (!s_usi && R_FAILED(socketInitializeDefault())) ok = false; else s_usi++; }
    else if (s_usi && !--s_usi) socketExit();
    mutexUnlock(&s_m); return ok;
}
bool rete_in_linea(void) {
    NifmInternetConnectionStatus s = 0; NifmInternetConnectionType c = 0; u32 f = 0;
    Result rc = nifmInitialize(NifmServiceType_User); if (R_FAILED(rc)) return false;
    rc = nifmGetInternetConnectionStatus(&c, &f, &s); nifmExit(); return R_SUCCEEDED(rc) && s == NifmInternetConnectionStatus_Connected;
}
EsitoRete rete_apri(Result* rc) {
    *rc = ERR_LOCALE; if (!rete_in_linea()) return RETE_SENZA;
    if (!rete_socket(true)) return RETE_ERRORE;
    *rc = sslInitialize(1); if (R_FAILED(*rc)) { rete_socket(false); return RETE_ERRORE; }
    return RETE_OK;
}
void rete_chiudi(void) { sslExit(); rete_socket(false); }

// --- HTTPS con il servizio ssl della console: certificato e nome del server sempre verificati ---
static int collega(const char* host) {
    struct addrinfo cerca = { 0 }, *l = NULL; cerca.ai_family = AF_INET; cerca.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(host, "443", &cerca, &l) || !l) return -1;
    int fd = -1;
    for (struct addrinfo* a = l; a && fd < 0; a = a->ai_next) {
        fd = socket(a->ai_family, a->ai_socktype, a->ai_protocol); if (fd < 0) continue;
        // connect non bloccante, per non aspettare piu' di 6 secondi
        int f = fcntl(fd, F_GETFL, 0); bool ok = false; fcntl(fd, F_SETFL, f | O_NONBLOCK);
        if (!connect(fd, a->ai_addr, a->ai_addrlen)) ok = true;
        else if (errno == EINPROGRESS) {
            struct pollfd p = { fd, POLLOUT, 0 }; int e = 0; socklen_t n = sizeof e;
            ok = poll(&p, 1, 6000) == 1 && !getsockopt(fd, SOL_SOCKET, SO_ERROR, &e, &n) && !e;
        }
        fcntl(fd, F_SETFL, f);
        if (!ok) { close(fd); fd = -1; }
    }
    freeaddrinfo(l);
    if (fd >= 0) { struct timeval t = { 10, 0 }; setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &t, sizeof t); setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &t, sizeof t); }
    return fd;
}
void tls_chiudi(Tls* t) {
    if (t->conn_ok) sslConnectionClose(&t->conn);
    if (t->ctx_ok) sslContextClose(&t->ctx);
    if (t->fd >= 0) close(t->fd);
    t->conn_ok = t->ctx_ok = false; t->fd = -1;
}
Result tls_apri(Tls* t, const char* host) {
    memset(t, 0, sizeof *t); t->fd = collega(host); if (t->fd < 0) return ERR_LOCALE;
    Result rc = sslCreateContext(&t->ctx, SslVersion_Auto); t->ctx_ok = R_SUCCEEDED(rc);
    if (R_SUCCEEDED(rc)) { rc = sslContextCreateConnection(&t->ctx, &t->conn); t->conn_ok = R_SUCCEEDED(rc); }
    if (R_SUCCEEDED(rc)) rc = sslConnectionSetOption(&t->conn, SslOptionType_DoNotCloseSocket, true);
    if (R_SUCCEEDED(rc) && socketSslConnectionSetSocketDescriptor(&t->conn, t->fd) == -1 && errno != ENOENT) rc = ERR_LOCALE;
    if (R_SUCCEEDED(rc)) rc = sslConnectionSetHostName(&t->conn, host, strlen(host));
    if (R_SUCCEEDED(rc)) rc = sslConnectionSetVerifyOption(&t->conn, SslVerifyOption_PeerCa | SslVerifyOption_HostName);
    if (R_SUCCEEDED(rc)) rc = sslConnectionDoHandshake(&t->conn, NULL, NULL, NULL, 0);
    if (R_FAILED(rc)) tls_chiudi(t);
    return rc;
}
