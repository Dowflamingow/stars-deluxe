Translated from PLAYING.md at commit e265eca27fce1cf2b09bacfa80de3f9ff433f378

# Giocare a Pokémon Stars Deluxe

Stars Deluxe è Pokémon Ultra Sun su un unico schermo 16:9, con i menu ridisegnati in HD. È
un progetto amatoriale non ufficiale e non contiene file di gioco: ti serve una tua copia del gioco.

## Cosa ti serve

- Un telefono o una console portatile Android (Android 10 o successivo), un Mac con Apple silicon, oppure un PC
  Windows 10/11 a 64 bit (build della community di HXW: vedi sotto). Sul telefono i pulsanti su schermo
  sostituiscono il controller (vedi il passaggio 6 dell'installazione su Android); su Mac o PC usa un controller o la
  tastiera. Sviluppato e testato su AYN Thor e sui Mac serie M; altri dispositivi potrebbero funzionare, ma
  sono stati testati meno.
- La tua copia di **Pokémon Ultra Sun (USA)**, estratta dalla tua cartuccia o dal tuo acquisto digitale, e
  il suo **aggiornamento v1.2**, entrambi decriptati. Non sono inclusi e non vanno mai condivisi:
  Stars Deluxe non fornisce file di gioco e non rimanda a nessun file di gioco.
  Se durante l'installazione compare "CIA is encrypted" (il CIA è criptato), o all'avvio compare "Encrypted applications are not
  supported" (le applicazioni criptate non sono supportate), quel file è ancora criptato: decriptalo sul tuo 3DS modificato con GodMode9
  (premi A sul file, poi "Decrypt file (SD output)"; la copia finisce in `/gm9/out`), oppure estrailo
  di nuovo seguendo la guida all'estrazione su 3ds.hacks.guide. Il perché: il post di Azahar
  [game loading changes](https://azahar-emu.org/blog/game-loading-changes/).
- Il download di Stars Deluxe per il tuo dispositivo, solo dalla pagina delle release del progetto.

## Installazione su Android

1. Scarica `StarsDeluxe-<version>.apk` dalla pagina delle release. Consenti al tuo file manager o
   al browser di "install unknown apps" (Installa app sconosciute), installalo, poi puoi disattivare di nuovo quel permesso.
2. Apri Stars Deluxe: Get started (Inizia), consenti l'accesso ai file, poi **Select User Folder** (Seleziona cartella utente). Nel
   selettore vai alla radice della memoria, crea una nuova cartella chiamata `StarsDeluxe` e usala.
   (Il selettore potrebbe aprirsi dentro la cartella di un'altra app, come la cartella `3ds` di Azahar: non
   usare quella, altrimenti le due app condividerebbero salvataggi e impostazioni.) Poi **Applications** (Applicazioni): la
   cartella che contiene il file di gioco di Ultra Sun.
3. Installa l'aggiornamento v1.2: nella schermata principale dell'app, **Options (…) > Install CIA file** (Opzioni (…) > Installa file CIA), e
   scegli il tuo file dell'aggiornamento v1.2. Tieni libero circa 1 GB e aspetta il messaggio di riuscita. Finché
   l'aggiornamento non è installato del tutto, l'app resta sulla sua schermata principale invece di avviare il gioco (se
   un'installazione si è interrotta, basta installarlo di nuovo); una volta installato, Stars Deluxe avvia Ultra Sun
   da solo.
4. Nient'altro da copiare: l'app mette a posto da sola il plugin di Stars Deluxe e lo aggiorna
   quando installi una versione più recente dell'app. (Se hai sostituito il plugin con una tua build, l'app
   lascia stare la tua.)
5. Funziona? Vedrai la schermata del titolo di Stars Deluxe con il cielo notturno e la sua musica.
   Se invece parte il gioco normale, Stars Deluxe ti spiega il motivo sullo schermo (di solito manca
   l'aggiornamento v1.2: toccando il gioco nell'elenco lo avvii anche senza aggiornamento).
6. Sul telefono, i pulsanti su schermo compaiono da soli quando non è collegato nessun controller. Se
   non compaiono (alcuni telefoni segnalano un controller integrato), premi **Back** (Indietro) (o scorri indietro dal
   bordo dello schermo) mentre giochi per aprire il menu laterale, poi **Overlay Options > Show
   Controller Overlay** (Opzioni overlay > Mostra overlay del controller). Da quel momento resta attivo; lo stesso interruttore li nasconde di nuovo.

**Aggiornamento:** installa il nuovo APK sopra quello vecchio. Non disinstallare prima. I tuoi salvataggi sono nella
cartella `StarsDeluxe`; fanne un backup prima di ogni aggiornamento (vedi sotto).

## Installazione su macOS (Apple silicon)

Serve un Mac con Apple silicon (M1 o successivo) e macOS 13.4 (Ventura) o successivo; i Mac Intel
non possono eseguire questa build.

1. Decomprimi `StarsDeluxe-<version>-macOS.zip` e sposta `Stars Deluxe.app` in Applications (Applicazioni).
2. L'app non è firmata da un account sviluppatore Apple, quindi il primo avvio viene bloccato: apri
   System Settings > Privacy & Security (Impostazioni di Sistema > Privacy e sicurezza) e fai clic su "Open Anyway" (Apri comunque) sotto il messaggio su Stars Deluxe.
   Serve solo la prima volta. (Se macOS dice che l'app "is damaged" (è danneggiata), esegui
   `xattr -dr com.apple.quarantine "/Applications/Stars Deluxe.app"` in Terminal (Terminale).)
3. Installa l'aggiornamento v1.2: **File > Install Game Update...** (File > Installa aggiornamento del gioco...) e scegli il `.cia` dell'aggiornamento
   (oppure trascina il `.cia` sulla finestra). Poi aggiungi il tuo gioco e avvialo. Il plugin viene messo a
   posto automaticamente, come su Android.
4. I tuoi dati (salvataggi, impostazioni) si trovano in `~/Library/Application Support/Stars Deluxe`, separati
   da qualsiasi Azahar tu abbia.

**Aggiornamento (Mac):** chiudi Stars Deluxe, sostituisci `Stars Deluxe.app` in Applications con quella
nuova e avviala (macOS potrebbe chiedere ancora una volta "Open Anyway"). Salvataggi e impostazioni restano; il nuovo
plugin viene messo a posto al primo avvio.

Se dopo "Open Anyway" non si apre ancora, controlla il chip e la versione di macOS in Apple menu >
About This Mac (menu Apple > Informazioni su questo Mac). Se sono a posto e l'app si chiude da sola, i Crash Reports (rapporti sugli arresti anomali) dell'app Console
(la voce "azahar" più recente) e `azahar_log.txt` da `~/Library/Application Support/Stars Deluxe/log/` ci dicono il perché: allegali entrambi alla tua segnalazione.

## Installazione su Windows (build della community)

> **Build della community di HXW.** Stars Deluxe per Windows è un port della community di HXW (Waysel07 su
> GitHub), non qualcosa che avevamo in programma di fare. HXW ha creato il port e da allora ha fatto gran parte del lavoro
> su Windows: tenerlo in un'unica finestra, la correzione dello schermo intero, l'interfaccia HD visibile nella cattura
> della finestra (OBS, stream su Discord) e il supporto agli schermi ultrawide 21:9. È stato testato meno di Android
> e Mac, quindi non è perfetto: se qualcosa non va, scrivi in #bug-reports con "Windows" nel
> titolo e allega `azahar_log.txt` (vedi sotto).

Serve Windows 10 o 11 a 64 bit e una GPU con OpenGL 4.3 o Vulkan.

Stars Deluxe per Windows è un'app a sé (Azahar con la mod integrata), non una mod per un Azahar
che hai già: non mettere lo zip o i suoi file nella cartella `mods` o `load` di Azahar.

1. Decomprimi `StarsDeluxe-<version>-windows.zip` dove vuoi (per esempio `C:\Games`) e avvia
   `Stars Deluxe.exe`. Non è firmato, quindi SmartScreen potrebbe dire "Windows protected your PC" (PC protetto da Windows):
   fai clic su **More info > Run anyway** (Ulteriori informazioni > Esegui comunque). Serve solo la prima volta.
2. Installa l'aggiornamento v1.2: **File > Install Game Update...** e scegli il `.cia` dell'aggiornamento
   (oppure trascina il `.cia` sulla finestra). Poi aggiungi il tuo gioco e avvialo. Il plugin viene messo a
   posto automaticamente.
3. I tuoi dati (salvataggi, impostazioni) si trovano in `%APPDATA%\Stars Deluxe`, separati da qualsiasi Azahar tu
   abbia. Per tenere invece tutto accanto all'exe (un'installazione portatile), crea una cartella chiamata
   `user` accanto a `Stars Deluxe.exe` prima del primo avvio.

**Aggiornamento (Windows):** chiudi Stars Deluxe, decomprimi la nuova versione sopra la vecchia cartella (o in una
nuova) e avviala. Salvataggi e impostazioni restano; il nuovo plugin viene messo a posto al
primo avvio. Se si chiude da solo, allega `azahar_log.txt` da
`%APPDATA%\Stars Deluxe\log\` alla tua segnalazione.

## Entrambi i leggendari

In Stars Deluxe il Cosmog del postgame si evolve in **Lunala** (Cosmoem al livello 53), quindi un unico salvataggio di
Ultra Sun può avere sia Solgaleo sia Lunala. Strumenti per i salvataggi come PKHeX potrebbero considerare quel Lunala impossibile
in Ultra Sun, e Pokémon Bank / HOME potrebbero rifiutarlo; nel gioco funziona come qualsiasi altro Pokémon.

## Leggendari cromatici

I leggendari e le Ultracreature che affronti (Necrozma, Solgaleo, i Tapu...) e i Pokémon ricevuti in dono come
Tipo Zero possono essere cromatici in Stars Deluxe: salva davanti a uno di loro e fai soft reset per cacciarlo. Premi
**Select** per aprire il menu di Stars Deluxe, dove **Shiny odds** (probabilità di cromatici) imposta la probabilità per ogni tentativo (1 su 8192,
4096 come nel gioco originale, 2048, 1365 come con il Cromamuleto, 1024 o 512); il Cromamuleto aggiunge comunque
i suoi tentativi extra. PKHeX potrebbe considerare impossibile un leggendario della storia cromatico; nel gioco è un
Pokémon normale.

## Il tuo salvataggio

Il gioco salva dentro la cartella dell'app, in
`sdmc/Nintendo 3DS/<zeros>/<zeros>/title/00040000/001b5000/data/00000001/main`.
Tieni una copia di `main` in un posto sicuro, soprattutto prima di installare un aggiornamento.

## Porta il tuo salvataggio

Stai già giocando a Ultra Sun su un 3DS? Puoi continuare quell'avventura in Stars Deluxe se
hai un backup del **tuo** salvataggio fatto con un gestore di salvataggi come Checkpoint o JKSM. Un
backup di Ultra Sun è un singolo file chiamato `main` (445.440 byte). Stars Deluxe usa lo stesso
file: niente da convertire. Non scaricare né condividere mai i salvataggi di altre persone.

**Prima di iniziare**

- Avvia il gioco in Stars Deluxe una volta e salva, così la cartella dei salvataggi esiste.
- Fai una copia del `main` che c'è già (i tuoi progressi in Stars Deluxe). Copiarci sopra il salvataggio
  del 3DS lo sostituisce.

**Android (AYN Thor e altri)**

1. Chiudi Stars Deluxe.
2. Apri la cartella dei salvataggi: nell'app, apri il menu del gioco e scegli **Open Save Data
   Folder** (Apri cartella dei dati di salvataggio), oppure vai in
   `StarsDeluxe/sdmc/Nintendo 3DS/<long folder>/<long folder>/title/00040000/001b5000/data/00000001/`
   (i nomi delle due cartelle lunghe sono tutti zeri).
3. Copia il `main` del tuo backup in quella cartella, sostituendo quello che c'è.
4. Avvia il gioco. Continue (Continua) nella schermata del titolo carica il tuo Allenatore e la tua squadra.

**macOS**

1. Chiudi Stars Deluxe.
2. Nell'elenco dei giochi, fai clic destro su Ultra Sun e scegli **Open > Save Data Location** (Apri > Posizione dei dati di salvataggio) (oppure usa
   File > Open Stars Deluxe Folder > SDMC (File > Apri cartella di Stars Deluxe > SDMC) e vai in `Nintendo 3DS/.../title/00040000/001b5000/data/00000001/`).
3. Copia lì il `main` del tuo backup, sostituendo quello che c'è, e avvia il gioco.

**Windows**

1. Chiudi Stars Deluxe.
2. Nell'elenco dei giochi, fai clic destro su Ultra Sun e scegli **Open > Save Data Location** (oppure apri
   `%APPDATA%\Stars Deluxe\sdmc\Nintendo 3DS\` e vai in `.../title/00040000/001b5000/data/00000001/`).
3. Copia lì il `main` del tuo backup, sostituendo quello che c'è, e avvia il gioco.

**Riportarlo sul tuo 3DS.** Il salvataggio resta un normale salvataggio di Ultra Sun: il plugin di Stars Deluxe
cambia quello che vedi, mai il file di salvataggio. Copia `main` fuori dalla stessa cartella e
ripristinalo con il tuo gestore di salvataggi. Tieni il backup originale del 3DS finché non hai controllato il
gioco sulla console.

**Cosa è stato testato** (27 nov 2026, AYN Thor): un vero salvataggio di Ultra Sun da console (USA, gioco
v1.2) copiato come descritto sopra è stato caricato con il suo Allenatore, la squadra e il tempo di gioco; salvando in Stars Deluxe
e ricopiando fuori il file si è ottenuto un salvataggio valido che si è caricato di nuovo. I salvataggi si spostano anche tra
la versione Android e quella Mac. Non ancora testato: il ripristino su un vero 3DS, i salvataggi da cartucce europee
o giapponesi e i salvataggi della versione 1.0 del gioco. Usa un salvataggio di Ultra Sun: Ultra Moon è
un gioco diverso e non è supportato.

## Comandi

Tutto ciò che il gioco fa sul suo schermo inferiore (touch) si trova sui pulsanti e sullo schermo superiore.

| Dove | Pulsante | Cosa fa |
|---|---|---|
| Mondo di gioco | X | Menu (un dock a destra; il campo resta visibile) |
| Mondo di gioco | Y | Ride Pager |
| Mondo di gioco | R + Y | Salvataggio rapido (una piccola nota "Saved · time" (Salvato · ora) in alto a destra) |
| Mondo di gioco | ZR | Mappa (la mappa di Rotom del gioco, grande; puoi camminare con la mappa aperta, B la chiude) |
| Mondo di gioco | Su (Mac: anche un clic sul gioco) | Parla con Rotom quando compare "Rotom wants to talk" (Rotom vuole parlare); Sinistra / Destra scelgono le risposte |
| Lotta | Croce direzionale | Comandi su un rombo: su Fight (Lotta), destra Bag (Borsa), giù Run (Fuga), sinistra Pokémon |
| Lotta, mosse | Croce direzionale, A | Le mosse sullo stesso rombo; A usa quella evidenziata |
| Lotta, mosse | L | La descrizione della mossa |
| Lotta, mosse | R | Z-Power o megaevoluzione attivo/disattivo (il nome della mossa Z compare sopra) |
| Borsa | L / R | Tasca |
| Squadra, PC | Y | Sposta un Pokémon / i suoi dettagli |
| PC | L / R | Box precedente / successivo; tenendo premuto continua a girare (un box per ogni giro dell'animazione del gioco) |
| Pokémon Refresh | ZL tenuto + C-stick | Coccole: la mano accarezza il Pokémon |
| Pokémon Refresh | Y | Vassoio dei Poké Bean aperto / chiuso |
| Pokémon Refresh | Sinistra / Destra, A | Con il vassoio aperto: la mano su un fagiolo, A lo dà da mangiare |
| Pokémon Refresh | X, poi Sinistra / Destra, A | Cambia Pokémon (A su quello scelto) |
| Pokémon Refresh | B | Chiude il vassoio, o esce |
| Ovunque | L + R (tastiera Mac: F9) | Mostra lo schermo inferiore del gioco (ciclo: spento, piccolo, grande); nel Poké Finder, nella fotocamera del Photo Club e in Mantine Surf solo F9, perché lì L/R servono al gioco |
| Ovunque | ZL | Tocca lo schermo inferiore nel punto del cursore (il C-stick lo muove) |

Le poche schermate del gioco che non hanno ancora una versione HD mostrano da sole lo schermo inferiore in una
finestra; L + R lo fa a mano.

**Inkay → Malamar** richiede la console capovolta mentre Inkay sale di livello (Lv. 30+). Su Android
capovolgi il dispositivo; usa il vero sensore di movimento. Su computer (Mac o Windows),
tieni premuto il tasto destro del mouse sull'immagine del gioco, trascina dritto verso l'alto di circa 160 px (un quarto di giro; trascinare oltre
va bene, l'inclinazione si ferma lì) e continua a tenere premuto mentre dai a Inkay la sua Caramella rara o vinci la
lotta che lo fa salire di livello. Se non si evolve, prova lo stesso trascinando dritto verso il basso.

## Impostazioni (`usum-onescreen.ini`)

Vengono lette all'avvio del gioco. Quelle utili:

- `party_bar = menu` (predefinito, `[battle]`): la barra della squadra sotto il tuo Pokémon in lotta compare
  solo mentre scegli un comando (e si sposta anche durante gli attacchi); `always` la tiene sempre visibile,
  `off` non la mostra mai (il comando Pokémon elenca comunque la tua squadra).
- `battle_size = medium` (predefinito, `[battle]`): `small` disegna l'interfaccia di lotta (riquadri, barra
  della squadra, menu dei comandi e delle mosse, messaggi) all'80 %, ogni parte verso il proprio angolo. `minimal`
  disegna una barra sottile per ogni Pokémon al posto dei riquadri: nome, livello, PS (con i numeri dalla
  tua parte), un indicatore di stato e la stella dei cromatici; niente tipi, modifiche alle statistiche né barra della squadra. Si trova anche
  nelle Options (Opzioni) del gioco (menu X > Options), come "Battle Size" (Dimensione lotta) (Medium / Small / Minimal, cioè media / piccola / minima) sotto le
  impostazioni del gioco stesso.
- `fps60 = field` (predefinito): 60 fotogrammi al secondo mentre cammini nel mondo di gioco (lotte,
  menu, eventi e la cavalcata di un Pokémon del Ride Pager restano a 30, come li ha fatti il gioco). Fa girare la logica del gioco due volte più spesso,
  quindi richiede il clock della CPU emulata dell'app al 200% e la risoluzione a 4x o inferiore (entrambi i
  valori predefiniti dell'app; da 6x in su si scende sotto i 60 anche sul Thor, e lì OpenGL è più lento di Vulkan);
  al 100% il Thor arrivava solo a 35-39 fps. `fps60 = off` per i 30 originali del gioco.
- `edge_blur = on` (predefinito) o `off` (sperimentale): la sfocatura morbida del gioco lungo i bordi dello schermo;
  alle risoluzioni più alte dell'emulatore appare come un bordo sdoppiato. `off` la salta (novità; dicci
  se qualcosa non va).
- `fps60_player = smooth` (predefinito) o `steady`: con i 60 fps attivi, anche gli arti del tuo personaggio si muovono
  a 60; `steady` li tiene ai 30 originali del gioco (telecamera e movimento restano a 60), se
  preferisci quell'effetto.
- `instant_text`, `battle_messages`, `battle_bars`: testo e lotte più veloci.
- `glyphs`: le icone dei pulsanti (3ds, xbox, playstation, nintendo).
- `save_key`, `pc_key`, `map_key`, `panel_key`, `touch_key`: le scorciatoie qui sopra.

Elimina il file per tornare ai valori predefiniti.

## Limiti noti

- Niente gioco online (Lotta / Scambio della Festival Plaza, Quick Link, QR Scanner).
- Alcune schermate usate di rado sono ancora quelle del gioco, mostrate in una finestra: il selettore
  della forma nella ricerca del Pokédex, le isole del Poké Pelago, il Photo Album (i suoi menu nell'angolo,
  la foto in vista), Pokémon Refresh e la mappa di Rotom.
- Sui telefoni la maggior parte delle schermate HD non è ancora touch. I tocchi funzionano sui comandi di lotta,
  sulle mosse, sui bersagli, sull'elenco dei Pokémon e sulla Borsa, sul menu X, sul Ride Pager, sulle Options, sull'apprendimento delle mosse, sulla squadra (il suo elenco e le sue opzioni), sulla Borsa (tocca uno strumento, toccalo di nuovo per
  aprirlo; le due metà del nome della tasca cambiano tasca), sul riquadro dei messaggi nel mondo di gioco (come A) e
  sugli elenchi di scelta, e sulla tastiera HD per i nomi; altrove, in lotta e nel
  mondo di gioco, un tocco non fa nulla (usa i pulsanti su schermo, vedi il passaggio 6 dell'installazione su Android; con lo schermo inferiore del gioco mostrato con
  L + R, i tocchi funzionano su di esso). Il gioco si gioca
  solo in orizzontale.
- La schermata HD del PC è la vista dei Pokémon. La sua modalità strumenti e il Battle Box sono quelli del gioco:
  premi L + R per mostrare la schermata del gioco, poi X passa tra le tre (Pokémon, strumenti,
  Battle Box); di nuovo L + R quando hai finito.
- Anche il + del Ride Pager (una cavalcatura sulla croce direzionale) si imposta sulla schermata del gioco: L + R, poi tocca +.
- Aprire il Pokédex richiede circa 4 secondi; la maggior parte è l'animazione di apertura del gioco stesso.
- I nuovi menu HD sono solo in inglese. Se scegli un'altra lingua quando inizi una nuova partita, il
  testo del gioco (nomi, dialoghi, descrizioni) segue quella lingua, ma le etichette dei nostri menu restano in inglese,
  e alcune potrebbero leggersi in modo sbagliato.
- Quando un Pokémon viene mandato in campo, la telecamera può staccare mentre è ancora a metà salto (un Pokémon grande per
  un fotogramma) o dopo che uno piccolo è sceso sotto l'inquadratura ravvicinata. È la tempistica del gioco stesso.
- Le lotte sono state verificate contro Pokémon selvatici, SOS, contro Allenatori in singolo e in doppio, in una Battle Royal
  (le cui quattro piccole barre dei PS sono quelle del gioco) e nelle lotte Multi del Battle Tree
  (dove scegli i bersagli sulla schermata del gioco, mostrata nell'angolo). Con due avversari, le schede dei bersagli
  dicono quanto è efficace la mossa scelta solo in base al tipo (un'abilità come Levitazione non
  viene considerata), e dalle schede HD si possono scegliere come bersaglio solo gli avversari (la schermata del gioco,
  con L + R, può prendere di mira il tuo compagno).
- Le schermate che non hanno una versione HD mostrano la schermata del gioco in grande (la mappa del volo); Pokémon
  Refresh, il Photo Album, le mappe e la Festival Plaza la mostrano al centro.

## Segnalare bug

Segnala i bug di Stars Deluxe nella pagina GitHub Issues di questo progetto (il modulo "Bug report" (Segnalazione bug)), non ad
Azahar né al plugin USUM One Screen: i loro sviluppatori non supportano questa build modificata.
Indica il dispositivo, la versione dell'app, cosa hai fatto e cosa hai visto; uno screenshot aiuta. Aggiungi i
log: su Android, mentre il gioco è in esecuzione premi Back (o scorri dal bordo dello schermo) per aprire
il menu di gioco e scegli **Export logs** (Esporta log). Salva un unico zip, chiamato `report-<date>-<time>.zip`,
nella cartella `reports` dentro la cartella che hai scelto come cartella utente di Stars Deluxe (aprila
con l'app File del telefono; contiene i log e le impostazioni, nessun salvataggio). Se l'app si chiude prima
che tu possa raggiungere quel menu, invia direttamente i file: `log/azahar_log.txt` e
`log/azahar_log.old.txt` nella tua cartella utente di Stars Deluxe (ogni avvio sposta il log dell'ultima esecuzione in
`.old`, quindi prendili subito dopo il crash), più `sdmc/usum-onescreen.log`. Su macOS,
allega `usum-onescreen.log` e `usum-onescreen.ini` da
`~/Library/Application Support/Stars Deluxe/sdmc/` e `azahar_log.txt` dalla sua cartella `log/`.
Hai riavviato il gioco dopo il bug? `usum-onescreen.prev.log`, accanto a `usum-onescreen.log`, è il
log della sessione precedente (da beta.10).
Non allegare né linkare mai file di gioco, salvataggi del gioco di qualcun altro o chiavi.

## Non supportato, ma segnalato funzionante

- **Steam Deck / PC Linux con Waydroid** (un tester, 2 dicembre): si avvia solo con **Settings >
  Graphics > Graphics API: OpenGL ES** (Impostazioni > Grafica > API grafica: OpenGL ES) (con Vulkan si chiude all'avvio). L'app Android lì gira
  tramite traduzione ARM, quindi aspettati che sia più lenta che su un telefono o una console portatile. Pulsanti: assegnali
  in Settings > Controls (Impostazioni > Controlli) (premi ogni pulsante quando richiesto; una tastiera o i comandi del Deck,
  così come li presenta Waydroid, dovrebbero funzionare allo stesso modo).

## Prestazioni (AYN Thor, risoluzione 4x)

Il mondo di gioco gira a 60 fps (59.5-59.7 misurati nei test di regressione sul Thor); lotte
e menu girano ai 30 fps originali del gioco. La prima lotta contro un Pokémon selvatico dopo l'avvio dell'app può
scattare brevemente all'inizio (l'emulatore prepara il codice della lotta una sola volta); gli incontri successivi
partono fluidi. Oltre settanta sessioni di test da 30 minuti e una sessione di 38.8 ore
sono andate senza rallentamenti progressivi. Sui telefoni con una GPU di fascia inferiore al Thor
(Adreno sotto 730, Mali più vecchie, PowerVR) l'app parte invece a 2x senza filtro delle texture; un
valore che imposti tu resta. Se il tuo dispositivo fa fatica, abbassa prima la risoluzione a 1x o 2x nelle impostazioni dell'app
(una Switch con Android è passata così da circa 15 a 25-30 fps); `fps60 = off` in
`usum-onescreen.ini` dà i 30 fps originali del gioco ovunque.

## Grazie, beta tester

Grazie ai beta tester del Discord di Stars Deluxe: le vostre segnalazioni, clip e log sono
alla base di molte delle correzioni di ogni release.

- **HXW (Waysel07)**, per aver creato la versione Windows e ogni correzione per Windows da allora.
