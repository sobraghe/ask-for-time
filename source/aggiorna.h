#pragma once
#include <switch.h>
#include <stdbool.h>
#include <stddef.h>
// Aggiornamenti da GitHub. updates.txt, nel repository, elenca una versione per canale:
//   stable  0.5.0        390000 <sha256>
//   preview 0.6.0-beta.1 395000 <sha256>
// Le beta di una versione si chiamano X.Y.Z-beta.N e vengono prima di X.Y.Z. Il loro canale e' "preview" perche' le app
// fino alla 0.4.1 leggono solo numeri X.Y.Z: ignorano un canale sconosciuto, ma con "beta" rifiuterebbero tutto l'elenco.
typedef struct { bool c_e; int v[4]; char testo[20]; size_t dim; u8 sha[32]; } Versione;
typedef struct { Versione stabile, beta; } Elenco;
typedef enum { AGG_OK, AGG_SENZA_RETE, AGG_SERVER, AGG_ELENCO, AGG_FILE, AGG_SCRIVI, AGG_VUOTO } EsitoAgg;
#define FILE_ELENCO "https://raw.githubusercontent.com/sobraghe/ask-for-time/main/updates.txt"
#define FILE_NRO "https://github.com/sobraghe/ask-for-time/releases/download/v%s/Ask-for-Time.nro"
bool elenco_leggi(char* testo, Elenco* e);                       // modifica il testo
const Versione* aggiornamento(const Elenco* e, bool beta);       // NULL = niente di piu' recente
EsitoAgg agg_controlla(Elenco* e, Result* rc);
EsitoAgg agg_scarica(const Versione* v, const char* percorso_nro, void (*avanti)(int per_cento), Result* rc);
void agg_interrompi(bool si);                                     // da un altro thread: il controllo in corso finisce subito con un errore
bool nro_sostituisci(const char* percorso, const void* dati, size_t n);   // in main.c
