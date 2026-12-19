// UTF-8. Language codes persist in the setup INI.
typedef struct {
    const wchar_t *code,*name,*language,*files,*browse,*keep,*log,*copy,*copied,
        *start,*play,*open,*ready,*running,*done,*failed,*bad_nativ,*bad_game,*quit_q,*longpath,*idle,
        *label[NF],*need[NF],*steps[7];
} Text;
static const Text languages[] = {
    {
        L"pt", L"Português (Brasil)", L"Idioma", L"Arquivos e pastas", L"Procurar", L"Manter arquivos para recompilar mais rápido", L"Registro", L"Copiar", L"Copiado", L"Instalar", L"Jogar", L"Abrir pasta", L"Pronto para instalar", L"Instalando…", L"Instalação concluída", L"Falha na instalação. Confira o registro.", L"Pasta do Project Nativ inválida. Falta python\\python.exe.", L"A pasta do jogo precisa conter eboot.bin e sce_sys.", L"Interromper a instalação e fechar?", L"Caminho muito longo.", L"Aguardando o início da instalação.",
        {L"Project Nativ", L"Pasta do jogo", L"Licença  (work.bin / .rif)", L"Firmware  (.PUP)", L"Pasta de instalação"},
        {L"Selecione — Project Nativ", L"Selecione — Pasta do jogo", L"Selecione — Licença  (work.bin / .rif)", L"Selecione — Firmware  (.PUP)", L"Selecione — Pasta de instalação"},
        {L"Verificando arquivos", L"Preparando ferramentas", L"Preparando firmware", L"Recompilando o jogo", L"Preparando a taxa de quadros", L"Gerando o executável", L"Organizando os arquivos"}
    },
    {
        L"en", L"English", L"Language", L"Files and folders", L"Browse", L"Keep build files for faster rebuilds", L"Build log", L"Copy", L"Copied", L"Install", L"Play", L"Open folder", L"Ready to install", L"Installing…", L"Installation complete", L"Installation failed. Check the log.", L"Invalid Project Nativ folder. Missing python\\python.exe.", L"The game folder must contain eboot.bin and sce_sys.", L"Stop installation and close?", L"Path too long.", L"Waiting for installation to start.",
        {L"Project Nativ", L"Game folder", L"License  (work.bin / .rif)", L"Firmware  (.PUP)", L"Install folder"},
        {L"Select — Project Nativ", L"Select — Game folder", L"Select — License  (work.bin / .rif)", L"Select — Firmware  (.PUP)", L"Select — Install folder"},
        {L"Checking files", L"Preparing tools", L"Preparing firmware", L"Recompiling the game", L"Preparing frame rate", L"Building the executable", L"Installing files"}
    },
    {
        L"es", L"Español", L"Idioma", L"Archivos y carpetas", L"Buscar", L"Conservar archivos para recompilar más rápido", L"Registro", L"Copiar", L"Copiado", L"Instalar", L"Jugar", L"Abrir carpeta", L"Listo para instalar", L"Instalando…", L"Instalación completada", L"Error de instalación. Revisa el registro.", L"Carpeta de Project Nativ no válida. Falta python\\python.exe.", L"La carpeta del juego debe contener eboot.bin y sce_sys.", L"¿Detener la instalación y cerrar?", L"Ruta demasiado larga.", L"Esperando el inicio de la instalación.",
        {L"Project Nativ", L"Carpeta del juego", L"Licencia  (work.bin / .rif)", L"Firmware  (.PUP)", L"Carpeta de instalación"},
        {L"Seleccionar — Project Nativ", L"Seleccionar — Carpeta del juego", L"Seleccionar — Licencia  (work.bin / .rif)", L"Seleccionar — Firmware  (.PUP)", L"Seleccionar — Carpeta de instalación"},
        {L"Comprobando archivos", L"Preparando herramientas", L"Preparando firmware", L"Recompilando el juego", L"Configurando los FPS", L"Generando el ejecutable", L"Instalando archivos"}
    },
    {
        L"fr", L"Français", L"Langue", L"Fichiers et dossiers", L"Parcourir", L"Garder les fichiers pour accélérer la recompilation", L"Journal", L"Copier", L"Copié", L"Installer", L"Jouer", L"Ouvrir le dossier", L"Prêt pour l’installation", L"Installation…", L"Installation terminée", L"Échec de l’installation. Consultez le journal.", L"Dossier Project Nativ incorrect. Il manque python\\python.exe.", L"Le dossier du jeu doit contenir eboot.bin et sce_sys.", L"Arrêter l’installation et fermer la fenêtre ?", L"Chemin trop long.", L"En attente du début de l’installation.",
        {L"Project Nativ", L"Dossier du jeu", L"Licence  (work.bin / .rif)", L"Micrologiciel  (.PUP)", L"Dossier d’installation"},
        {L"Sélectionner — Project Nativ", L"Sélectionner — Dossier du jeu", L"Sélectionner — Licence  (work.bin / .rif)", L"Sélectionner — Micrologiciel  (.PUP)", L"Sélectionner — Dossier d’installation"},
        {L"Vérification des fichiers", L"Préparation des outils", L"Préparation du micrologiciel", L"Recompilation du jeu", L"Réglage de la fréquence d’images", L"Création de l’exécutable", L"Installation des fichiers"}
    },
    {
        L"de", L"Deutsch", L"Sprache", L"Dateien und Ordner", L"Suchen", L"Build-Dateien für schnellere Neukompilierung behalten", L"Protokoll", L"Kopieren", L"Kopiert", L"Installieren", L"Spielen", L"Ordner öffnen", L"Bereit zur Installation", L"Installation läuft…", L"Installation abgeschlossen", L"Installation fehlgeschlagen. Protokoll prüfen.", L"Ungültiger Project Nativ-Ordner. python\\python.exe fehlt.", L"Der Spielordner muss eboot.bin und sce_sys enthalten.", L"Installation abbrechen und Fenster schließen?", L"Pfad zu lang.", L"Warten auf den Start der Installation.",
        {L"Project Nativ", L"Spielordner", L"Lizenz  (work.bin / .rif)", L"Firmware  (.PUP)", L"Installationsordner"},
        {L"Auswählen — Project Nativ", L"Auswählen — Spielordner", L"Auswählen — Lizenz  (work.bin / .rif)", L"Auswählen — Firmware  (.PUP)", L"Auswählen — Installationsordner"},
        {L"Dateien werden geprüft", L"Werkzeuge werden vorbereitet", L"Firmware wird vorbereitet", L"Spiel wird neu kompiliert", L"Bildrate wird eingestellt", L"Programm wird erstellt", L"Dateien werden installiert"}
    },
    {
        L"it", L"Italiano", L"Lingua", L"File e cartelle", L"Sfoglia", L"Conserva i file per velocizzare la ricompilazione", L"Registro", L"Copia", L"Copiato", L"Installa", L"Gioca", L"Apri cartella", L"Pronto per l’installazione", L"Installazione…", L"Installazione completata", L"Installazione non riuscita. Controlla il registro.", L"Cartella di Project Nativ non valida. Manca python\\python.exe.", L"La cartella del gioco deve contenere eboot.bin e sce_sys.", L"Interrompere l’installazione e chiudere?", L"Percorso troppo lungo.", L"In attesa dell’inizio dell’installazione.",
        {L"Project Nativ", L"Cartella del gioco", L"Licenza  (work.bin / .rif)", L"Firmware  (.PUP)", L"Cartella di installazione"},
        {L"Seleziona — Project Nativ", L"Seleziona — Cartella del gioco", L"Seleziona — Licenza  (work.bin / .rif)", L"Seleziona — Firmware  (.PUP)", L"Seleziona — Cartella di installazione"},
        {L"Verifica dei file", L"Preparazione degli strumenti", L"Preparazione del firmware", L"Ricompilazione del gioco", L"Configurazione degli FPS", L"Creazione dell’eseguibile", L"Installazione dei file"}
    },
    {
        L"ja", L"日本語", L"言語", L"ファイルとフォルダー", L"参照", L"再ビルドを高速化するためにビルドファイルを残す", L"ビルドログ", L"コピー", L"コピー済み", L"インストール", L"プレイ", L"フォルダーを開く", L"インストールの準備ができました", L"インストール中…", L"インストール完了", L"インストール失敗。ログを確認してください。", L"Project Nativ のフォルダーに python\\python.exe がありません。", L"ゲームフォルダーには eboot.bin と sce_sys が必要です。", L"インストールを中止して閉じますか？", L"パスが長すぎます。", L"インストールの開始を待っています。",
        {L"Project Nativ", L"ゲームフォルダー", L"ライセンス  (work.bin / .rif)", L"ファームウェア  (.PUP)", L"インストール先"},
        {L"選択 — Project Nativ", L"選択 — ゲームフォルダー", L"選択 — ライセンス  (work.bin / .rif)", L"選択 — ファームウェア  (.PUP)", L"選択 — インストール先"},
        {L"ファイルを確認中", L"ツールを準備中", L"ファームウェアを準備中", L"ゲームを再コンパイル中", L"フレームレートを設定中", L"実行ファイルを作成中", L"ファイルをインストール中"}
    }
};
#define LANGS ((int)(sizeof languages/sizeof languages[0]))
static const Text *T = languages;
