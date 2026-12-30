#pragma once
#include <switch.h>
#include <stdbool.h>
// Notifiche Web Push mandate direttamente dalla console (RFC 8291 e 8292), senza server in mezzo.
// Il contenuto e' cifrato per il telefono: chi lo consegna (Google, Apple, Mozilla) non lo legge.
#define MAX_DISPOSITIVI 6
typedef struct { char url[600], p[90], a[26]; int esito; } Dispositivo;     // esito: 0 mai provato, codice HTTP, -1 non raggiunto
typedef struct { char d[45], sub[160], nome[130]; Dispositivo disp[MAX_DISPOSITIVI]; int n; } Conf;
u32 impronta(const char* s, size_t n);                 // FNV-1a, la stessa del pannello
bool conf_leggi(Conf* c, const char* testo);           // chiave|contatto|nome|url|p|a|url|p|a...
extern s64 g_scarto;                                   // di quanto l'ora vera (del server) supera quella della console, se piu' di mezz'ora
s64 ora_di_rete(void);
bool invia_push(const Conf* c, const u32 quali, const char* messaggio, int* riusciti);   // quali: un bit per dispositivo. falso = senza rete
