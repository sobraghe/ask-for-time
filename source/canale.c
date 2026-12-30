#include "canale.h"
#include <switch.h>
#include <stdio.h>
#include <string.h>
#include "bl_relay_nx.h"
#include "bl_link_conf.h"
#include "bl_net.h"
#include "mqtt_client.h"
#include "rete.h"
#define MODULO "asktime"
#define CODA 24

static bool s_diretto, s_rete; static char s_nota[160] = "";
const char* canale_nota(void) { return s_nota; }

// --- collegamento diretto ---
static BlTcp s_tcp; static MqttClient s_c; static u8 s_rx[4096]; static BlLinkConf s_conf;
static char s_base[48], s_disp[2][64]; static int s_stato[2];                    // i due id possibili: 0 non si sa, 1 online, -1 offline
static struct { char sotto[64], testo[257]; } s_coda[CODA]; static int s_da, s_n;
static void messaggio(void* u, const MqttPublish* m) {
    (void)u;
    for (int i = 0; i < 2; i++) if (m->topic_len == strlen(s_disp[i]) && !memcmp(m->topic, s_disp[i], m->topic_len)) { s_stato[i] = m->payload_len == 6 && !memcmp(m->payload, "online", 6) ? 1 : -1; return; }
    char inizio[64]; int n = snprintf(inizio, sizeof inizio, "%s/" MODULO "/", s_base);
    if (!s_base[0] || m->topic_len <= (size_t)n || memcmp(m->topic, inizio, n) || m->payload_len > 256 || m->topic_len - n >= sizeof s_coda[0].sotto || s_n >= CODA) return;
    int q = (s_da + s_n++) % CODA;
    memcpy(s_coda[q].sotto, m->topic + n, m->topic_len - n); s_coda[q].sotto[m->topic_len - n] = 0;
    memcpy(s_coda[q].testo, m->payload, m->payload_len); s_coda[q].testo[m->payload_len] = 0;
}
static bool gira(int ms) { return s_c.connected && mqtt_client_poll(&s_c, ms) >= 0 && s_c.connected; }
static void diretto_chiudi(void) { mqtt_client_close(&s_c, true); s_diretto = false; s_base[0] = 0; s_n = 0; if (s_rete) { rete_socket(false); s_rete = false; } }
static EsitoCanale diretto_apri(char id[9]) {
    static char t[8192]; FILE* f = fopen("sdmc:/" BL_LINK_CONF_FILE, "rb"); if (!f) { snprintf(s_nota, sizeof s_nota, "no agent, no link.conf"); return CANALE_NIENTE; }
    size_t n = fread(t, 1, sizeof t, f); fclose(f); bl_link_conf_defaults(&s_conf); bl_link_conf_parse(&s_conf, t, n); memset(t, 0, sizeof t);
    if (!s_conf.enabled || !s_conf.host[0] || !bl_link_id_valid(s_conf.console_id) || (!s_conf.username[0] && !s_conf.allow_anonymous)) { snprintf(s_nota, sizeof s_nota, "no agent, link off"); return CANALE_NIENTE; }
    if (s_conf.tls) { snprintf(s_nota, sizeof s_nota, "no agent, direct link not possible with tls"); return CANALE_NIENTE; }
    if (!rete_in_linea() || !rete_socket(true)) { snprintf(s_nota, sizeof s_nota, "direct: console offline"); return CANALE_SCOLLEGATO; }
    s_rete = true; s_base[0] = 0; s_n = s_da = 0; s_stato[0] = s_stato[1] = 0;
    // Sulla emuMMC la prima cifra dell'id e' diversa (sync_conf_device_id): si guarda quale dei due e' in linea.
    char alt[9]; strcpy(alt, s_conf.console_id); int v = (alt[0] <= '9' ? alt[0] - '0' : alt[0] - 'a' + 10) ^ 8; alt[0] = (char)(v < 10 ? '0' + v : 'a' + v - 10);
    snprintf(s_disp[0], sizeof s_disp[0], "%s/%s/availability", s_conf.topic_prefix, s_conf.console_id); snprintf(s_disp[1], sizeof s_disp[1], "%s/%s/availability", s_conf.topic_prefix, alt);
    char cid[24]; snprintf(cid, sizeof cid, "aft-%s-%06x", s_conf.console_id, (unsigned)(randomGet64() & 0xffffff));
    mqtt_client_init(&s_c, bl_tcp_io(&s_tcp), s_rx, sizeof s_rx, bl_now_ms, messaggio, NULL);
    // Nessun "ultimo messaggio": la presenza della console la dice solo l'agente.
    MqttConnect o = { .client_id = cid, .username = s_conf.username[0] ? s_conf.username : NULL, .password = s_conf.password[0] ? s_conf.password : NULL, .keepalive_s = 60, .clean_session = true, .version = s_conf.mqtt_version == BlLinkMqtt_V5 ? MQTT_V5 : MQTT_V311, .max_packet = sizeof s_rx };
    const char* due[2] = { s_disp[0], s_disp[1] }; const u8 q1[2] = { 1, 1 };
    if (mqtt_client_connect(&s_c, s_conf.host, s_conf.port, &o, 7000) < 0 || mqtt_client_subscribe(&s_c, due, q1, 2, 2, 5000) < 0) {
        snprintf(s_nota, sizeof s_nota, "direct: %.140s", s_c.error); diretto_chiudi(); return CANALE_SCOLLEGATO;
    }
    for (int i = 0; i < 30 && s_stato[0] != 1 && s_stato[1] != 1; i++) if (!gira(100)) break;
    int q = s_stato[0] == 1 ? 0 : s_stato[1] == 1 ? 1 : -1;
    if (q < 0) { snprintf(s_nota, sizeof s_nota, "direct: the agent is not online on the broker"); diretto_chiudi(); return CANALE_NIENTE; }
    snprintf(id, 9, "%s", q ? alt : s_conf.console_id); snprintf(s_base, sizeof s_base, "%s/%s", s_conf.topic_prefix, id); if (q) { char x[64]; strcpy(x, s_disp[1]); strcpy(s_disp[1], s_disp[0]); strcpy(s_disp[0], x); }
    char filtro[64]; snprintf(filtro, sizeof filtro, "%s/" MODULO "/+/set", s_base); const char* uno[1] = { filtro };
    if (mqtt_client_subscribe(&s_c, uno, q1, 1, 1, 5000) < 0) { snprintf(s_nota, sizeof s_nota, "direct: %.140s", s_c.error); diretto_chiudi(); return CANALE_SCOLLEGATO; }
    s_stato[0] = 1; s_diretto = true; snprintf(s_nota, sizeof s_nota, "direct"); return CANALE_OK;
}

