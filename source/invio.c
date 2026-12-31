#define _GNU_SOURCE
#include "invio.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rete.h"
#include "uecc/uECC.h"

// Separate, per poterle sostituire nelle prove. L'ora giusta serve alla firma: si usa quella di rete.
s64 __attribute__((noinline)) ora_di_rete(void) { u64 t = 0; if (R_FAILED(timeGetCurrentTime(TimeType_NetworkSystemClock, &t)) && R_FAILED(timeGetCurrentTime(TimeType_UserSystemClock, &t))) return 0; return (s64)t; }
void __attribute__((noinline)) byte_a_caso(u8* p, size_t n) { randomGet(p, n); }
static int rng(u8* p, unsigned n) { byte_a_caso(p, n); return 1; }

// --- base64url ---
static size_t b64_scrivi(char* o, const u8* p, size_t n) {
    static const char k[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_"; size_t q = 0;
    for (size_t i = 0; i < n; i += 3) {
        u32 v = p[i] << 16 | (i + 1 < n ? p[i + 1] << 8 : 0) | (i + 2 < n ? p[i + 2] : 0);
        o[q++] = k[v >> 18]; o[q++] = k[v >> 12 & 63]; if (i + 1 < n) o[q++] = k[v >> 6 & 63]; if (i + 2 < n) o[q++] = k[v & 63];
    }
    o[q] = 0; return q;
}
static bool b64_leggi(u8* o, size_t atteso, const char* s) {
    u32 v = 0; int b = 0; size_t q = 0;
    for (; *s && *s != '='; s++) {
        int c = *s >= 'A' && *s <= 'Z' ? *s - 'A' : *s >= 'a' && *s <= 'z' ? *s - 'a' + 26 : *s >= '0' && *s <= '9' ? *s - '0' + 52 : *s == '-' || *s == '+' ? 62 : *s == '_' || *s == '/' ? 63 : -1;
        if (c < 0) return false;
        v = v << 6 | (u32)c; b += 6; if (b >= 8) { b -= 8; if (q >= atteso) return false; o[q++] = v >> b & 255; }
    }
    return q == atteso;
}

// --- configurazione ---
u32 impronta(const char* s, size_t n) { u32 h = 2166136261u; for (size_t i = 0; i < n; i++) h = (h ^ (u8)s[i]) * 16777619u; return h; }
static bool sicuro(const char* s, const char* inizio) {
    if (inizio && strncmp(s, inizio, strlen(inizio))) return false;
    for (; *s; s++) if (*s <= ' ' || *s > '~' || *s == '"' || *s == '\\' || *s == '|') return false;
    return true;
}
static bool pezzo(const char** t, char* o, size_t cap) {
    if (!*t) return false;
    const char* f = strchr(*t, '|'); size_t n = f ? (size_t)(f - *t) : strlen(*t); if (n >= cap) return false;
    memcpy(o, *t, n); o[n] = 0; *t = f ? f + 1 : NULL; return true;
}
bool conf_leggi(Conf* c, const char* t) {
    static Conf k; u8 b[65]; memset(&k, 0, sizeof k); memset(c, 0, sizeof *c);
    if (!pezzo(&t, k.d, sizeof k.d) || !b64_leggi(b, 32, k.d) || !pezzo(&t, k.sub, sizeof k.sub) || !sicuro(k.sub, "https://") || !pezzo(&t, k.nome, sizeof k.nome) || !sicuro(k.nome, NULL)) return false;
    while (t && *t && k.n < MAX_DISPOSITIVI) {
        Dispositivo* d = &k.disp[k.n];
        if (!pezzo(&t, d->url, sizeof d->url) || !pezzo(&t, d->p, sizeof d->p) || !pezzo(&t, d->a, sizeof d->a)) return false;
        if (!sicuro(d->url, "https://") || !b64_leggi(b, 65, d->p) || b[0] != 4 || !b64_leggi(b, 16, d->a)) return false;
        k.n++;
    }
    *c = k; return true;
}

// --- cifratura: AES-128-GCM e HKDF con le funzioni di libnx ---
static void ghash_per(u8* y, const u8* h) {
    u8 z[16] = { 0 }, v[16]; memcpy(v, h, 16);
    for (int i = 0; i < 128; i++) {
        if (y[i / 8] >> (7 - i % 8) & 1) for (int j = 0; j < 16; j++) z[j] ^= v[j];
        int c = v[15] & 1; for (int j = 15; j > 0; j--) v[j] = v[j] >> 1 | v[j - 1] << 7;
        v[0] >>= 1; if (c) v[0] ^= 0xe1;
    }
    memcpy(y, z, 16);
}
static void gcm(u8* o, const u8* p, size_t n, const u8* chiave, const u8* iv) {            // in fondo a o i 16 byte di controllo
    Aes128CtrContext c; u8 h[16] = { 0 }, j[16] = { 0 }, y[16] = { 0 }, zero[16] = { 0 }, e[16];
    aes128CtrContextCreate(&c, chiave, zero); aes128CtrCrypt(&c, h, zero, 16);
    memcpy(j, iv, 12); j[15] = 1; aes128CtrContextCreate(&c, chiave, j); aes128CtrCrypt(&c, e, zero, 16);
    j[15] = 2; aes128CtrContextCreate(&c, chiave, j); aes128CtrCrypt(&c, o, p, n);
    for (size_t i = 0; i < n; i += 16) { for (size_t k = 0; k < 16 && i + k < n; k++) y[k] ^= o[i + k]; ghash_per(y, h); }
    u64 bit = n * 8; for (int k = 0; k < 8; k++) y[15 - k] ^= (u8)(bit >> 8 * k);
    ghash_per(y, h); for (int k = 0; k < 16; k++) o[n + k] = y[k] ^ e[k];
}
static void hkdf(u8* o, size_t n, const u8* sale, size_t ns, const u8* ikm, size_t ni, const void* info, size_t nf) {
    u8 prk[32], t[32], m[200]; hmacSha256CalculateMac(prk, sale, ns, ikm, ni);
    memcpy(m, info, nf); m[nf] = 1; hmacSha256CalculateMac(t, prk, 32, m, nf + 1); memcpy(o, t, n);
}
// Il corpo della richiesta (RFC 8188): sale, dimensione, chiave usa e getta, testo cifrato.
static size_t cifra(u8* o, const Dispositivo* d, const char* testo) {
    u8 ua[65], a[16], priv[32], mia[65] = { 4 }, seg[32], ikm[32], cek[16], iv[12], info[144], chiaro[420]; size_t n = strlen(testo);
    if (n + 1 > sizeof chiaro || !b64_leggi(ua, 65, d->p) || !b64_leggi(a, 16, d->a)) return 0;
    if (!uECC_valid_public_key(ua + 1, uECC_secp256r1()) || !uECC_make_key(mia + 1, priv, uECC_secp256r1()) || !uECC_shared_secret(ua + 1, priv, seg, uECC_secp256r1())) return 0;
    memcpy(info, "WebPush: info", 14); memcpy(info + 14, ua, 65); memcpy(info + 79, mia, 65); hkdf(ikm, 32, a, 16, seg, 32, info, 144);
    byte_a_caso(o, 16); hkdf(cek, 16, o, 16, ikm, 32, "Content-Encoding: aes128gcm", 28); hkdf(iv, 12, o, 16, ikm, 32, "Content-Encoding: nonce", 24);
    o[16] = 0; o[17] = 0; o[18] = 16; o[19] = 0; o[20] = 65; memcpy(o + 21, mia, 65);
    memcpy(chiaro, testo, n); chiaro[n] = 2; gcm(o + 86, chiaro, n + 1, cek, iv); return 86 + n + 1 + 16;
}
// Firma VAPID: dice al servizio di consegna che e' lo stesso mittente scelto dal telefono.
static bool firma(char* o, size_t cap, const Conf* c, const char* host, s64 ora) {
    u8 d[32], pub[65] = { 4 }, h[32], s[64]; char j[420], t[720], ps[90]; if (!b64_leggi(d, 32, c->d) || !uECC_compute_public_key(d, pub + 1, uECC_secp256r1())) return false;
    int n = snprintf(j, sizeof j, "{\"aud\":\"https://%s\",\"exp\":%lld,\"sub\":\"%s\"}", host, (long long)ora + 6 * 3600, c->sub); if (n < 0 || (size_t)n >= sizeof j) return false;
    size_t q = b64_scrivi(t, (const u8*)"{\"typ\":\"JWT\",\"alg\":\"ES256\"}", 27); t[q++] = '.'; q += b64_scrivi(t + q, (u8*)j, n);
    sha256CalculateHash(h, t, q); if (!uECC_sign(d, h, 32, s, uECC_secp256r1())) return false;
    t[q++] = '.'; b64_scrivi(t + q, s, 64); b64_scrivi(ps, pub, 65);
    n = snprintf(o, cap, "vapid t=%s, k=%s", t, ps); return n > 0 && (size_t)n < cap;
}

// "Date: Wed, 30 Dec 2026 16:05:00 GMT": l'ora del server, se quella della console e' sbagliata
static s64 data_http(const char* testa) {
    const char* p = strcasestr(testa, "\r\ndate:"); int g, a, h, m, s; char me[4]; static const char mesi[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
    // "Thu, 31 Dec 2026 10:20:30 GMT", senza sscanf che da sola peserebbe circa 40 KB
    if (!p || !(p = strchr(p, ',')) || strnlen(p, 27) < 22 || p[1] != ' ') return 0;
    g = atoi(p + 2); memcpy(me, p + 5, 3); me[3] = 0; a = atoi(p + 9); h = atoi(p + 14); m = atoi(p + 17); s = atoi(p + 20);
    if (p[4] != ' ' || p[8] != ' ' || p[13] != ' ' || p[16] != ':' || p[19] != ':') return 0;
    const char* q = strstr(mesi, me); if (!q || a < 2024 || a > 2100) return 0;
    int mm = (int)(q - mesi) / 3 + 1; int y = a - (mm <= 2), era = y / 400, yoe = y - era * 400, doy = (153 * (mm + (mm > 2 ? -3 : 9)) + 2) / 5 + g - 1, doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return ((s64)era * 146097 + doe - 719468) * 86400 + h * 3600 + m * 60 + s;
}
static int spedisci(const Conf* c, const Dispositivo* d, const char* msg, s64 ora, s64* ora_server) {   // codice HTTP o -1
    static Tls t; static u8 r[3000]; static char aut[1000]; u8 corpo[560]; char host[128]; *ora_server = 0;
    const char* h = d->url + 8; size_t n = strcspn(h, "/?#:@"); if (!n || n >= sizeof host || h[n] != '/') return -1;
    memcpy(host, h, n); host[n] = 0;
    size_t nc = cifra(corpo, d, msg); if (!nc || !firma(aut, sizeof aut, c, host, ora)) return -1;
    int m = snprintf((char*)r, sizeof r, "POST %s HTTP/1.1\r\nHost: %s\r\nUser-Agent: Ask-for-Time/" VERSIONE "\r\nAuthorization: %s\r\nTTL: 10800\r\nUrgency: high\r\nContent-Type: application/octet-stream\r\nContent-Encoding: aes128gcm\r\nContent-Length: %u\r\nConnection: close\r\n\r\n", h + n, host, aut, (unsigned)nc);
    if (m < 0 || (size_t)m + nc > sizeof r) return -1;
    memcpy(r + m, corpo, nc); m += (int)nc;
    Result rc = tls_apri(&t, host); if (R_FAILED(rc)) return -1;
    for (int q = 0; q < m && R_SUCCEEDED(rc);) { u32 w = 0; rc = sslConnectionWrite(&t.conn, r + q, m - q, &w); if (R_SUCCEEDED(rc) && !w) rc = ERR_LOCALE; q += w; }
    size_t q = 0; memset(r, 0, sizeof r);
    while (R_SUCCEEDED(rc) && q < sizeof r - 1 && !strstr((char*)r, "\r\n\r\n")) { u32 l = 0; rc = sslConnectionRead(&t.conn, r + q, sizeof r - 1 - q, &l); if (R_SUCCEEDED(rc) && !l) break; q += l; }
    tls_chiudi(&t); if (q < 12 || strncmp((char*)r, "HTTP/1.", 7)) return -1;
    *ora_server = data_http((char*)r); return atoi((char*)r + 9);
}

s64 g_scarto;
bool invia_push(const Conf* c, u32 quali, const char* msg, int* riusciti) {
    Result rc = 0; *riusciti = 0; g_scarto = 0; if (rete_apri(&rc) != RETE_OK) return false;
    uECC_set_rng(rng); s64 ora = ora_di_rete();
    for (int i = 0; i < c->n; i++) {
        if (!(quali >> i & 1)) continue;
        Dispositivo* d = (Dispositivo*)&c->disp[i]; s64 vera = 0; d->esito = spedisci(c, d, msg, ora, &vera);
        if (vera && (vera > ora + 1800 || vera < ora - 1800)) g_scarto += vera - ora;
        // Rifiutata per la firma e l'orologio non torna: si riprova una volta con l'ora del server.
        if ((d->esito == 400 || d->esito == 401 || d->esito == 403) && vera && (vera > ora + 1800 || vera < ora - 1800)) { ora = vera; d->esito = spedisci(c, d, msg, ora, &vera); }
        else if (g_scarto) ora = vera ? vera : ora;
        if (d->esito >= 200 && d->esito < 300) ++*riusciti;
    }
    rete_chiudi(); return true;
}
