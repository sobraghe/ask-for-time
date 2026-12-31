// Ask for Time: il bambino chiede altri minuti, il genitore risponde dal pannello.
// L'app puo' solo chiedere: non legge e non cambia il controllo parentale.
// La richiesta passa dall'agente di PlayGuard (servizio bl:link, modulo "asktime"):
//   <prefisso>/<id>/asktime/request       {"schema":1,"id":"…","minutes":30,"at":…}      app -> pannello
//   <prefisso>/<id>/asktime/app           {"schema":1,"open":true,"key":"…","wait":"…"}  app -> pannello
//   <prefisso>/<id>/asktime/answer/set    {"schema":1,"id":"…","ok":true,"minutes":30}   pannello -> app
//   <prefisso>/<id>/asktime/c<i>/set      {"schema":1,"k":"…","i":0,"n":5,"d":"…"}       pannello -> app
// I messaggi verso l'app stanno in 256 byte: i telefoni da avvisare arrivano a pezzi, k e' l'impronta del testo intero.
// Se l'agente non offre quel servizio (PlayGuard 1.4.0), canale.c si collega da solo al broker con le stesse regole.
// Licenza GPLv3 o successiva (usa boreale-link di JigSawFr).
#include <switch.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include "grafica.h"
#include <unistd.h>
#include "invio.h"
#include "novita.h"
#include "canale.h"

#define CARTELLA "sdmc:/config/ask-for-time"
#define VECCHIA "sdmc:/config/asktime"           // nome usato fino alla 0.3
#define ATTESA_S (10 * 60)          // tra una richiesta e l'altra
#define MASSIMO 3                   // richieste al giorno
#define SCADE_S (3 * 3600)          // una richiesta senza risposta non vale piu'

#include "lingue.h"
static int g_l = L_EN;
#define T(x) k_t[g_l][T_##x]

// Separate, per poterle sostituire nelle prove.
int __attribute__((noinline)) lingua_console(void) {
    u64 c = 0; SetLanguage l = SetLanguage_ENUS; Result rc = setInitialize();
    if (R_SUCCEEDED(rc)) { rc = setGetSystemLanguage(&c); if (R_SUCCEEDED(rc)) rc = setMakeLanguage(c, &l); setExit(); }
    return R_SUCCEEDED(rc) ? (int)l : SetLanguage_ENUS;
}
int __attribute__((noinline)) tema_console(void) {
    ColorSetId c = ColorSetId_Dark; if (R_FAILED(setsysInitialize())) return 1;
    Result rc = setsysGetColorSetId(&c); setsysExit(); return R_SUCCEEDED(rc) && c == ColorSetId_Light ? 0 : 1;
}
s64 __attribute__((noinline)) ora_adesso(void) { return ora_di_rete(); }
// Minuti dalla mezzanotte, con il fuso orario della console; -1 se non si sa.
int __attribute__((noinline)) ora_locale(s64 t) {
    TimeCalendarTime c = { 0 }; TimeCalendarAdditionalInfo i;
    return t > 0 && R_SUCCEEDED(timeToCalendarTimeWithMyRule((u64)t, &c, &i)) ? c.hour * 60 + c.minute : -1;
}
// Il giorno della console come numero (20261231), per contare le richieste di oggi.
int __attribute__((noinline)) giorno_locale(s64 t) {
    TimeCalendarTime c = { 0 }; TimeCalendarAdditionalInfo i;
    return t > 0 && R_SUCCEEDED(timeToCalendarTimeWithMyRule((u64)t, &c, &i)) ? c.year * 10000 + c.month * 100 + c.day : (int)(t / 86400);
}
u32 __attribute__((noinline)) a_caso(void) { return (u32)randomGet64(); }
void __attribute__((noinline)) pausa(int ms) { svcSleepThread(ms * 1000000ll); }

