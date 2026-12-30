#pragma once
#include <switch.h>
#include <stdbool.h>
#define ERR_LOCALE MAKERESULT(Module_Libnx, LibnxError_IoError)
typedef struct { int fd; bool ctx_ok, conn_ok; SslContext ctx; SslConnection conn; } Tls;
typedef enum { RETE_OK, RETE_SENZA, RETE_ERRORE } EsitoRete;
EsitoRete rete_apri(Result* rc);               // controlla che la console sia in linea e apre i servizi
void rete_chiudi(void);
bool rete_in_linea(void);
bool rete_socket(bool acceso);                 // conta gli usi: il collegamento e le notifiche possono averlo aperto insieme
Result tls_apri(Tls* t, const char* host);     // porta 443, certificato e nome del server sempre verificati
void tls_chiudi(Tls* t);
