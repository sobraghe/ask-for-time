#pragma once
#include <stdbool.h>
#include <stddef.h>
// Il collegamento con il pannello. Di norma passa dall'agente di PlayGuard (servizio bl:link). L'agente della 1.4.0 non riesce
// ad accendere quel servizio (boreale-link#100, corretto dopo): in quel caso l'app apre un collegamento suo con le impostazioni
// che PlayGuard tiene in config/boreale/link.conf. Le legge soltanto: non le copia e non le mostra.
typedef enum { CANALE_OK, CANALE_NIENTE, CANALE_SCOLLEGATO } EsitoCanale;
EsitoCanale canale_apri(char id[9]);            // id della console
bool canale_aperto(void);
bool canale_in_linea(void);
bool canale_in_coda(void);                      // c'e' ancora qualcosa da consegnare
bool canale_manda(const char* sotto, const char* testo, bool ritenuto);
bool canale_prendi(char* sotto, size_t ns, char* testo, size_t nt);      // vero: un messaggio, senza "asktime/"
void canale_chiudi(void);
const char* canale_nota(void);                  // per la diagnosi: "agent", "direct" o il motivo dell'errore