// --- dati sulla scheda ---
static Conf g_c; static char g_chiave[9], g_console[12];      // telefoni da avvisare, impronta della configurazione, id della console
#define CONF_MAX 3200
static struct { char id[12]; int minuti; s64 quando; int esito; } g_r;   // ultima richiesta. esito: 0 attesa, 1 si', 2 no
static bool scrivi_file(const char* nome, const char* t) {
    char p[80], q[80]; snprintf(p, sizeof p, CARTELLA "/%s", nome); snprintf(q, sizeof q, CARTELLA "/%s.new", nome);
    mkdir("sdmc:/config", 0777); mkdir(CARTELLA, 0777);
    FILE* f = fopen(q, "wb"); if (!f) return false;
    bool ok = fputs(t, f) >= 0; ok = !fclose(f) && ok;
    if (ok) { remove(p); ok = !rename(q, p); }
    return ok;
}
static bool leggi_file(const char* nome, char* t, size_t cap) {
    char p[80]; snprintf(p, sizeof p, CARTELLA "/%s", nome); FILE* f = fopen(p, "rb"); t[0] = 0; if (!f) return false;
    size_t n = fread(t, 1, cap - 1, f); fclose(f); t[n] = 0; return true;
}
// Il prossimo numero del testo. Al posto di sscanf, che da sola peserebbe circa 40 KB.
static bool numero(char** s, long long* n) { char* f; *n = strtoll(*s, &f, 10); if (f == *s) return false; *s = f; return true; }
static bool salva_richiesta(void) { char t[80]; snprintf(t, sizeof t, "%s %d %lld %d\n", g_r.id, g_r.minuti, (long long)g_r.quando, g_r.esito); return scrivi_file("last.txt", t); }
// La versione nuova si scrive accanto, si rilegge e solo allora prende il posto di quella vecchia.
static char g_nro[200] = "/switch/Ask-for-Time/Ask-for-Time.nro";
bool nro_sostituisci(const char* p, const void* dati, size_t n) {
    char a[220], b[220]; snprintf(a, sizeof a, "sdmc:%s", p); snprintf(b, sizeof b, "sdmc:%s.new", p);
    FILE* f = fopen(b, "wb"); if (!f) return false;
    bool ok = fwrite(dati, 1, n, f) == n; ok = !fclose(f) && ok;
    if (ok && (f = fopen(b, "rb"))) { static u8 q[0x8000]; size_t l, t = 0; while (ok && (l = fread(q, 1, sizeof q, f)) > 0) { ok = t + l <= n && !memcmp((const u8*)dati + t, q, l); t += l; } fclose(f); ok = ok && t == n; } else ok = false;
    if (ok) { unlink(a); ok = !rename(b, a); } else unlink(b);
    return ok;
}
static int s_beta = -1;                                     // si legge dalla scheda una volta sola
static bool beta_scelta(void) { char t[4]; if (s_beta < 0) s_beta = leggi_file("beta.txt", t, sizeof t); return s_beta; }
static bool beta_imposta(bool si) { s_beta = -1; return si ? scrivi_file("beta.txt", "1") : !remove(CARTELLA "/beta.txt"); }
static void scegli_lingua(void) {
    char c[8]; if (leggi_file("language.txt", c, sizeof c)) for (int i = 0; i < N_LINGUE; i++) if (!strncmp(c, k_codici[i], 2)) { g_l = i; return; }
    switch (lingua_console()) {
        case SetLanguage_IT: g_l = L_IT; break;
        case SetLanguage_FR: case SetLanguage_FRCA: g_l = L_FR; break;
        case SetLanguage_DE: g_l = L_DE; break;
        case SetLanguage_ES: case SetLanguage_ES419: g_l = L_ES; break;
        case SetLanguage_PT: case SetLanguage_PTBR: g_l = L_PT; break;
        case SetLanguage_NL: g_l = L_NL; break;
        default: g_l = L_EN;
    }
}
static int g_giorno, g_fatte;                               // richieste mandate in quel giorno, comunque sia andata la risposta
static void carica(void) {
    static char t[CONF_MAX + 1];
    if (leggi_file("notify.txt", t, sizeof t) && conf_leggi(&g_c, t)) snprintf(g_chiave, sizeof g_chiave, "%08x", impronta(t, strlen(t)));
    long long q = 0;
    char* s; long long a, b;
    if (leggi_file("last.txt", t, sizeof t) && (s = strchr(t, ' ')) && s > t && (size_t)(s - t) < sizeof g_r.id && numero(&s, &a) && numero(&s, &q) && numero(&s, &b)) {
        memcpy(g_r.id, t, strcspn(t, " ")); g_r.id[strcspn(t, " ")] = 0; g_r.minuti = (int)a; g_r.quando = q; g_r.esito = (int)b;
    } else memset(&g_r, 0, sizeof g_r);
    s = t; if (leggi_file("today.txt", t, sizeof t) && numero(&s, &a) && numero(&s, &b) && b >= 0) { g_giorno = (int)a; g_fatte = b > MASSIMO ? MASSIMO : (int)b; } else g_giorno = g_fatte = 0;
}
static s64 passati(void) { s64 d = ora_adesso() - g_r.quando; return !g_r.id[0] || d < 0 ? SCADE_S : d; }   // orologio tornato indietro: non blocca
static int minuti_da_aspettare(void) { s64 d = passati(); return d >= ATTESA_S ? 0 : (int)((ATTESA_S - d + 59) / 60); }
static int rimaste(void) { return giorno_locale(ora_adesso()) != g_giorno ? MASSIMO : g_fatte >= MASSIMO ? 0 : MASSIMO - g_fatte; }
static void conta_richiesta(void) {
    int g = giorno_locale(ora_adesso()); char t[40]; if (g != g_giorno) { g_giorno = g; g_fatte = 0; }
    g_fatte++; snprintf(t, sizeof t, "%d %d\n", g_giorno, g_fatte); scrivi_file("today.txt", t);
}
static bool in_attesa(void) { return g_r.id[0] && !g_r.esito && passati() < SCADE_S; }

