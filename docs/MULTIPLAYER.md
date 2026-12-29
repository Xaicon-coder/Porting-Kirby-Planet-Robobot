# Giocare in due a distanza

Obiettivo: un secondo Kirby che aiuta il primo nella modalità storia e può fare tutto, tranne salire sul robot. Ogni
giocatore sta davanti al proprio dispositivo.

| Parte | Stato |
|---|---|
| Collegamento tra i due giocatori: immagini, audio e comandi | Provato con il nostro programma per 3DS, non ancora tra due case |
| Secondo Kirby nel gioco | Provato nel Livello 1, anche per tre minuti attraverso la rete sullo stesso computer. Non provato nel resto della storia |

## Come funziona

Il gioco gira solo dal primo giocatore. Il suo computer manda immagini e audio al secondo e riceve i suoi comandi.

- **Il secondo non ha bisogno del gioco.** Usa `planetport-player2`, che non contiene nulla di Nintendo.
- **Le partite non possono divergere,** perché ce n'è una sola. L'altra strada, due copie del gioco che avanzano
  insieme, chiede che ogni calcolo sia identico su computer diversi: alla prima differenza la partita si rompe.
- **Il costo è il ritardo:** il secondo vede il risultato dei suoi tasti dopo il tempo di andata e ritorno della rete.
  Il primo gioca senza ritardo.

## Il secondo Kirby

- È arancione e ha vita, comandi e abilità propri. Vite, stelle e adesivi sono in comune con il primo.
- Se cade o resta senza energia torna dopo tre secondi accanto al primo, che non perde vite.
- Se esce dallo schermo per più di un secondo torna accanto al primo.
- Lascia l'abilità con SELECT. Il tasto sullo schermo inferiore vale solo per il primo.
- Non può salire sul robot e non può attraversare le porte da solo: è il primo a cambiare stanza.
- Non c'è nei livelli di volo.
- Nella storia difficile i nemici hanno più vita quando si gioca in due.

## Collegarsi

1. Il primo apre il menu (F1 o Esc) e sceglie **Gioca con un amico**, poi **Apri la partita a un amico**. Il gioco si riavvia,
   perché il secondo Kirby ha bisogno di memoria in più. Poi torna nella stessa pagina e sceglie **Copia l'invito**.
2. Manda il codice all'amico, in privato: chi ce l'ha può entrare.
3. L'amico copia il codice, apre `planetport-player2` e preme Invio.

La prima volta Windows può chiedere al primo giocatore se consentire a PlanetPort di usare la rete: bisogna consentire,
altrimenti l'amico non riesce a entrare. Se si è già scelto di no, si cambia in Sicurezza di Windows, Firewall e
protezione rete, Consenti app tramite firewall.

Nella stessa rete non serve altro. Via Internet PlanetPort chiede al router di aprire la porta UDP 27316 (UPnP). Se il
router non lo permette, il menu lo dice: si può aprire la porta a mano, oppure usare una VPN come Tailscale su entrambi i
computer prima di aprire la partita.

La connessione è diretta: PlanetPort non usa server suoi e non registra nulla.

## Il protocollo

Il codice sta in [`planetport/rete/`](../planetport/rete), l'aggancio al motore in `engine/runtime/coop.cpp`.

- **Sicurezza.** L'invito contiene una chiave casuale di 128 bit, nuova a ogni partita. I pacchetti sono cifrati e
  autenticati con ChaCha20-Poly1305; quelli falsi, cambiati o ripetuti si scartano. A chi non ha la chiave non si risponde.
- **Immagini.** VP8, 800×720: schermo superiore a 800×480 e quello inferiore sotto. I pezzi persi si richiedono; la
  qualità scende da sola se la rete non regge (da 0,5 a 8 Mbit/s).
- **Audio.** Opus a 112 kbit/s. Ogni pacchetto ripete il precedente, così una perdita isolata non si sente.
- **Comandi.** Ogni pacchetto ripete gli ultimi 12 stati: una pressione breve arriva anche se si perdono pacchetti.

## Prove

```sh
cmake -S planetport/rete -B build-rete -G Ninja && ninja -C build-rete && ./build-rete/prova_rete
python3 planetport/prova_due.py      # dopo planetport/prova.py
```

La prima simula anche il 10% di pacchetti persi e 80 ms di andata e ritorno. La seconda avvia due programmi veri, con il
nostro programma per 3DS al posto del gioco.