// --- quello che usa l'app ---
EsitoCanale canale_apri(char id[9]) {
    if (canale_aperto()) return CANALE_OK;
    if (s_rete) diretto_chiudi();
    BlRelayHelloReply h; u32 rc = 0;
    if (bl_relay_open(MODULO, VERSIONE, &h, &rc)) { snprintf(id, 9, "%.8s", h.console_id); snprintf(s_nota, sizeof s_nota, "agent"); return CANALE_OK; }
    return diretto_apri(id);
}
bool canale_aperto(void) { return s_diretto ? s_c.connected : bl_relay_connected(); }
bool canale_in_linea(void) { if (s_diretto) return gira(1) && s_stato[0] == 1; BlRelayStatus s; return R_SUCCEEDED(bl_relay_status(&s)) && s.online; }
bool canale_in_coda(void) { if (s_diretto) return false; BlRelayStatus s; return R_SUCCEEDED(bl_relay_status(&s)) && s.outbox; }
bool canale_manda(const char* sotto, const char* testo, bool ritenuto) {
    if (!s_diretto) return R_SUCCEEDED(bl_relay_publish(sotto, testo, strlen(testo), ritenuto));
    char t[128]; snprintf(t, sizeof t, "%s/" MODULO "/%s", s_base, sotto); return s_c.connected && mqtt_client_publish(&s_c, t, testo, strlen(testo), ritenuto) == 0;
}
bool canale_prendi(char* sotto, size_t ns, char* testo, size_t nt) {
    if (s_diretto) {
        gira(1); if (!s_n) return false;
        snprintf(sotto, ns, "%s", s_coda[s_da].sotto); snprintf(testo, nt, "%s", s_coda[s_da].testo); s_da = (s_da + 1) % CODA; s_n--; return true;
    }
    static BlRelayInOrder o; bool c_e = false;
    while (R_SUCCEEDED(bl_relay_pop_order(&o, &c_e)) && c_e) { if (o.payload_len >= nt) continue; snprintf(sotto, ns, "%s", o.sub); memcpy(testo, o.payload, o.payload_len); testo[o.payload_len] = 0; return true; }
    return false;
}
void canale_chiudi(void) { if (s_diretto || s_rete) diretto_chiudi(); else bl_relay_close(); }