// --- messaggi ---
// Il valore di una stringa o di un numero/booleano in un JSON piatto scritto dal nostro pannello.
static bool campo(const char* j, const char* nome, char* out, size_t cap) {
    char k[24]; snprintf(k, sizeof k, "\"%s\":", nome); const char* p = strstr(j, k); out[0] = 0; if (!p) return false;
    p += strlen(k); bool s = *p == '"'; if (s) p++;
    size_t n = strcspn(p, s ? "\"\\" : ",}"); if (n >= cap || (s && p[n] != '"')) return false;
    memcpy(out, p, n); out[n] = 0; return true;
}
static bool manda(const char* sotto, const char* t, bool ritenuto) { return canale_manda(sotto, t, ritenuto); }
static void stato_app(bool aperta) {
    char t[260], e[120]; size_t q = 0; e[0] = 0;
    for (int i = 0; i < g_c.n; i++) if (g_c.disp[i].esito) q += snprintf(e + q, sizeof e - q, "%s%08x:%d", q ? "," : "", impronta(g_c.disp[i].url, strlen(g_c.disp[i].url)), g_c.disp[i].esito);
    snprintf(t, sizeof t, "{\"schema\":1,\"version\":\"" VERSIONE "\",\"open\":%s,\"key\":\"%s\",\"wait\":\"%s\",\"res\":\"%s\"}", aperta ? "true" : "false", g_chiave, in_attesa() ? g_r.id : "", e);
    manda("app", t, true);
}
static bool g_risposto; static int g_chiesti;             // minuti chiesti, se il genitore ne ha dati altri
static bool online(void) { return canale_in_linea(); }
static void attesa(const char* t);
// Un pezzo della configurazione. Quando c'e' tutta si salva, e i telefoni nuovi ricevono subito una notifica di conferma.
static bool pezzo_conf(const char* j) {
    static char t[CONF_MAX + 1], k[9]; static u32 visti; static Conf nuova; char d[210], a[12]; int i, n;
    if (!campo(j, "k", a, sizeof a) || strlen(a) != 8) return false;
    if (!strcmp(a, g_chiave)) return false;
    if (strcmp(a, k)) { memset(t, 0, sizeof t); visti = 0; strcpy(k, a); }
    if (!campo(j, "i", a, sizeof a) || (i = atoi(a)) < 0 || !campo(j, "n", a, sizeof a) || (n = atoi(a)) < 1 || n > 16 || i >= n || !campo(j, "d", d, sizeof d) || strlen(d) > 200) return false;
    memcpy(t + i * 200, d, strlen(d)); visti |= 1u << i; if (visti != (1u << n) - 1) return false;
    snprintf(a, sizeof a, "%08x", impronta(t, strlen(t))); visti = 0;
    if (strcmp(a, k) || !conf_leggi(&nuova, t)) { k[0] = 0; return false; }
    u32 quali = 0; for (int x = 0; x < nuova.n; x++) { bool c_era = false; for (int y = 0; y < g_c.n; y++) if (!strcmp(nuova.disp[x].url, g_c.disp[y].url)) { c_era = true; nuova.disp[x].esito = g_c.disp[y].esito; } if (!c_era) quali |= 1u << x; }
    g_c = nuova; strcpy(g_chiave, k); scrivi_file("notify.txt", t);
    if (quali) { int ok; char m[200]; attesa(T(COLLEGO)); snprintf(m, sizeof m, "{\"t\":\"on\",\"n\":\"%s\",\"c\":\"%s\"}", g_c.nome, g_console); invia_push(&g_c, quali, m, &ok); }
    stato_app(true); return true;
}
static bool ricevi(void) {                                  // vero se e' cambiato qualcosa sullo schermo
    char sotto[64], j[257], a[160]; bool cambia = false;
    for (int i = 0; i < 8 && canale_prendi(sotto, sizeof sotto, j, sizeof j); i++) {
        if (!campo(j, "schema", a, sizeof a) || strcmp(a, "1")) continue;
        if (sotto[0] == 'c') { if (pezzo_conf(j)) cambia = true;
        } else if (!strcmp(sotto, "answer/set") && in_attesa()) {
            if (!campo(j, "id", a, sizeof a) || strcmp(a, g_r.id) || !campo(j, "ok", a, sizeof a)) continue;
            g_r.esito = !strcmp(a, "true") ? 1 : 2; g_chiesti = g_r.minuti; if (campo(j, "minutes", a, sizeof a) && atoi(a) > 0 && atoi(a) <= 180) g_r.minuti = atoi(a);
            salva_richiesta(); stato_app(true); cambia = true; g_risposto = true;
        }
    }
    return cambia;
}

// --- schermo ---
typedef struct { Colore fondo, carta, tasto, testo, tenue, linea, tinta, verde, giallo; } Tema;
static const Tema k_temi[2] = {
    { RGB(238, 241, 245), RGB(255, 255, 255), RGB(221, 227, 236), RGB(24, 29, 38), RGB(74, 84, 101), RGB(216, 221, 230), RGB(11, 111, 168), RGB(8, 104, 62), RGB(134, 76, 0) },
    { RGB(22, 25, 31), RGB(31, 36, 45), RGB(41, 47, 59), RGB(241, 243, 246), RGB(176, 184, 198), RGB(48, 54, 66), RGB(110, 200, 255), RGB(86, 219, 160), RGB(255, 210, 122) } };
