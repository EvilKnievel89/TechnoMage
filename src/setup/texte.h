/* Franzoesische, italienische und spanische Texte des Installers, gesucht ueber
 * den englischen Text (sprache.h). Was fehlt, erscheint englisch; das prueft
 * konverter/pruefe_texte.py. Die Datei ist UTF-8. */
#pragma once
struct Uebersetzung { const wchar_t* en; const wchar_t* t[3]; };        /* fr, it, es */
static const Uebersetzung k_texte[] = {
    // Schritte
    { L"Copying game files", { L"Copie des fichiers du jeu", L"Copia dei file di gioco", L"Copiando los archivos del juego" } },
    { L"Creating menu images and fonts", { L"Création des images et polices", L"Creazione di immagini e caratteri", L"Creando imágenes y fuentes" } },
    { L"Translating the game code", { L"Traduction du code du jeu", L"Traduzione del codice di gioco", L"Traduciendo el código del juego" } },
    { L"Building the program", { L"Compilation du programme", L"Compilazione del programma", L"Compilando el programa" } },
    { L"Assembling the game", { L"Assemblage du jeu", L"Assemblaggio del gioco", L"Montando el juego" } },
    { L"Building the Android app", { L"Compilation de l'application Android", L"Compilazione dell'app Android", L"Compilando la app para Android" } },
    // Auswahl
    { L"Installation", { L"Installation", L"Installazione", L"Instalación" } },
    { L"Source", { L"Source", L"Origine", L"Origen" } },
    { L"Folder or CD …", { L"Dossier ou CD …", L"Cartella o CD …", L"Carpeta o CD …" } },
    { L"CD image …", { L"Image CD …", L"Immagine CD …", L"Imagen de CD …" } },
    { L"CD, CD image or installed game", { L"CD, image CD ou jeu installé", L"CD, immagine CD o gioco installato", L"CD, imagen de CD o juego instalado" } },
    { L"You need the German full version 1.04 from the cover CD of SCREENFUN 03/2004. "
      L"If you have several CD images, choose their folder: the others replace damaged files and add languages. "
      L"You can also drag everything onto this window.",
      { L"Il faut la version complète allemande 1.04 du CD du magazine SCREENFUN 03/2004. "
        L"Si vous avez plusieurs images CD, choisissez leur dossier\u00a0: les autres remplacent les fichiers endommagés et ajoutent des langues. "
        L"Vous pouvez aussi tout glisser sur cette fenêtre.",
        L"Serve la versione completa tedesca 1.04 dal CD della rivista SCREENFUN 03/2004. "
        L"Se hai più immagini CD, scegli la loro cartella: le altre sostituiscono i file danneggiati e aggiungono lingue. "
        L"Puoi anche trascinare tutto su questa finestra.",
        L"Se necesita la versión completa alemana 1.04 del CD de la revista SCREENFUN 03/2004. "
        L"Si tienes varias imágenes de CD, elige su carpeta: las demás sustituyen archivos dañados y añaden idiomas. "
        L"También puedes arrastrarlo todo a esta ventana." } },
    { L"Checking the source …", { L"Vérification de la source …", L"Controllo dell'origine …", L"Comprobando el origen …" } },
    { L"One moment, the installer is getting ready …", { L"Un instant, l'installateur se prépare …", L"Un momento, il programma si prepara …", L"Un momento, el instalador se prepara …" } },
    { L"TechnoMage 1.04 found (", { L"TechnoMage 1.04 trouvé (", L"TechnoMage 1.04 trovato (", L"TechnoMage 1.04 encontrado (" } },
    { L" Complete together with the second source.", { L" Complet avec la deuxième source.", L" Completo con la seconda origine.", L" Completo con el segundo origen." } },
    { L"Second source", { L"Deuxième source", L"Altra origine", L"Segundo origen" } },
    { L"One sound file is missing or damaged. ", { L"Un fichier audio manque ou est endommagé. ", L"Un file audio manca o è danneggiato. ", L"Falta un archivo de sonido o está dañado. " } },
    { L"%s sound files are missing or damaged. ", { L"%s fichiers audio manquent ou sont endommagés. ", L"%s file audio mancano o sono danneggiati. ", L"%s archivos de sonido faltan o están dañados. " } },
    { L"One file is missing or damaged. ", { L"Un fichier manque ou est endommagé. ", L"Un file manca o è danneggiato. ", L"Falta un archivo o está dañado. " } },
    { L"%s files are missing or damaged. ", { L"%s fichiers manquent ou sont endommagés. ", L"%s file mancano o sono danneggiati. ", L"%s archivos faltan o están dañados. " } },
    { L"It can be taken from a second source, such as an installation or the CD.",
      { L"Une deuxième source peut le fournir, par exemple une installation ou le CD.", L"Si può prendere da una seconda origine, per esempio un'installazione o il CD.", L"Se puede tomar de un segundo origen, por ejemplo una instalación o el CD." } },
    { L"They can be taken from a second source, such as an installation or the CD.",
      { L"Une deuxième source peut les fournir, par exemple une installation ou le CD.", L"Si possono prendere da una seconda origine, per esempio un'installazione o il CD.", L"Se pueden tomar de un segundo origen, por ejemplo una instalación o el CD." } },
    { L"The second source has no intact copy either.", { L"La deuxième source n'en contient pas non plus de copie intacte.", L"Neanche la seconda origine ne contiene una copia intatta.", L"El segundo origen tampoco contiene una copia intacta." } },
    { L"Destination", { L"Destination", L"Destinazione", L"Destino" } },
    { L"Change …", { L"Modifier …", L"Cambia …", L"Cambiar …" } },
    { L"Needs ", { L"Espace requis\u00a0: ", L"Spazio richiesto: ", L"Espacio necesario: " } },
    { L", available: ", { L", disponible\u00a0: ", L", disponibile: ", L", disponible: " } },
    { L"Shortcut on the desktop", { L"Raccourci sur le bureau", L"Collegamento sul desktop", L"Acceso directo en el escritorio" } },
    { L"Entry in the Start menu", { L"Entrée dans le menu Démarrer", L"Voce nel menu Start", L"Entrada en el menú Inicio" } },
    { L"Also build an app for Android phones (APK)",
      { L"Créer aussi une application Android (APK)", L"Crea anche un'app per Android (APK)", L"Crear también una app para Android (APK)" } },
    { L"Quit", { L"Quitter", L"Esci", L"Salir" } },
    { L"Install", { L"Installer", L"Installa", L"Instalar" } },
    { L"Games\\TechnoMage", { L"Jeux\\TechnoMage", L"Giochi\\TechnoMage", L"Juegos\\TechnoMage" } },
    // Fortschritt
    { L"Installing", { L"Installation en cours", L"Installazione in corso", L"Instalando" } },
    { L"%d%%", { L"%d\u00a0%%", L"%d%%", L"%d\u00a0%%" } },
    { L"This takes a few minutes.", { L"Cela prend quelques minutes.", L"Ci vogliono alcuni minuti.", L"Esto tarda unos minutos." } },
    { L"Almost done", { L"Bientôt terminé", L"Quasi finito", L"Casi listo" } },
    { L"About one minute left", { L"Encore une minute environ", L"Ancora circa un minuto", L"Queda un minuto aproximadamente" } },
    { L"About ", { L"Encore environ ", L"Ancora circa ", L"Quedan unos " } },
    { L" minutes left", { L" minutes", L" minuti", L" minutos" } },
    { L"The game's code is being translated for current Windows on your computer. You can keep working in the meantime.",
      { L"Le code du jeu est traduit pour le Windows actuel sur votre ordinateur. Vous pouvez continuer à travailler pendant ce temps.",
        L"Il codice del gioco viene tradotto per il Windows attuale sul tuo computer. Nel frattempo puoi continuare a lavorare.",
        L"El código del juego se traduce en tu ordenador para el Windows actual. Mientras tanto puedes seguir trabajando." } },
    { L"Really cancel?", { L"Vraiment annuler\u00a0?", L"Annullare davvero?", L"¿Cancelar de verdad?" } },
    { L"No", { L"Non", L"No", L"No" } },
    { L"Yes", { L"Oui", L"Sì", L"Sí" } },
    { L"Cancel", { L"Annuler", L"Annulla", L"Cancelar" } },
    // Fertig
    { L"Play", { L"Jouer", L"Gioca", L"Jugar" } },
    { L"Open folder", { L"Ouvrir le dossier", L"Apri cartella", L"Abrir carpeta" } },
    { L"TechnoMage is installed", { L"TechnoMage est installé", L"TechnoMage è installato", L"TechnoMage está instalado" } },
    { L"TechnoMage – Return of Eternity", { L"TechnoMage – En quête de l'éternité", L"TechnoMage – Ritorno dell'eternità", L"TechnoMage – El retorno de la Eternidad" } },
    { L"TechnoMage-Android.apk is in the game folder: copy it to your phone and tap it there. You need a controller to play. The app contains the whole game and is for you only, please do not share it.",
      { L"TechnoMage-Android.apk se trouve dans le dossier du jeu\u00a0: copiez-le sur le téléphone et touchez-le. Une manette est nécessaire. L'application contient tout le jeu, elle est pour vous seul, ne la partagez pas.",
        L"TechnoMage-Android.apk si trova nella cartella del gioco: copialo sul telefono e toccalo lì. Per giocare serve un controller. L'app contiene tutto il gioco ed è solo per te, non condividerla.",
        L"TechnoMage-Android.apk está en la carpeta del juego: cópialo al teléfono y tócalo allí. Para jugar necesitas un mando. La app contiene todo el juego y es solo para ti, no la compartas." } },
    { L"The game is ready, only the Android app could not be built: ",
      { L"Le jeu est prêt, seule l'application Android n'a pas pu être créée\u00a0: ", L"Il gioco è pronto, solo l'app Android non è stata creata: ", L"El juego está listo, solo no se pudo crear la app para Android: " } },
    // Fehler
    { L"That did not work", { L"Cela n'a pas fonctionné", L"Non ha funzionato", L"No ha funcionado" } },
    { L"Back", { L"Retour", L"Indietro", L"Volver" } },
    { L"The installer is incomplete or damaged. Please download it again.",
      { L"L'installateur est incomplet ou endommagé. Veuillez le télécharger à nouveau.", L"Il programma di installazione è incompleto o danneggiato. Scaricalo di nuovo.", L"El instalador está incompleto o dañado. Descárgalo de nuevo." } },
    { L"The installer is incomplete. Please download it again.",
      { L"L'installateur est incomplet. Veuillez le télécharger à nouveau.", L"Il programma di installazione è incompleto. Scaricalo di nuovo.", L"El instalador está incompleto. Descárgalo de nuevo." } },
    { L"There is not enough space on the drive for temporary files (500 MB are needed).",
      { L"Il n'y a pas assez d'espace sur le disque des fichiers temporaires (500 Mo sont nécessaires).", L"Non c'è abbastanza spazio sull'unità per i file temporanei (servono 500 MB).", L"No hay suficiente espacio en la unidad de archivos temporales (se necesitan 500 MB)." } },
    { L"The installer's files could not be written to the folder for temporary files.",
      { L"Les fichiers de l'installateur n'ont pas pu être écrits dans le dossier temporaire.", L"Non è stato possibile scrivere i file del programma nella cartella temporanea.", L"No se pudieron escribir los archivos del instalador en la carpeta temporal." } },
    { L"The converter could not be started. A virus scanner may be blocking it.",
      { L"Le convertisseur n'a pas pu démarrer. Un antivirus le bloque peut-être.", L"Non è stato possibile avviare il convertitore. Forse lo blocca un antivirus.", L"No se pudo iniciar el conversor. Puede que un antivirus lo bloquee." } },
    { L"The converter ended unexpectedly.", { L"Le convertisseur s'est arrêté de façon inattendue.", L"Il convertitore è terminato in modo imprevisto.", L"El conversor terminó de forma inesperada." } },
    { L"The display could not be started.", { L"L'affichage n'a pas pu démarrer.", L"Non è stato possibile avviare la visualizzazione.", L"No se pudo iniciar la pantalla." } },
    // Dialoge
    { L"CD images", { L"Images CD", L"Immagini CD", L"Imágenes de CD" } },
    { L"All files", { L"Tous les fichiers", L"Tutti i file", L"Todos los archivos" } },
    { L"Choose a CD image of TechnoMage", { L"Choisir une image CD de TechnoMage", L"Scegli un'immagine CD di TechnoMage", L"Elegir una imagen de CD de TechnoMage" } },
    { L"Choose the installation folder or CD drive", { L"Choisir le dossier d'installation ou le lecteur de CD", L"Scegli la cartella dell'installazione o l'unità CD", L"Elegir la carpeta de instalación o la unidad de CD" } },
    { L"Where should TechnoMage go?", { L"Où installer TechnoMage\u00a0?", L"Dove installare TechnoMage?", L"¿Dónde instalar TechnoMage?" } },
    { L"TechnoMage Installer", { L"Installateur TechnoMage", L"Installazione di TechnoMage", L"Instalador de TechnoMage" } },
};
