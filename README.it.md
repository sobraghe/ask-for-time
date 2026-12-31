# Ask for Time

*[Read in English](README.md)*

**Un'app che affianca [PlayGuard](https://github.com/boreale-labs/PlayGuard)** di [JigSawFr](https://github.com/JigSawFr), per console Nintendo Switch modificate: con questa un bambino può **chiedere altro tempo di gioco**. Il genitore riceve una notifica sul telefono e risponde dal [pannello di controllo parentale](https://github.com/sobraghe/parental-control-panel): accetta, dà un tempo diverso oppure rifiuta.

![I sei tempi tra cui scegliere](docs/ask-it.png)

## Lavora insieme a PlayGuard

Questa app affianca PlayGuard e non è un controllo parentale a sé: **senza PlayGuard e il suo accesso remoto non fa niente.** Ogni parte ha il suo compito:

| Parte | Che cosa fa |
|---|---|
| **[PlayGuard](https://github.com/boreale-labs/PlayGuard)** di [JigSawFr](https://github.com/JigSawFr), sulla console | Applica i limiti, l'ora della nanna, i blocchi e il PIN. Riceve i comandi tramite il suo agente, Boréale. **Necessario** |
| **[Pannello Parental Control](https://github.com/sobraghe/parental-control-panel)**, sul telefono o sul computer | Mostra i dati di PlayGuard e gli manda i tuoi comandi. **Necessario** per rispondere alle richieste |
| **Ask for Time (questa app)**, sulla console | Permette a tuo figlio di chiedere altro tempo. Può solo chiedere: decidi tu dal pannello, e PlayGuard aggiunge il tempo |

Le tre parti si parlano attraverso il tuo broker MQTT. La notifica, invece, la manda la console, cifrata, direttamente al telefono. Questo è un progetto indipendente: per domande e problemi di PlayGuard vai alla [sua pagina](https://github.com/boreale-labs/PlayGuard).

## Come funziona

![Dalla richiesta alla risposta, in quattro passaggi](docs/flow-it.png)

*Dati di esempio. La notifica è un'illustrazione: l'aspetto dipende dal telefono.*

1. Il bambino apre l'app e sceglie 5, 10, 15, 20, 30 minuti o 1 ora.
2. Ai telefoni dei genitori arriva una notifica.
3. Un genitore la tocca, sceglie quanti minuti dare oppure rifiuta.
4. Il tempo si aggiunge da solo. L'app mostra la risposta, se è ancora aperta.

## Che cosa serve

- Nintendo Switch con [Atmosphère](https://github.com/Atmosphere-NX/Atmosphere)
- PlayGuard 1.4.0 o successivo con l'accesso remoto funzionante. Provato con la 1.4.0 e con una versione di sviluppo della prossima. Con la 1.4.0 il collegamento non deve usare TLS
- Il pannello di controllo parentale, dalla versione 1.0.0

## Installazione

1. Estrai `Ask-for-Time.zip` nella cartella principale della scheda SD. L'app sta in una cartella sua: `switch/Ask-for-Time/Ask-for-Time.nro`.
2. Dal telefono apri il pannello, vai in **Avanzate › Richieste di altro tempo** e tocca **Attiva le notifiche su questo dispositivo**. Su iPhone e iPad, prima aggiungi il pannello alla schermata Home e aprilo da lì.
3. Lascia aperto il pannello e avvia una volta l'app sulla console. Al telefono arriva una notifica di conferma.

Ripeti il passo 2 per ogni telefono, poi riapri l'app con il pannello aperto.

## Da sapere

- **Bisogna chiedere prima che il tempo finisca.** Quando la console mostra la schermata di tempo scaduto non si può aprire nessuna app.
- Se si apre l'app dalla schermata HOME, il gioco in corso si chiude: prima bisogna salvare.
- Tre richieste al giorno (dalla 0.5.0), al massimo una ogni 10 minuti. L'app mostra quante ne restano. Ogni richiesta conta, sia che la risposta sia sì sia che sia no. Senza risposta, la richiesta scade dopo 3 ore.
- L'app parla inglese, italiano, francese, tedesco, spagnolo, portoghese e olandese. Parte nella lingua della console; con **-** si cambia.
- **Aggiornamenti** (ZR) cerca una versione nuova qui su GitHub. Dalla 0.5.0 l'app controlla anche all'apertura e ti avvisa se ce n'è una: scegli tu se aggiornare subito o più tardi. Il file viene controllato (dimensione e SHA-256) prima di sostituire quello vecchio. Con **Ricevi anche le beta** (Y) arrivano anche le versioni di prova, che possono avere difetti.

## Privacy

- La notifica contiene il nome della console nel pannello e i minuti chiesti. La console la cifra per ogni telefono (Web Push): Google, Apple o Mozilla la consegnano senza poterla leggere. Non c'è nessun'altra app e nessun altro server.
- La richiesta passa anche dal tuo broker MQTT, come tutti i messaggi di PlayGuard.
- L'app non contiene il token del broker e non legge né cambia il controllo parentale. Con PlayGuard 1.4.0, il cui agente non offre il collegamento alle altre app, legge le impostazioni del broker dal file di PlayGuard sulla scheda SD e si collega da sola. Non le copia e non le mostra.
- Sulla scheda SD scrive solo in `config/ask-for-time`. Non condividere `notify.txt`: contiene la chiave per mandare notifiche ai tuoi telefoni.

## Compilazione

Servono devkitPro (devkitA64, libnx, switch-tools), Python 3 e zip. Avvia `./build.sh`: i file finiscono in `build/`.

I file delle versioni pubblicate sono fatti con strumenti assemblati dai sorgenti ufficiali di newlib, libnx e switch-tools. **Le impostazioni predefinite di devkitPro in `build.sh` non sono ancora state provate**: le segnalazioni sono benvenute.

## Avvertenza

Usalo a tuo rischio. È un progetto indipendente, non affiliato a Nintendo e non realizzato né approvato dall'autore di PlayGuard. Segnala qui i suoi problemi, non a PlayGuard.

## Problemi e idee

È un progetto giovane, provato finora su due console. Se qualcosa non funziona o hai un suggerimento, apri una [segnalazione](https://github.com/sobraghe/ask-for-time/issues). **Non allegare mai `notify.txt` o `link.conf`**: contengono chiavi e token.

Le modifiche escono prima come beta (segnate *Pre-release*, per esempio `0.5.0-beta.1`) e diventano release normali (`0.5.0`) dopo la prova. Una richiesta come questa è anche tra [le idee nella roadmap di PlayGuard](https://github.com/boreale-labs/PlayGuard/issues/947).

## Licenza e crediti

[GPLv3 o successiva](LICENSE). Di sobraghe.

- [boreale-link](https://github.com/boreale-labs/boreale-link) di JigSawFr (GPLv3 o successiva): i file `bl_*` e `mqtt_*`, usati per parlare con l'agente di PlayGuard e con il broker
- [micro-ecc](https://github.com/kmackay/micro-ecc) di Kenneth MacKay (BSD 2-Clause), in `source/uecc`
- [stb_truetype](https://github.com/nothings/stb) di Sean Barrett (pubblico dominio / MIT)
- [libnx](https://github.com/switchbrew/libnx) di switchbrew e collaboratori (ISC)