static const Tema* g_t;
#define BIANCO RGB(255, 255, 255)
#define PIENO RGB(11, 111, 168)
typedef struct { int x, y, w, h; u64 k; } Pulsante;
Pulsante g_pul[16]; int g_npul;                             // quelli sullo schermo adesso
static u64 g_fuoco, g_premuto;
#define K_MIN(i) (1ull << (40 + (i)))                       // solo da toccare o scegliere
#define K_RIPROVA HidNpadButton_X
#define N_MIN 6
static const int k_minuti[N_MIN] = { 5, 10, 15, 20, 30, 60 };
#define K_LINGUA HidNpadButton_Minus
#define K_AGG HidNpadButton_ZR
#define K_FAI K_MIN(8)
#define K_BETA HidNpadButton_Y
#define K_INDIETRO HidNpadButton_B

static void quanto(int m, char* o, size_t n) { if (m == 60) snprintf(o, n, "%s", T(ORA)); else snprintf(o, n, "%d %s", m, T(MINUTI)); }
static void base(int x, int y, int w, int h, u64 k, Colore c) {
    if (g_npul < 16) g_pul[g_npul++] = (Pulsante){ x, y, w, h, k };
    riquadro(x, y, w, h, 22, g_premuto == k ? g_t->linea : c);
    if (g_fuoco == k) bordo(x - 8, y - 8, w + 16, h + 16, 28, 5, g_t->tinta);
}
static void pulsante(int x, int y, int w, int h, u64 k, const char* t, bool primo) { base(x, y, w, h, k, primo ? PIENO : g_t->tasto); riga_adatta(x + 16, y + (h - 28) / 2, w - 32, 28, 16, primo && g_premuto != k ? BIANCO : g_t->testo, true, t, 1); }
static void testata(void) {
    sfondo(g_t->fondo); logo(40, 16, 56); riga(114, 28, 32, g_t->testo, true, "Ask for Time"); riga(114 + larghezza("Ask for Time", 32, true) + 18, 36, 20, g_t->tenue, false, VERSIONE); riquadro(0, 88, 1280, 1, 0, g_t->linea);
}
static void tasto_lingua(void) {                            // per ultimo: la scelta iniziale resta sui pulsanti della pagina
    int l = larghezza(k_nomi[g_l], 22, false) + 118, x = 1240 - l; base(x, 16, l, 56, K_LINGUA, g_t->carta);
    icona(IC_LINGUA, x + 34, 44, 28, g_t->tenue); riga(x + 60, 33, 22, g_t->testo, false, k_nomi[g_l]); riga(1240 - 38, 33, 22, g_t->tenue, true, "-");
}
static void tasto_agg(void) { int l = larghezza(k_nomi[g_l], 22, false) + 118, m = larghezza(T(AGG_APRI), 22, false) + 118, x = 1240 - l - 20 - m; base(x, 16, m, 56, K_AGG, g_t->carta); icona(IC_SCARICA, x + 34, 44, 28, g_t->tenue); riga(x + 60, 33, 22, g_t->testo, false, T(AGG_APRI)); riga_adatta(x + m - 48, 34, 34, 19, 14, g_t->tenue, true, "ZR", 1); }
// Pagina con un'icona grande, un titolo e un testo.
static void avviso(Icona i, Colore c, const char* titolo, const char* t1, const char* t2, const char* piccolo) {
    testata(); riquadro(140, 124, 1000, 420, 26, g_t->carta); icona(i, 640, 204, 96, c);
    riga_adatta(180, 270, 920, 44, 24, g_t->testo, true, titolo, 1);
    if (t1) riga_adatta(180, 338, 920, 30, 18, g_t->testo, false, t1, 1);
    if (t2) riga_adatta(180, 386, 920, 28, 18, c, true, t2, 1);
    if (piccolo) blocco(220, 440, 840, 92, 24, 16, g_t->tenue, false, piccolo, true);
}
// Quante richieste restano oggi: scritte e a pallini, pieni quelli ancora disponibili. Restituisce quanto e' largo.
static int contatore(int dove, int y, int n, bool centro) {
    char t[80]; snprintf(t, sizeof t, T(RIMASTE), n, MASSIMO); int l = larghezza(t, 24, true), w = l + 48 + MASSIMO * 34, x = centro ? dove - w / 2 : dove - w;
    riquadro(x, y, w, 52, 26, g_t->carta); riga(x + 24, y + 14, 24, n > 1 ? g_t->testo : g_t->giallo, true, t);
    for (int i = 0; i < MASSIMO; i++) { int cx = x + l + 40 + i * 34; if (i < n) riquadro(cx, y + 14, 24, 24, 12, n > 1 ? g_t->verde : g_t->giallo); else bordo(cx, y + 14, 24, 24, 12, 3, g_t->tenue); }
    return w;
}
typedef enum { CHIEDI, ATTESA, RISPOSTA, SCOLLEGATA, SENZA_AGENTE, AGGIORNA, AVVISO } Pagina;
static bool g_nota_ok = true, g_fallita, g_scaduta;
static Elenco g_elenco; static EsitoAgg g_agg; static char g_agg_rc[16]; static int g_scaricato = -1;
static void voce(int y, const char* a, const char* b) { riquadro(190, y, 900, 1, 0, g_t->linea); riga_adatta(190, y + 12, 600, 24, 15, g_t->tenue, false, a, 0); riga_adatta(800, y + 12, 290, 24, 15, g_t->testo, true, b, 2); }
static void pagina_agg(void) {
    const Versione* v = aggiornamento(&g_elenco, beta_scelta()); bool letto = g_elenco.stabile.c_e, beta = beta_scelta(); char b[200];
    testata(); riquadro(140, 112, 1000, 470, 26, g_t->carta);
    static const int e[] = { T_AGG_NIENTE, T_E_RETE, T_E_SERVER, T_E_ELENCO, T_E_FILE, T_E_SCRIVI, T_AGG_VUOTO };
    const char* t = k_t[g_l][e[g_agg]]; const char* q = strchr(t, '@');
    if (g_agg == AGG_OK && v) snprintf(b, sizeof b, "%s", v == &g_elenco.beta ? T(AGG_C_BETA) : T(AGG_C_E)); else if (q) snprintf(b, sizeof b, "%.*s%s%s", (int)(q - t), t, g_agg == AGG_SCRIVI ? "Ask-for-Time.nro" : g_agg_rc, q + 1); else snprintf(b, sizeof b, "%s", t);
    riga_adatta(190, 142, 900, 34, 20, g_agg != AGG_OK ? g_t->giallo : v ? g_t->tinta : g_t->verde, true, b, 0);
    voce(204, T(AGG_QUI), VERSIONE); voce(252, T(AGG_STABILE), letto ? g_elenco.stabile.testo : "-"); voce(300, T(AGG_BETA), letto && g_elenco.beta.c_e ? g_elenco.beta.testo : letto ? T(AGG_NESSUNA) : "-");
    base(190, 366, 900, 76, K_BETA, g_t->tasto); riga_adatta(216, 391, 700, 26, 16, g_t->testo, true, T(AGG_SCEGLI), 0);
    riquadro(986, 384, 76, 40, 20, beta ? PIENO : g_t->tenue); riquadro(beta ? 1026 : 990, 388, 32, 32, 16, BIANCO);
    snprintf(b, sizeof b, "%s", T(AGG_INFO2)); blocco(190, 460, 900, 50, 22, 14, g_t->tenue, false, b, true); blocco(190, 518, 900, 50, 22, 14, g_t->tenue, false, T(AGG_INFO1), true);
    if (v) snprintf(b, sizeof b, "%s %s", T(AGG_FAI), v->testo); else snprintf(b, sizeof b, "%s", T(AGG_RIPETI));
    pulsante(200, 612, 520, 76, K_FAI, b, v != NULL); pulsante(760, 612, 320, 76, K_INDIETRO, T(INDIETRO), false); tasto_lingua();
}
// All'apertura, se c'e' una versione nuova: una finestra sopra la pagina, con due sole scelte.
static Pagina g_sotto;
static void disegna(Pagina p);
static void finestra_avviso(void) {
    const Versione* v = aggiornamento(&g_elenco, beta_scelta()); char b[100]; bool beta = v == &g_elenco.beta; if (!v) return;
    scurisci(); g_npul = 0; riquadro(240, beta ? 170 : 190, 800, beta ? 380 : 340, 26, g_t->carta); int y = beta ? 170 : 190;
    icona(IC_SCARICA, 640, y + 58, 52, g_t->tinta); riga_adatta(280, y + 102, 720, 34, 20, g_t->testo, true, beta ? T(AGG_C_BETA) : T(AGG_C_E), 1);
    snprintf(b, sizeof b, "%s: " VERSIONE, T(AGG_QUI)); riga_adatta(280, y + 154, 720, 24, 15, g_t->tenue, false, b, 1);
    if (beta) riga_adatta(280, y + 192, 720, 22, 14, g_t->tenue, false, T(AGG_INFO2), 1);
    y += beta ? 260 : 220; snprintf(b, sizeof b, "%s %s", T(AGG_FAI), v->testo);
    pulsante(280, y, 440, 76, K_FAI, b, true); pulsante(752, y, 248, 76, K_INDIETRO, T(DOPO), false);
}
static void disegna(Pagina p) {
    if (p == AVVISO) { u64 f = g_fuoco, q = g_premuto; g_premuto = 0; disegna(g_sotto); g_fuoco = f; g_premuto = q; finestra_avviso(); return; }
    if (p == AGGIORNA) { g_npul = 0; pagina_agg(); bool c = false; for (int i = 0; i < g_npul; i++) if (g_pul[i].k == g_fuoco) c = true; if (!c) { g_fuoco = K_FAI; disegna(p); } return; }
    char a[40], b[200]; g_npul = 0; quanto(g_r.minuti, a, sizeof a);
    if (p == CHIEDI && !rimaste()) {
        snprintf(b, sizeof b, T(FINITE2), MASSIMO); avviso(IC_ORA, g_t->giallo, T(FINITE), b, NULL, NULL); contatore(640, 440, 0, true);
    } else if (p == CHIEDI) {
        int m = minuti_da_aspettare(); testata();
        riga_adatta(60, 116, 1160, 42, 26, g_t->testo, true, T(DOMANDA), 0);
        int l = contatore(1220, 172, rimaste(), false), w = 1130 - l; bool una = larghezza(T(NOTA), 21, false) <= w;
        blocco(60, una ? 184 : 173, w, 52, una ? 26 : 22, 18, g_t->tenue, false, T(NOTA), true);
        for (int i = 0; i < N_MIN; i++) {
            int x = 60 + i % 3 * 400, y = 252 + i / 3 * 164; bool ora = k_minuti[i] == 60; char n[8]; snprintf(n, sizeof n, "%d", ora ? 1 : k_minuti[i]);
            if (m) riquadro(x, y, 360, 140, 22, g_t->carta); else base(x, y, 360, 140, K_MIN(i), PIENO);
            Colore c = m ? g_t->tenue : g_premuto == K_MIN(i) ? g_t->testo : BIANCO;
            riga_adatta(x + 20, y + 12, 320, 76, 50, c, true, n, 1); riga_adatta(x + 20, y + 94, 320, 28, 18, c, true, ora ? strchr(T(ORA), ' ') + 1 : T(MINUTI), 1);
        }
        b[0] = 0; if (m) snprintf(b, sizeof b, T(ANCORA), m); else if (g_fallita) snprintf(b, sizeof b, "%s", T(NON_INVIATA)); else if (g_scaduta) snprintf(b, sizeof b, "%s", T(SCADUTA));
        if (b[0]) riga_adatta(60, 572, 1160, 26, 16, g_t->giallo, true, b, 0);
    } else if (p == ATTESA) {
        // Fino a quando vale la richiesta, cosi' il bambino sa quando puo' riprovare.
        char h[16], u[160], d[360]; int o = ora_locale(g_r.quando + SCADE_S); u[0] = 0;
        if (!rimaste()) snprintf(u, sizeof u, " %s", T(ULTIMA));
        else if (o >= 0) { snprintf(h, sizeof h, "%02d:%02d", o / 60, o % 60); u[0] = ' '; snprintf(u + 1, sizeof u - 1, T(VALE), h); }
        snprintf(d, sizeof d, "%s%s", g_nota_ok ? T(CHIUDI) : g_c.n ? T(NOTIFICA_NO) : T(SENZA_NOTIFICA), u);
        snprintf(b, sizeof b, T(CHIESTI), a); avviso(IC_ORA, g_t->tinta, T(INVIATA), b, T(ASPETTO), d);
    } else if (p == RISPOSTA) {
        snprintf(b, sizeof b, T(SI2), a);
        char c[40], d[200]; quanto(g_chiesti, c, sizeof c); snprintf(d, sizeof d, T(CHIESTI), c);
        if (g_r.esito == 1) avviso(IC_OK, g_t->verde, T(SI), b, NULL, g_chiesti && g_chiesti != g_r.minuti ? d : NULL); else avviso(IC_X, g_t->giallo, T(NO), T(NO2), NULL, NULL);
    } else { avviso(IC_X, g_t->giallo, p == SCOLLEGATA ? T(FUORI) : T(SENZA_AGENTE), p == SCOLLEGATA ? T(FUORI2) : NULL, NULL, p == SCOLLEGATA ? NULL : T(SENZA_AGENTE2)); }
    bool rip = p == SCOLLEGATA || p == SENZA_AGENTE;
    if (rip) pulsante(300, 612, 320, 76, K_RIPROVA, T(RIPROVA), true);
    pulsante(rip ? 660 : 480, 612, 320, 76, HidNpadButton_Plus, T(ESCI), false); tasto_lingua(); tasto_agg();
    bool c_e = false; for (int i = 0; i < g_npul; i++) if (g_pul[i].k == g_fuoco) c_e = true;
    if (!c_e) { g_fuoco = g_pul[0].k; disegna(p); }
}
static void attesa(const char* t) { scurisci(); riquadro(320, 280, 640, 160, 26, g_t->carta); riga_adatta(350, 344, 580, 30, 16, g_t->testo, true, t, 1); mostra(); }

