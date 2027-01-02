# Area: grafica e schermi

## Obiettivo
Un'immagine da gioco nativo per PC, fedele all'originale, con le opzioni chieste dai giocatori: upscaling AI, texture HD,
schermo unico, 3D, schermi larghi.

## Stato
- **Upscaling AI:** in `main` (PR 32), non ancora pubblicato. Con Kirby circa 60 fps nel menu e all'inizio del primo livello,
  con circa 1 GB in più di memoria video. Non provati: resto del gioco, altre schede, rete leggera.
- **Difetti dell'AI:** corretti nel motore contorni, righe sottili, macchioline e ombre; con Kirby titolo, mappa e inizio del
  primo livello sono vicini all'originale, fps invariati con la prima correzione, non rimisurati con l'ultima. Restano un po' tondi i triangoli in basso della
  freccia nel livello 1-1. Non ricontrollata la roccia. Aperti uno stacco tra due pezzi di terreno e scatti fino a 194 ms
  nelle scene della storia. Le lettere spigolose nei pulsanti della pausa sono il carattere del gioco: non passano dall'AI
  ma da `vk_texnet`; con l'AI grande vengono peggio (alcune sfocate, altre nitide).
- **Fps nella mappa:** la mappa del mondo (il pianeta) è disegnata dal gioco a 30, anche con l'AI spenta; quella dell'area a 60.
- **Texture HD (issue 29):** codice scritto ma **non nel repository**, per scelta del proprietario: va chiesto a lui (due
  patch da applicare sopra `a446992`). Provato solo con un pacchetto finto, 8 controlli su 8, driver software su Linux. Non
  verificati: compilazione completa, Windows, Kirby, corrispondenza dei nomi dei pacchetti vecchi (funzione `plain_bytes`).
- **Schermo unico (issue 30):** aspetto deciso, nessun codice. Il motore ha già una disposizione a uno schermo, un pannello in
  sovrapposizione e informazioni sopra l'immagine; per Kirby manca il profilo.
- **3D stereoscopico (issue 31):** non iniziato. La seconda patch aggiunge solo strumenti di prova. Non si sa se il gioco
  disegni l'occhio destro.
- **Motore nuovo, prova delle ombre:** ombre morbide e ombre di contatto, spente di serie; per ora si accendono solo con la
  variabile `GPU_SCENE` (1 morbide, 2 contatti, 3 entrambe), non dal menu. Codice in `gpu/vk_scene.inl` e
  `gpu/vk_scene_shaders.h`, agganci brevi in `vulkan.cpp` e `fsgen.cpp`. L'ombra sotto i personaggi resta nel punto e della
  misura decisi dal gioco, ma sfumata. Provate rigiocando immagini fisse del livello 1-1: circa 0,3 ms le morbide, 0,5 i
  contatti, 0,65 insieme (RTX 5070 Ti, 1080p). Spente, l'immagine è identica a prima. Viste in movimento nelle prime due
  stanze dell'1-1, senza misurare gli fps. Non verificati: altri livelli, robot, boss, altre schede, telefoni, scene divise in più gruppi di disegno, livello di controllo Vulkan.
- **Motore nuovo, prova dei modelli arrotondati:** tutti gli oggetti illuminati, Kirby compreso; spenta di serie, si accende con
  `GPU_ROUND=4` (triangoli per lato, da 2 a 8). Codice in `gpu/vk_round.inl` e `gpu/vk_round_shaders.h`. Uno shader di calcolo
  divide i triangoli dopo i programmi del gioco e li curva seguendo le normali del gioco; ombre e profondità usano la stessa forma.
  Nessun elenco di texture: un lato si curva se le normali girano a entrambi i capi, per meno di circa 70 gradi; restano dritti
  gli spigoli, le facce che finiscono in uno spigolo (terreno) e l'erba con normali finte. I vicini si cercano una volta per
  oggetto, riconosciuto dai suoi vertici (`MSeg::id`). Provata rigiocando tre immagini fisse dell'1-1: 0,3-0,4 ms in più, circa
  3 ms nell'immagine in cui tutto è nuovo (RTX 5070 Ti, 1080p). Spenta, l'immagine è identica a prima. Difetto noto: bordo dei
  paletti appena ondulato, primo tratto dei gomiti quasi dritto. Vista in movimento nelle prime due stanze dell'1-1.
  Non verificati: fps in tempo reale (`RECOMP_DETERMINISTIC` usa un tempo simulato e segna sempre 60: per misurarli va
  tolto), altri personaggi e livelli, altre schede, telefoni, pacchetti di texture, livello di controllo Vulkan. Attenzione: un `return` dentro cicli annidati dello shader fa chiudere il driver NVIDIA.
