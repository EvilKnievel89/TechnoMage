"""Franzoesische, italienische und spanische Meldungen des Konverters, gesucht ueber den englischen Text.

Was fehlt, erscheint englisch; pruefe_texte.py nennt es.
"""
TEXTE = {
    # Schritte
    'Copying game files': ('Copie des fichiers du jeu', 'Copia dei file di gioco', 'Copiando los archivos del juego'),
    'Creating menu images and fonts': ('Création des images et polices', 'Creazione di immagini e caratteri',
                                       'Creando imágenes y fuentes'),
    'Translating the game code': ('Traduction du code du jeu', 'Traduzione del codice di gioco',
                                  'Traduciendo el código del juego'),
    'Building the program (takes longest)': ('Compilation du programme (le plus long)',
                                             'Compilazione del programma (la più lunga)',
                                             'Compilando el programa (lo más largo)'),
    'Assembling the game': ('Assemblage du jeu', 'Assemblaggio del gioco', 'Montando el juego'),
    'Building the Android app': ("Compilation de l'application Android", "Compilazione dell'app Android", 'Compilando la app para Android'),
    'Left out of the app for lack of space: %s.': ("Absent de l'application, faute de place\u00a0: %s.", "Escluso dall'app per mancanza di spazio: %s.",
                                                   'Fuera de la app por falta de espacio: %s.'),
    'also build an app for Android (APK in the destination folder, for your own use only)': (
        'créer aussi une application Android (APK dans le dossier de destination, pour votre usage personnel uniquement)',
        "creare anche un'app per Android (APK nella cartella di destinazione, solo per uso personale)",
        'crear también una app para Android (APK en la carpeta de destino, solo para uso personal)'),
    'build only the app for Android, without the game for the PC': (
        "créer seulement l'application Android, sans le jeu pour PC", "creare solo l'app per Android, senza il gioco per PC",
        'crear solo la app para Android, sin el juego para PC'),
    'done': ('terminé', 'fatto', 'listo'),
    # Quelle
    'installed game folder': ('jeu installé', 'gioco installato', 'juego instalado'),
    'CD image': ('image CD', 'immagine CD', 'imagen de CD'),
    'One damaged file is replaced from another image.': (
        'Un fichier endommagé est remplacé depuis une autre image.',
        "Un file danneggiato viene sostituito da un'altra immagine.",
        'Un archivo dañado se sustituye desde otra imagen.'),
    '%d damaged files are replaced from the other images.': (
        '%d fichiers endommagés sont remplacés depuis les autres images.',
        '%d file danneggiati vengono sostituiti dalle altre immagini.',
        '%d archivos dañados se sustituyen desde las otras imágenes.'),
    'Also playable in %s.': ('Jouable aussi en %s.', 'Giocabile anche in %s.', 'También se puede jugar en %s.'),
    ' and ': (' et ', ' e ', ' y '),
    'English': ('anglais', 'inglese', 'inglés'),
    'French': ('français', 'francese', 'francés'),
    'Italian': ('italien', 'italiano', 'italiano'),
    'Spanish': ('espagnol', 'spagnolo', 'español'),
    ' is missing': (' manque', ' manca', ' falta'),
    ' is damaged': (' est endommagé', ' è danneggiato', ' está dañado'),
    'TechnoMage was not found on this CD.': (
        'TechnoMage est introuvable sur ce CD.', 'TechnoMage non si trova su questo CD.',
        'No se encontró TechnoMage en este CD.'),
    'This edition of TechnoMage is not supported.\n'
    'You need version 1.04, the German full version from the SCREENFUN CD 03/2004. '
    'Retail versions only provide replacements for damaged files and further languages.': (
        "Cette édition de TechnoMage n'est pas prise en charge.\n"
        'Il faut la version 1.04, la version complète allemande du CD SCREENFUN 03/2004. '
        "Les versions du commerce ne fournissent que des fichiers de remplacement et d'autres langues.",
        'Questa edizione di TechnoMage non è supportata.\n'
        'Serve la versione 1.04, la versione completa tedesca del CD SCREENFUN 03/2004. '
        'Le versioni in commercio forniscono solo file sostitutivi e altre lingue.',
        'Esta edición de TechnoMage no es compatible.\n'
        'Se necesita la versión 1.04, la versión completa alemana del CD SCREENFUN 03/2004. '
        'Las versiones comerciales solo aportan archivos de repuesto y otros idiomas.'),
    'The installer does not know this CD.\nIt needs the cover CD of SCREENFUN 03/2004 (German TechnoMage 1.04).': (
        "L'installateur ne connaît pas ce CD.\nIl lui faut le CD du magazine SCREENFUN 03/2004 (TechnoMage 1.04 allemand).",
        'Il programma non conosce questo CD.\nServe il CD della rivista SCREENFUN 03/2004 (TechnoMage 1.04 tedesco).',
        'El instalador no conoce este CD.\nNecesita el CD de la revista SCREENFUN 03/2004 (TechnoMage 1.04 alemán).'),
    'There is neither TechnoMage nor a CD image here:\n%s': (
        "Il n'y a ici ni TechnoMage ni image CD\u00a0:\n%s", "Qui non c'è né TechnoMage né un'immagine CD:\n%s",
        'Aquí no hay ni TechnoMage ni una imagen de CD:\n%s'),
    'None of the CD images in this folder contains TechnoMage:\n%s': (
        'Aucune des images CD de ce dossier ne contient TechnoMage\u00a0:\n%s',
        'Nessuna delle immagini CD in questa cartella contiene TechnoMage:\n%s',
        'Ninguna de las imágenes de CD de esta carpeta contiene TechnoMage:\n%s'),
    'This does not exist (any more):\n%s': ("Ceci n'existe pas (ou plus)\u00a0:\n%s", 'Questo non esiste (più):\n%s',
                                            'Esto no existe (o ya no):\n%s'),
    'The source is not readable:\n%s\n%s': ("La source n'est pas lisible\u00a0:\n%s\n%s", "L'origine non è leggibile:\n%s\n%s",
                                            'El origen no se puede leer:\n%s\n%s'),
    'The image file is missing:\n%s': ("Le fichier image manque\u00a0:\n%s", "Manca il file dell'immagine:\n%s",
                                       'Falta el archivo de imagen:\n%s'),
    'This is not a readable CD image:\n%s': ("Ce n'est pas une image CD lisible\u00a0:\n%s",
                                             "Questa non è un'immagine CD leggibile:\n%s",
                                             'Esto no es una imagen de CD legible:\n%s'),
    'The CD image has no table of contents.': ("L'image CD n'a pas de table des matières.",
                                               "L'immagine CD non ha un indice.", 'La imagen de CD no tiene índice.'),
    'Image too short': ('Image trop courte', 'Immagine troppo corta', 'Imagen demasiado corta'),
    "The CD's installation archive (data1.hdr) is not readable.": (
        "L'archive d'installation du CD (data1.hdr) n'est pas lisible.",
        "L'archivio di installazione del CD (data1.hdr) non è leggibile.",
        'El archivo de instalación del CD (data1.hdr) no se puede leer.'),
    "The CD's installation archive (data1.hdr) is damaged.": (
        "L'archive d'installation du CD (data1.hdr) est endommagée.",
        "L'archivio di installazione del CD (data1.hdr) è danneggiato.",
        'El archivo de instalación del CD (data1.hdr) está dañado.'),
    'Archive too short': ('Archive trop courte', 'Archivio troppo corto', 'Archivo demasiado corto'),
    'Archive data damaged': ("Données d'archive endommagées", "Dati dell'archivio danneggiati", 'Datos del archivo dañados'),
    'Continuation is missing': ('La suite manque', 'Manca il seguito', 'Falta la continuación'),
    'wrong checksum in the archive': ("somme de contrôle erronée dans l'archive", "checksum errato nell'archivio",
                                      'suma de comprobación errónea en el archivo'),
    'One file is missing or damaged: %s\n'
    'Please provide a second source that has it intact: an installation, the CD or another image.': (
        'Un fichier manque ou est endommagé\u00a0: %s\n'
        "Veuillez indiquer une deuxième source où il est intact\u00a0: une installation, le CD ou une autre image.",
        'Un file manca o è danneggiato: %s\n'
        "Indica una seconda origine in cui sia intatto: un'installazione, il CD o un'altra immagine.",
        'Falta un archivo o está dañado: %s\n'
        'Indica un segundo origen en el que esté intacto: una instalación, el CD u otra imagen.'),
    '%d files are missing or damaged: %s\n'
    'Please provide a second source that has them intact: an installation, the CD or another image.': (
        '%d fichiers manquent ou sont endommagés\u00a0: %s\n'
        "Veuillez indiquer une deuxième source où ils sont intacts\u00a0: une installation, le CD ou une autre image.",
        '%d file mancano o sono danneggiati: %s\n'
        "Indica una seconda origine in cui siano intatti: un'installazione, il CD o un'altra immagine.",
        '%d archivos faltan o están dañados: %s\n'
        'Indica un segundo origen en el que estén intactos: una instalación, el CD u otra imagen.'),
    # Ziel
    'The destination must be a different folder from the source.': (
        'La destination doit être un autre dossier que la source.',
        "La destinazione deve essere una cartella diversa dall'origine.",
        'El destino debe ser una carpeta distinta del origen.'),
    'The destination folder already contains other files:\n%s\nPlease choose an empty folder.': (
        "Le dossier de destination contient déjà d'autres fichiers\u00a0:\n%s\nVeuillez choisir un dossier vide.",
        'La cartella di destinazione contiene già altri file:\n%s\nScegli una cartella vuota.',
        'La carpeta de destino ya contiene otros archivos:\n%s\nElige una carpeta vacía.'),
    'This folder cannot be written to:\n%s\nPlease choose another one.': (
        "Impossible d'écrire dans ce dossier\u00a0:\n%s\nVeuillez en choisir un autre.",
        'Impossibile scrivere in questa cartella:\n%s\nScegline un\'altra.',
        'No se puede escribir en esta carpeta:\n%s\nElige otra.'),
    'Not enough space: %.1f GB free, about %.1f GB needed.': (
        'Pas assez d\'espace\u00a0: %.1f Go libres, environ %.1f Go nécessaires.',
        'Spazio insufficiente: %.1f GB liberi, circa %.1f GB necessari.',
        'Espacio insuficiente: %.1f GB libres, unos %.1f GB necesarios.'),
    'Gfx\\Hi\\TM_SM.TPL is missing from the game folder.': (
        'Gfx\\Hi\\TM_SM.TPL manque dans le dossier du jeu.', 'Nella cartella del gioco manca Gfx\\Hi\\TM_SM.TPL.',
        'Falta Gfx\\Hi\\TM_SM.TPL en la carpeta del juego.'),
    'The unpacked TechnoMage.exe has a wrong checksum.': (
        'Le fichier TechnoMage.exe décompressé a une somme de contrôle erronée.',
        'Il file TechnoMage.exe decompresso ha un checksum errato.',
        'El archivo TechnoMage.exe descomprimido tiene una suma de comprobación errónea.'),
    # Eingabefenster
    'Source: %s\nTarget: %s\n': ('Source\u00a0: %s\nCible\u00a0:  %s\n', 'Origine:      %s\nDestinazione: %s\n',
                                 'Origen:  %s\nDestino: %s\n'),
    '\nDone after %.1f minutes. The Android app:\n  %s': (
        "\nTerminé après %.1f minutes. L'application Android\u00a0:\n  %s", "\nFinito dopo %.1f minuti. L'app per Android:\n  %s",
        '\nListo tras %.1f minutos. La app para Android:\n  %s'),
    '\nDone after %.1f minutes. To play, start:\n  %s': (
        '\nTerminé après %.1f minutes. Pour jouer, lancez\u00a0:\n  %s', '\nFinito dopo %.1f minuti. Per giocare avvia:\n  %s',
        '\nListo tras %.1f minutos. Para jugar, inicia:\n  %s'),
    '\nCancelled.': ('\nAnnulé.', '\nAnnullato.', '\nCancelado.'),
    '\n\nThat did not work: %s': ("\n\nCela n'a pas fonctionné\u00a0: %s", '\n\nNon ha funzionato: %s', '\n\nNo ha funcionado: %s'),
    'The source is missing: game folder, CD drive or CD image': (
        'La source manque\u00a0: dossier du jeu, lecteur de CD ou image CD',
        "Manca l'origine: cartella del gioco, unità CD o immagine CD",
        'Falta el origen: carpeta del juego, unidad de CD o imagen de CD'),
    'game folder, CD drive or CD image': ('dossier du jeu, lecteur de CD ou image CD', 'cartella del gioco, unità CD o immagine CD',
                                          'carpeta del juego, unidad de CD o imagen de CD'),
    'another source for missing or damaged files': ('autre source pour les fichiers manquants ou endommagés',
                                                    'altra origine per i file mancanti o danneggiati',
                                                    'otro origen para archivos dañados o que faltan'),
    'default: %(default)s': ('par défaut\u00a0: %(default)s', 'predefinito: %(default)s', 'por defecto: %(default)s'),
    'only check whether the source is complete': ('vérifier seulement si la source est complète',
                                                  "controlla solo se l'origine è completa",
                                                  'solo comprobar si el origen está completo'),
    'parallel tasks (default: by processor and memory)': (
        'tâches parallèles (par défaut\u00a0: selon le processeur et la mémoire)',
        'attività parallele (predefinito: secondo processore e memoria)',
        'tareas paralelas (por defecto: según el procesador y la memoria)'),
    'keep intermediate files': ('garder les fichiers intermédiaires', 'conserva i file intermedi', 'conservar los archivos intermedios'),
    'default: same as the system': ('par défaut\u00a0: comme le système', 'predefinito: come il sistema', 'por defecto: como el sistema'),
}