static void cerca(void) { Result rc = 0; attesa(T(AGG_CERCO)); g_agg = agg_controlla(&g_elenco, &rc); snprintf(g_agg_rc, sizeof g_agg_rc, "0x%X", rc); }
static void avanti(int p) { if (p / 10 == g_scaricato) return; g_scaricato = p / 10; char t[160]; snprintf(t, sizeof t, "%s %d%%", T(AGG_SCARICO), p); disegna(AGGIORNA); attesa(t); }
static bool chiedi(int minuti) {
    char t[160]; const __typeof__(g_r) prima = g_r;
    g_fallita = g_scaduta = false; if (!online()) return false;
    if (!rimaste()) return true;
    snprintf(g_r.id, sizeof g_r.id, "%08x", a_caso()); g_r.minuti = minuti; g_r.quando = ora_adesso(); g_r.esito = 0;
    snprintf(t, sizeof t, "{\"schema\":1,\"id\":\"%s\",\"minutes\":%d,\"at\":%lld}", g_r.id, minuti, (long long)g_r.quando);
    if (!manda("request", t, true)) { g_r = prima; g_fallita = true; return true; }
    salva_richiesta(); conta_richiesta(); stato_app(true);
    // Si aspetta che l'agente la consegni.
    for (int i = 0; i < 25 && canale_in_coda(); i++) pausa(200);
    g_nota_ok = false;
    if (g_c.n) {
        char m[260]; int ok = 0; snprintf(m, sizeof m, "{\"t\":\"ask\",\"m\":%d,\"n\":\"%s\",\"c\":\"%s\",\"q\":\"%s\"}", minuti, g_c.nome, g_console, g_r.id);
        invia_push(&g_c, ~0u, m, &ok); g_nota_ok = ok > 0;
        // Orologio della console sbagliato: la richiesta riparte con l'ora vera, o il pannello la crederebbe scaduta.
        if (g_scarto) { snprintf(t, sizeof t, "{\"schema\":1,\"id\":\"%s\",\"minutes\":%d,\"at\":%lld}", g_r.id, minuti, (long long)(g_r.quando + g_scarto)); manda("request", t, true); }
        stato_app(true);
    }
    return true;
}