- **Motore nuovo, prova di luce, materiali e texture insieme (solo 1-1):** spenta di serie, nessuna voce nel menu. `GPU_LEVEL`
  da 1 (Molto bassa) a 5 (Ultra) sceglie effetti, ombre e arrotondamento; `GPU_SCENE` e `GPU_ROUND` hanno la precedenza.
  `GPU_SCENE` è una somma: 1 ombre morbide, 2 contatti, 4 luce calda e cielo, 8 contorni, 16 rimbalzo dal terreno, 32 foschia,
  64 vetro, 128 mappe di materiale (`gpu/vk_texmat.*`); 255 tutto. Rimbalzo e riflessi leggono l'immagine precedente, ridotta.
  Costanti regolate sull'1-1. Spenta, l'immagine è identica a prima in tre catture. Tempi della GPU rigiocando il salto dell'1-1
  (RTX 5070 Ti, risoluzione 5x, MSAA 4x), prima degli ultimi ritocchi: spento 0,19 ms, livelli da 1 a 5: 0,70, 0,85, 1,15,
  1,56, 2,36 ms. In tempo reale, prime due stanze: tutto acceso (livello 4) 56,5, 59,5 e 59,8 fps medi in tre corse, spento 59,2
  e 57,9. Un altro programma usava il PC e i cali ci sono anche da spento: la misura va ripetuta a PC libero.
  Kirby e i nemici hanno una luce loro, vicina ai colori del gioco: si riconoscono perché il gioco li disegna dopo le ombre sotto
  di loro (`scene.who` li ricorda quando l'ombra manca). Le pareti in ombra (grotte, terra sotto il prato) sono schiarite.
  La luce può solo togliere, mai superare il colore della texture; riflettono solo metallo (al massimo 1,2 volte il colore del
  gioco) e vetro. Con `GPU_LEVEL` effetti e arrotondamento valgono solo nell'1-1; mappa, titolo e altri livelli restano come li
  disegna il gioco. `GPU_SCENE` e `GPU_ROUND` valgono ovunque, per le prove.
  Il luogo si riconosce dai file che il gioco legge (`romfs_place` in `services/fs.cpp`): `/map/Step/Level1/Stage1/` sono le
  cinque stanze dell'1-1; ogni altra `/map/`, le mappe e il titolo valgono come uscita. Per accendersi serve anche la prima
  immagine con 6 delle 8 texture del luogo (`scene_place`); poi il numero di texture in vista non conta più. Prima contava, e gli
  effetti si spegnevano dentro il livello (3 o 5 texture in vista): erano i lampi visti dal proprietario. Ora sfumano in 20
  immagini; l'arrotondamento dei modelli invece cambia in una volta. Anche un oggetto il cui shader degli effetti arriva tardi
  sfuma da solo. Il registro scrive `[fs] place:` a ogni cambio. Provato su cinque catture e con una partita simulata;
  l'ordine vero dei file (ingresso, porte, uscita) NON è ancora provato con Kirby.
  A 9x con antialiasing 8x e `GPU_LEVEL=5` la RTX 5070 Ti è al 100% nell'1-1 e il gioco scende a circa 45 fps; senza effetti,
  fuori dal livello, è a circa il 48% e 60 fps.
  Difetti noti: bordo dei paletti ondulato di 1-2 pixel, giunture del terreno appena visibili, grana leggerissima sui piedi di
  Kirby da vicino. Non verificati: gli ultimi ritocchi (personaggi e grotte) in movimento, altri livelli, robot, boss, altre
  schede, telefoni, interpolazione, livello di controllo Vulkan.
- **16:9 e 21:9, FSR, NVIDIA Image Scaling, DLSS, riscrittura del motore grafico:** non iniziati.

## File coinvolti
In `engine/runtime/`: `gpu/vulkan.cpp`, `gpu/vk_texai.*`, `gpu/vk_aicache.*`, `gpu/vk_texfilter.*`, `gpu/vk_texnet.*`,
`gpu/vk_scene*`, `gpu/vk_round*`, `frontend.cpp`, `hud.cpp`, `onescreen.cpp`, `profile.cpp`, `settings.*`. Poi `planetport/texture/`, `planetport/filmati/` e
`engine/tools/gpu_test/`. Le voci nei menu si concordano con l'area [launcher](launcher.md).

## Prossimo passo
Guardare con il proprietario la correzione dell'AI in movimento (fps e scatti non rimisurati). Poi, in ordine:

1. texture HD: farsi dare le patch, verificare i nomi con il gioco vero, aprire la pull request;
2. schermo unico: catturare lo schermo inferiore con un potere, nel robot, con un boss, in pausa, nella mappa e nei menu.
   Il piano, non provato, è riconoscere da quelle immagini il livello e ritagliare vite, cubi e stelle;
3. 3D affiancato, dopo lo schermo unico.

## Finito quando
Le definizioni sono proposte, da confermare con il proprietario.
- AI: difetti elencati spariti nelle scene di confronto, senza scatti in più, provata su almeno un'altra scheda video.
- Texture HD: un pacchetto in formato emulatore si vede nel gioco vero e si accende dal menu.
- Schermo unico: un livello, un tratto con il robot, un boss e i menu giocati senza perdere informazioni o comandi; i due
  schermi funzionano come prima.
- 3D: i due occhi si vedono affiancati con la giusta profondità.

## Decisioni già prese
- Di serie la grafica originale del 3DS. L'AI "forte" è un'opzione; niente contorni marcati da "super AI".
- `texture_graphics`: 0 originale, 3 AI. I valori 1 e 2 non si mostrano. Dove l'AI non è utilizzabile il 3 diventa 2.
- Texture HD, 3D e schermo unico vanno nella 0.2; anche 16:9 e 21:9 vanno nella 0.2.
- Schermo unico: gioco sempre a schermo intero con le informazioni sopra; lo schermo piccolo compare in sovrapposizione solo
  quando serve e poi se ne va. Nelle immagini di prova: vite in alto a sinistra, cubi e stelle in alto a destra. La
  modalità a due schermi resta.
- Accordo per il 3D: schermo superiore più informazioni disegnati da una sola funzione, chiamata una volta per occhio.
- I pacchetti di texture HD trovati in rete non si includono: autore e licenza non sono indicati e sono disegni del gioco.
- Filmati Full HD convertiti solo sul PC di chi gioca, mai distribuiti.
- Il gioco si blocca all'avvio se la grafica lo ferma più di circa un secondo: i lavori lunghi vanno su un thread a parte.
- FSR, NVIDIA Image Scaling e DLSS alla fine (per DLSS va controllata la licenza). La riscrittura completa del motore
  grafico viene appena il gioco è completabile e stabile, prima della 0.3.