// --- tocco e frecce ---
static bool g_attendi;                                      // dopo un'azione il dito va prima alzato
static u64 tocco(bool* cambia) {
    HidTouchScreenState st = { 0 }; u64 sopra = 0, fatto = 0; static bool giu;
    if (!hidGetTouchScreenStates(&st, 1)) st.count = 0;
    if (st.count <= 0) { if (giu && g_premuto && !g_attendi) fatto = g_premuto; if (g_premuto) *cambia = true; giu = g_attendi = false; g_premuto = 0; return fatto; }
    if (g_attendi) { giu = true; return 0; }
    for (int i = 0; i < g_npul; i++) { const Pulsante* p = &g_pul[i]; int x = st.touches[0].x, y = st.touches[0].y; if (x >= p->x && x < p->x + p->w && y >= p->y && y < p->y + p->h) sopra = p->k; }
    if (!giu) { giu = true; if (sopra) { g_premuto = g_fuoco = sopra; *cambia = true; } }
    else if (g_premuto && sopra != g_premuto) { g_premuto = 0; *cambia = true; }
    return 0;
}
static void sposta(int dx, int dy) {
    const Pulsante* q = NULL; for (int i = 0; i < g_npul; i++) if (g_pul[i].k == g_fuoco) q = &g_pul[i];
    int meglio = 1 << 30; u64 k = g_fuoco; if (!q) return;
    for (int i = 0; i < g_npul; i++) {
        const Pulsante* p = &g_pul[i]; int ax = p->x + p->w / 2 - q->x - q->w / 2, ay = p->y + p->h / 2 - q->y - q->h / 2, avanti = dx * ax + dy * ay, lato = abs(dx ? ay : ax);
        if (avanti <= 8 || p == q) continue;
        int d = avanti + 2 * lato; if (d < meglio) { meglio = d; k = p->k; }
    }
    g_fuoco = k;
}

static EsitoCanale apri(void) {
    static char prima[160]; if (canale_aperto()) return CANALE_OK;
    EsitoCanale e = canale_apri(g_console); if (e == CANALE_OK) stato_app(true);
    if (strcmp(prima, canale_nota())) { snprintf(prima, sizeof prima, "%s", canale_nota()); scrivi_file("link-last.txt", prima); }   // per la diagnosi
    return e;
}
static Pagina scegli(void) {
    EsitoCanale e = apri(); if (e != CANALE_OK) return e == CANALE_NIENTE ? SENZA_AGENTE : SCOLLEGATA;
    if (!online()) return SCOLLEGATA;
    if (in_attesa()) return ATTESA;
    if (g_r.id[0] && !g_r.esito && passati() < 24 * 3600) g_scaduta = true;
    return CHIEDI;
}

// "Più tardi" vale un giorno per quella versione. Una versione ancora piu' nuova si propone subito.
static bool rimandata(const Versione* v) {
    char t[64]; size_t n = strlen(v->testo); char* s = t + n; long long q; if (!leggi_file("later.txt", t, sizeof t) || strncmp(t, v->testo, n) || *s != ' ' || !numero(&s, &q)) return false;
    s64 d = ora_adesso() - q; return d >= 0 && d < 24 * 3600;
}
static void rimanda(const Versione* v) { char t[64]; snprintf(t, sizeof t, "%s %lld\n", v->testo, (long long)ora_adesso()); scrivi_file("later.txt", t); }

int main(int argc, char** argv) {
    // Dov'e' questo file, per poterlo sostituire con una versione nuova.
    if (argc > 0 && argv[0] && !strncmp(argv[0], "sdmc:/", 6) && strlen(argv[0] + 5) < sizeof g_nro) { struct stat st; if (!stat(argv[0], &st)) strcpy(g_nro, argv[0] + 5); }
    { struct stat st; if (stat(CARTELLA, &st) && !stat(VECCHIA, &st)) rename(VECCHIA, CARTELLA); }
    if (!grafica_avvia()) return 1;
    hidInitializeTouchScreen(); scegli_lingua(); g_t = &k_temi[tema_console()];
    padConfigureInput(1, HidNpadStyleSet_NpadStandard); PadState pad; padInitializeDefault(&pad);
    // Una prima schermata subito: collegarsi puo' richiedere qualche istante.
    testata(); attesa(T(APRO));
    carica(); Pagina p = scegli(); bool cambia = true; int giro = 0, fuori = 0, m = -1;
    static Elenco nuovo; bool da_dire = false; novita_avvia();
    while (appletMainLoop()) {
        if (cambia) { disegna(p); cambia = false; }
        padUpdate(&pad); u64 k = padGetButtonsDown(&pad) & 0xffffffffu;
        int dx = !!(k & HidNpadButton_AnyRight) - !!(k & HidNpadButton_AnyLeft), dy = !!(k & HidNpadButton_AnyDown) - !!(k & HidNpadButton_AnyUp);
        if (dx || dy) { sposta(dx, dx ? 0 : dy); cambia = true; }
        if (k & HidNpadButton_A) k |= g_fuoco;
        k |= tocco(&cambia); if (k & (HidNpadButton_Plus | K_RIPROVA | K_LINGUA | K_AGG | K_FAI | K_BETA | K_INDIETRO | K_MIN(0) | K_MIN(1) | K_MIN(2) | K_MIN(3) | K_MIN(4) | K_MIN(5))) g_attendi = true;
        if (k & HidNpadButton_Plus) break;
        if (k & K_LINGUA) { g_l = (g_l + 1) % N_LINGUE; scrivi_file("language.txt", k_codici[g_l]); cambia = true; }
        // Mai mentre si aspetta una risposta o si sta toccando un pulsante.
        if (novita_pronta(&nuovo)) da_dire = true;
        if (da_dire && (p == CHIEDI || p == SCOLLEGATA || p == SENZA_AGENTE) && !g_premuto && !k) {
            const Versione* v = aggiornamento(&nuovo, beta_scelta()); da_dire = false;
            if (v && !rimandata(v)) { g_elenco = nuovo; g_agg = AGG_OK; g_sotto = p; p = AVVISO; g_fuoco = K_INDIETRO; g_attendi = true; disegna(p); cambia = false; }
        }
        if (p == AVVISO) {
            if (k & K_FAI) p = AGGIORNA;                     // e lo scarica qui sotto
            else { if (k & K_INDIETRO) { rimanda(aggiornamento(&g_elenco, beta_scelta())); p = scegli(); cambia = true; } mostra(); continue; }
        }
        if (p == AGGIORNA) {
            const Versione* v = aggiornamento(&g_elenco, beta_scelta());
            if (k & K_INDIETRO) { p = scegli(); cambia = true; }
            else if (k & K_BETA) { beta_imposta(!beta_scelta()); cambia = true; }
            else if ((k & K_FAI) && !v) { novita_ferma(); cerca(); cambia = true; }
            else if (k & K_FAI) {
                Result rc = 0; novita_ferma(); g_scaricato = -1; avanti(0); g_agg = agg_scarica(v, g_nro, avanti, &rc); snprintf(g_agg_rc, sizeof g_agg_rc, "0x%X", rc); cambia = true;
                if (g_agg == AGG_OK) {
                    static char per[210], arg[214]; snprintf(per, sizeof per, "sdmc:%s", g_nro); snprintf(arg, sizeof arg, "\"%s\"", per);
                    if (envHasNextLoad()) envSetNextLoad(per, arg);
                    disegna(p); attesa(T(AGG_FATTO)); pausa(2000); break;
                }
            }
            mostra(); continue;
        }
        if (k & K_AGG) { p = AGGIORNA; g_fuoco = 0; da_dire = false; disegna(p); novita_ferma(); cerca(); cambia = true; mostra(); continue; }
        if ((k & K_RIPROVA) && (p == SCOLLEGATA || p == SENZA_AGENTE)) { p = scegli(); cambia = true; }
        if (p == CHIEDI && !minuti_da_aspettare() && rimaste()) for (int i = 0; i < N_MIN; i++) if (k & K_MIN(i)) {
            attesa(T(INVIO)); p = !chiedi(k_minuti[i]) ? SCOLLEGATA : g_fallita ? CHIEDI : ATTESA; cambia = true; break;
        }
        // Circa due volte al secondo: messaggi in arrivo, collegamento, minuti che passano.
        if (giro < 300 && giro % 30 != 29 && canale_aperto() && ricevi()) { cambia = true; if (g_risposto && p == ATTESA) p = RISPOSTA; g_risposto = false; }
        if (++giro % 30 == 0) {
            if (canale_aperto() && ricevi()) { cambia = true; if (g_risposto && p == ATTESA) p = RISPOSTA; g_risposto = false; }
            fuori = canale_aperto() && online() ? 0 : fuori + 1;
            if (p == CHIEDI && fuori >= 6) { p = scegli(); cambia = true; }
            else if (p >= SCOLLEGATA && giro % 600 == 0) { Pagina q = scegli(); if (q != p) { p = q; cambia = true; } }
            else if (p == ATTESA && !in_attesa()) { p = scegli(); cambia = true; }
            else if (p == ATTESA && !canale_aperto()) apri();      // l'agente e' ripartito
            int n = minuti_da_aspettare() + 100 * rimaste(); if (n != m) { m = n; cambia = true; }
        }
        mostra();
    }
    if (canale_aperto()) { stato_app(false); for (int i = 0; i < 10 && canale_in_coda(); i++) pausa(100); }
    canale_chiudi(); novita_ferma();
    grafica_chiudi(); return 0;
}
