#pragma once
#include <stdint.h>

// 12 fully translated languages for MW3 Native Split Screen Installer (Windows XP - Windows 11).
struct LangStrings {
    uint16_t primary_lang_id;
    const wchar_t* code;
    const wchar_t* native_name;

    // Window & Navigation
    const wchar_t* app_title;
    const wchar_t* header_title;
    const wchar_t* header_sub;
    const wchar_t* btn_back;
    const wchar_t* btn_next;
    const wchar_t* btn_install;
    const wchar_t* btn_finish;
    const wchar_t* btn_cancel;
    const wchar_t* btn_browse;
    const wchar_t* btn_admin;
    const wchar_t* btn_uninstall;

    // Page 0: Welcome & Language & Release information
    const wchar_t* lbl_language;
    const wchar_t* welcome_heading;
    const wchar_t* welcome_body;
    const wchar_t* release_title;
    const wchar_t* release_body;

    // Page 1: Folder Selection
    const wchar_t* folder_heading;
    const wchar_t* folder_desc;
    const wchar_t* lbl_folder;
    const wchar_t* browse_title;
    const wchar_t* status_detected;
    const wchar_t* status_valid;
    const wchar_t* status_partial;
    const wchar_t* status_invalid;
    const wchar_t* status_need_admin;

    // Page 2: Options
    const wchar_t* options_heading;
    const wchar_t* options_desc;
    const wchar_t* opt_replace_exe;
    const wchar_t* opt_add_assets;
    const wchar_t* opt_shortcuts_game;
    const wchar_t* opt_shortcuts_desktop;
    const wchar_t* opt_register_uninst;
    const wchar_t* options_note;

    // Page 3: Progress
    const wchar_t* prog_heading;
    const wchar_t* prog_desc;
    const wchar_t* log_start;
    const wchar_t* log_backup_ok;
    const wchar_t* log_backup_keep;
    const wchar_t* log_extract_ok;
    const wchar_t* log_verify_ok;
    const wchar_t* log_shortcuts_ok;
    const wchar_t* log_uninst_ok;
    const wchar_t* log_done;
    const wchar_t* log_error;

    // Page 4: Finish
    const wchar_t* finish_heading;
    const wchar_t* finish_body;
    const wchar_t* controls_title;
    const wchar_t* controls_body;
    const wchar_t* chk_launch_direct;
    const wchar_t* chk_launch_menu;

    // Shortcuts & Uninstall / Dialogs
    const wchar_t* sc_menu_name;
    const wchar_t* sc_direct_name;
    const wchar_t* sc_uninst_name;
    const wchar_t* msg_cancel_confirm;
    const wchar_t* msg_not_mw3_confirm;
    const wchar_t* msg_need_admin_prompt;
    const wchar_t* msg_install_failed;
    const wchar_t* msg_uninst_confirm;
    const wchar_t* msg_uninst_done;
    const wchar_t* msg_uninst_no_backup;
    const wchar_t* msg_running_game;
};

static const int LANG_COUNT = 12;

static const LangStrings g_langs[LANG_COUNT] = {
    // 0: Spanish (Español)
    {
        0x0A, L"es", L"Español",
        L"MW3 Native Split Screen — Instalador 1.1.0",
        L"MW3 Native Split Screen   1.1.0",
        L"Call of Duty® Modern Warfare® 3 (2011)    /    Local Co-op",
        L"< Atrás", L"Siguiente >", L"Instalar parche", L"Finalizar", L"Cancelar",
        L"Examinar...", L"Reiniciar como Administrador", L"Desinstalar y restaurar",

        L"Idioma del instalador:",
        L"Bienvenido al instalador de MW3 Native Split Screen",
        L"Este asistente aplica el parche sobre una copia compatible de Modern Warfare 3 (2011). Comprueba el ejecutable original y guarda una copia antes de actualizarlo.",
        L"Versión estable 1.1.0",
        L"Incluye Operaciones especiales para dos jugadores, controles de teclado y ratón, compatibilidad con Xbox y PlayStation, audio y todos los iconos HD. Se conservarán tus perfiles y ajustes. Cierra el juego antes de instalar.",


        L"Selecciona la carpeta de Modern Warfare 3",
        L"Elige la carpeta que contiene iw5sp.exe y las subcarpetas main y zone.",
        L"Carpeta de instalación de MW3:",
        L"Selecciona la carpeta principal de Call of Duty: Modern Warfare 3",
        L"Carpeta de MW3 detectada automáticamente.",
        L"✓   iw5sp.exe   +   main   +   zone",
        L"Se necesitan iw5sp.exe, main y zone.",
        L"La ruta no existe o no parece ser una carpeta de MW3.",
        L"Esta carpeta requiere permisos de Administrador para escribir archivos.",

        L"Opciones de instalación",
        L"Configura qué acciones realizará el instalador en tu copia de Modern Warfare 3:",
        L"Instalar Special Ops, mandos, audio y recursos HD con copia de seguridad",
        L"Recuperar las imágenes de inicio si hay una copia local",
        L"Crear accesos directos dentro de la carpeta del juego",
        L"Crear accesos directos en el Escritorio",
        L"Instalar desinstalador para restaurar la copia original cuando quieras",
        L"Los perfiles, las partidas y los ajustes se conservan. El instalador verifica el ejecutable y los componentes con SHA-256.",

        L"Instalando MW3 Native Split Screen...",
        L"Espera mientras se respaldan los archivos originales, se aplica el parche y se verifica su integridad SHA-256.",
        L"Iniciando instalación en la carpeta seleccionada...",
        L"[OK] Copia de seguridad creada en mw3_splitscreen_backup.",
        L"[OK] Copia de seguridad original ya existente conservada intacta.",
        L"[OK] Archivo aplicado y descomprimido correctamente.",
        L"[OK] Integridad SHA-256 verificada con éxito.",
        L"[OK] Accesos directos creados.",
        L"[OK] Desinstalador registrado correctamente.",
        L"¡Instalación completada sin errores!",
        L"[ERROR] No se pudo completar la operación.",

        L"¡Parche instalado correctamente!",
        L"Abre Operaciones especiales y elige Pantalla dividida. J2 se une con Tab, A o ✕. Confirma para elegir el modo y el mapa.",
        L"Cómo jugar sin mando",
        L"J1 usa el teclado y el ratón. J2 se une con Tab y usa el teclado numérico para moverse y las flechas para mirar.\r\n\r\nConsulta la lista de controles en mw3-pads\\Guia.txt.",
        L"Abrir Resistance directo en pantalla dividida al finalizar",
        L"Abrir Menú Principal de MW3 Split Screen al finalizar",

        L"MW3 Split Screen (Menú)",
        L"MW3 Split Screen - Resistance Directo",
        L"Desinstalar MW3 Split Screen",
        L"¿Seguro que deseas cancelar la instalación?",
        L"Se necesitan iw5sp.exe, main y zone.",
        L"Windows no permite escribir en esta carpeta sin privilegios de Administrador. ¿Deseas reiniciar el instalador como Administrador?",
        L"No se pudo completar la instalación. Cierra MW3, comprueba que el ejecutable sea compatible y revisa los permisos de la carpeta.",
        L"¿Deseas desinstalar MW3 Native Split Screen y restaurar los archivos originales de tu juego?",
        L"MW3 Native Split Screen ha sido desinstalado y los archivos originales fueron restaurados.",
        L"No se pudo restaurar el juego. Cierra MW3 y comprueba el ejecutable y su copia de seguridad.",
        L"iw5sp.exe parece estar en ejecución. Ciérralo antes de continuar."
    },

    // 1: English
    {
        0x09, L"en", L"English",
        L"MW3 Native Split Screen — Setup 1.1.0",
        L"MW3 Native Split Screen   1.1.0",
        L"Call of Duty® Modern Warfare® 3 (2011)    /    Local Co-op",
        L"< Back", L"Next >", L"Install Patch", L"Finish", L"Cancel",
        L"Browse...", L"Relaunch as Administrator", L"Uninstall & Restore",

        L"Installer language:",
        L"Welcome to MW3 Native Split Screen Setup",
        L"This wizard patches a supported copy of Modern Warfare 3 (2011). It checks the original executable and backs it up before applying the update.",
        L"Stable release 1.1.0",
        L"Play Special Ops and Survival together. Customize Player 2, adjust each controller and try the Black Tuesday preview. Close MW3 before installing. Your profiles and settings are kept.",


        L"Select Modern Warfare 3 Folder",
        L"Choose the folder containing iw5sp.exe, main and zone.",
        L"MW3 installation folder:",
        L"Select the main Call of Duty: Modern Warfare 3 folder",
        L"MW3 folder detected automatically.",
        L"✓   iw5sp.exe   +   main   +   zone",
        L"Requires iw5sp.exe, main and zone.",
        L"The selected path does not exist or does not look like an MW3 folder.",
        L"Administrator privileges are required to write to this folder.",

        L"Installation Options",
        L"Choose what the installer should apply to your copy of Modern Warfare 3:",
        L"Install local co-op, controllers, audio and HD prompts with automatic backup",
        L"Restore missing splash.bmp and logo.bmp from the local backup",
        L"Create shortcuts inside the game folder",
        L"Create shortcuts on the Desktop",
        L"Install uninstaller to restore your original files anytime",
        L"SHA-256   ·   mw3_splitscreen_backup\\iw5sp.exe\r\nXbox   ·   PlayStation   ·   SDL3   ·   Opus   ·   Prompts HD",

        L"Installing MW3 Native Split Screen...",
        L"Please wait while original files are backed up, the patch is applied, and SHA-256 integrity is verified.",
        L"Starting installation in target folder...",
        L"[OK] Backup created in mw3_splitscreen_backup.",
        L"[OK] Existing original backup preserved untouched.",
        L"[OK] File extracted and written successfully.",
        L"[OK] SHA-256 integrity verified.",
        L"[OK] Shortcuts created.",
        L"[OK] Uninstaller registered.",
        L"Installation completed successfully!",
        L"[ERROR] Operation failed.",

        L"Patch Installed Successfully!",
        L"Open Special Ops and choose Split Screen. P2 joins with Tab, A or ✕. Confirm to choose a mode and map.",
        L"Shared keyboard",
        L"P1 uses the keyboard and mouse. P2 joins with Tab, moves with the number pad and looks around with the arrow keys.\r\n\r\nSee mw3-pads\\Guia.txt for the full controls.",
        L"Launch Resistance directly in split screen on finish",
        L"Launch MW3 Split Screen Main Menu on finish",

        L"MW3 Split Screen (Menu)",
        L"MW3 Split Screen - Direct Resistance",
        L"Uninstall MW3 Split Screen",
        L"Are you sure you want to cancel installation?",
        L"Requires iw5sp.exe, main and zone.",
        L"Administrator privileges are required to modify this folder. Relaunch the installer as Administrator now?",
        L"Installation failed. Make sure the game is closed and you have write permissions.",
        L"Do you want to uninstall MW3 Native Split Screen and restore your original game files?",
        L"MW3 Native Split Screen has been uninstalled and your original files were restored.",
        L"Could not restore the game. Close MW3 and check the executable and its backup.",
        L"iw5sp.exe appears to be running. Please close it before continuing."
    },

    // 2: Portuguese (Português)
    {
        0x16, L"pt", L"Português",
        L"MW3 Native Split Screen — Instalador 1.1.0",
        L"MW3 Native Split Screen   1.1.0",
        L"Call of Duty® Modern Warfare® 3 (2011)    /    Local Co-op",
        L"< Voltar", L"Avançar >", L"Instalar patch", L"Concluir", L"Cancelar",
        L"Procurar...", L"Reiniciar como Administrador", L"Desinstalar e restaurar",

        L"Idioma do instalador:",
        L"Bem-vindo ao instalador do MW3 Native Split Screen",
        L"Este assistente aplica o patch a uma cópia compatível de Modern Warfare 3 (2011). Verifica o executável original e faz backup antes da atualização.",
        L"Versão estável 1.1.0",
        L"Inclui Operações Especiais para dois jogadores, teclado e mouse, controles Xbox e PlayStation, áudio e ícones HD. Seus perfis e ajustes serão mantidos. Feche o jogo antes de instalar.",


        L"Selecione a pasta do Modern Warfare 3",
        L"Selecione a pasta com iw5sp.exe, main e zone.",
        L"Pasta de instalação do MW3:",
        L"Selecione a pasta principal do Call of Duty: Modern Warfare 3",
        L"Pasta do MW3 detectada automaticamente.",
        L"✓   iw5sp.exe   +   main   +   zone",
        L"É preciso ter iw5sp.exe, main e zone.",
        L"O caminho selecionado não existe ou não parece ser uma pasta do MW3.",
        L"Esta pasta requer privilégios de Administrador para gravar arquivos.",

        L"Opções de instalação",
        L"Escolha o que o instalador aplicará na sua cópia de Modern Warfare 3:",
        L"MW3 Native Split Screen 1.1.0   ·   Special Ops   +   mw3-pads",
        L"Restaurar splash.bmp e logo.bmp ausentes a partir do backup local",
        L"Criar atalhos dentro da pasta do jogo",
        L"Criar atalhos na Área de Trabalho",
        L"Instalar desinstalador para restaurar os arquivos originais quando quiser",
        L"SHA-256   ·   mw3_splitscreen_backup\\iw5sp.exe\r\nXbox   ·   PlayStation   ·   SDL3   ·   Opus   ·   Prompts HD",

        L"Instalando MW3 Native Split Screen...",
        L"Aguarde enquanto o backup é criado, o patch é aplicado e a integridade SHA-256 é verificada.",
        L"Iniciando instalação na pasta selecionada...",
        L"[OK] Backup criado em mw3_splitscreen_backup.",
        L"[OK] Backup original existente mantido intacto.",
        L"[OK] Arquivo extraído e aplicado com sucesso.",
        L"[OK] Integridade SHA-256 verificada.",
        L"[OK] Atalhos criados.",
        L"[OK] Desinstalador registrado.",
        L"Instalação concluída com sucesso!",
        L"[ERRO] Falha ao concluir a operação.",

        L"Patch instalado com sucesso!",
        L"Escolha a tela dividida em Operações Especiais. J2 entra com Tab, A ou ✕. Confirme para escolher o modo e o mapa.",
        L"Controles rápidos no Sobrevivência (Resistance):",
        L"Xbox   A    /    PlayStation   ✕    /    PC   Tab\r\n\r\nmw3-pads\\Guia.txt     ·     mw3-pads\\Mandos.md\r\nmw3-pads\\pads.ini",
        L"Abrir Resistance direto em tela dividida ao concluir",
        L"Abrir Menu Principal do MW3 Split Screen ao concluir",

        L"MW3 Split Screen (Menu)",
        L"MW3 Split Screen - Resistance Direto",
        L"Desinstalar MW3 Split Screen",
        L"Tem certeza de que deseja cancelar a instalação?",
        L"É preciso ter iw5sp.exe, main e zone.",
        L"São necessários privilégios de Administrador para gravar nesta pasta. Reiniciar como Administrador agora?",
        L"Falha na instalação. Verifique se o jogo está fechado e se você tem permissão de escrita.",
        L"Deseja desinstalar o MW3 Native Split Screen e restaurar os arquivos originais do jogo?",
        L"O MW3 Native Split Screen foi desinstalado e os arquivos originais foram restaurados.",
        L"Falha ao restaurar o jogo. Feche o MW3 e confira o executável e a cópia de segurança.",
        L"iw5sp.exe parece estar em execução. Feche o jogo antes de continuar."
    },

    // 3: French (Français)
    {
        0x0C, L"fr", L"Français",
        L"MW3 Native Split Screen — Installation 1.1.0",
        L"MW3 Native Split Screen   1.1.0",
        L"Call of Duty® Modern Warfare® 3 (2011)    /    Local Co-op",
        L"< Précédent", L"Suivant >", L"Installer le patch", L"Terminer", L"Annuler",
        L"Parcourir...", L"Relancer en Administrateur", L"Désinstaller et restaurer",

        L"Langue de l'installateur :",
        L"Bienvenue dans l'installateur MW3 Native Split Screen",
        L"Cet assistant applique le correctif à une copie compatible de Modern Warfare 3 (2011). Il vérifie le fichier exécutable original et le sauvegarde avant la mise à jour.",
        L"Version stable 1.1.0",
        L"Inclut les Opérations spéciales à deux, le clavier et la souris, les manettes Xbox et PlayStation, le son et les icônes HD. Vos profils et réglages sont conservés. Fermez le jeu avant l’installation.",


        L"Sélectionner le dossier de Modern Warfare 3",
        L"Choisissez le dossier contenant iw5sp.exe, main et zone.",
        L"Dossier d'installation de MW3 :",
        L"Sélectionnez le dossier principal de Call of Duty: Modern Warfare 3",
        L"Dossier MW3 détecté automatiquement.",
        L"✓   iw5sp.exe   +   main   +   zone",
        L"iw5sp.exe, main et zone sont requis.",
        L"Le chemin sélectionné n'existe pas ou ne semble pas être un dossier MW3.",
        L"Des droits d'Administrateur sont requis pour écrire dans ce dossier.",

        L"Options d'installation",
        L"Choisissez les actions à appliquer sur votre copie de Modern Warfare 3 :",
        L"MW3 Native Split Screen 1.1.0   ·   Special Ops   +   mw3-pads",
        L"Restaurer splash.bmp et logo.bmp depuis la sauvegarde locale si nécessaire",
        L"Créer des raccourcis dans le dossier du jeu",
        L"Créer des raccourcis sur le Bureau",
        L"Installer le désinstalleur pour restaurer la copie d'origine à tout moment",
        L"SHA-256   ·   mw3_splitscreen_backup\\iw5sp.exe\r\nXbox   ·   PlayStation   ·   SDL3   ·   Opus   ·   Prompts HD",

        L"Installation de MW3 Native Split Screen...",
        L"Veuillez patienter pendant la sauvegarde, l'application du patch et la vérification SHA-256.",
        L"Démarrage de l'installation dans le dossier cible...",
        L"[OK] Sauvegarde créée dans mw3_splitscreen_backup.",
        L"[OK] Sauvegarde d'origine existante conservée.",
        L"[OK] Fichier extrait et installé avec succès.",
        L"[OK] Intégrité SHA-256 vérifiée.",
        L"[OK] Raccourcis créés.",
        L"[OK] Désinstalleur enregistré.",
        L"Installation terminée avec succès !",
        L"[ERREUR] Échec de l'opération.",

        L"Patch installé avec succès !",
        L"Choisissez l’écran partagé dans Opérations spéciales. J2 rejoint avec Tab, A ou ✕. Validez pour choisir le mode et la carte.",
        L"Commandes rapides en Survie (Resistance) :",
        L"Xbox   A    /    PlayStation   ✕    /    PC   Tab\r\n\r\nmw3-pads\\Guia.txt     ·     mw3-pads\\Mandos.md\r\nmw3-pads\\pads.ini",
        L"Lancer Resistance directement en écran scindé en quittant",
        L"Lancer le menu principal MW3 Split Screen en quittant",

        L"MW3 Split Screen (Menu)",
        L"MW3 Split Screen - Resistance Direct",
        L"Désinstaller MW3 Split Screen",
        L"Voulez-vous vraiment annuler l'installation ?",
        L"iw5sp.exe, main et zone sont requis.",
        L"Des privilèges d'Administrateur sont nécessaires pour écrire ici. Relancer en tant qu'Administrateur ?",
        L"Échec de l'installation. Vérifiez que le jeu est fermé et que vous avez les droits d'écriture.",
        L"Voulez-vous désinstaller MW3 Native Split Screen et restaurer les fichiers d'origine ?",
        L"MW3 Native Split Screen a été désinstallé et vos fichiers d'origine ont été restaurés.",
        L"Restauration impossible. Fermez MW3 et vérifiez l’exécutable et sa sauvegarde.",
        L"iw5sp.exe semble être en cours d'exécution. Fermez-le avant de continuer."
    },

    // 4: German (Deutsch)
    {
        0x07, L"de", L"Deutsch",
        L"MW3 Native Split Screen — Setup 1.1.0",
        L"MW3 Native Split Screen   1.1.0",
        L"Call of Duty® Modern Warfare® 3 (2011)    /    Local Co-op",
        L"< Zurück", L"Weiter >", L"Patch installieren", L"Fertigstellen", L"Abbrechen",
        L"Durchsuchen...", L"Als Administrator neu starten", L"Deinstallieren & Wiederherstellen",

        L"Installationssprache:",
        L"Willkommen beim MW3 Native Split Screen Setup",
        L"Dieser Assistent aktualisiert eine unterstützte Version von Modern Warfare 3 (2011). Er prüft die ursprüngliche Programmdatei und sichert sie vor der Aktualisierung.",
        L"Stabile Version 1.1.0",
        L"Enthält Spezialeinheit für zwei Spieler, Tastatur und Maus, Xbox- und PlayStation-Controller, Audio und HD-Symbole. Profile und Einstellungen bleiben erhalten. Bitte das Spiel vorher schließen.",


        L"Modern Warfare 3-Ordner auswählen",
        L"Wähle den Ordner mit iw5sp.exe, main und zone.",
        L"MW3-Installationsordner:",
        L"Hauptordner von Call of Duty: Modern Warfare 3 auswählen",
        L"MW3-Ordner automatisch erkannt.",
        L"✓   iw5sp.exe   +   main   +   zone",
        L"iw5sp.exe, main und zone sind erforderlich.",
        L"Der Pfad existiert nicht oder scheint kein MW3-Ordner zu sein.",
        L"Für Schreibzugriff auf diesen Ordner sind Administratorrechte erforderlich.",

        L"Installationsoptionen",
        L"Wählen Sie aus, was auf Ihre Kopie von Modern Warfare 3 angewendet werden soll:",
        L"MW3 Native Split Screen 1.1.0   ·   Special Ops   +   mw3-pads",
        L"Fehlende splash.bmp und logo.bmp aus der lokalen Sicherung wiederherstellen",
        L"Verknüpfungen im Spielordner erstellen",
        L"Verknüpfungen auf dem Desktop erstellen",
        L"Deinstallationsprogramm zum jederzeitigen Wiederherstellen einrichten",
        L"SHA-256   ·   mw3_splitscreen_backup\\iw5sp.exe\r\nXbox   ·   PlayStation   ·   SDL3   ·   Opus   ·   Prompts HD",

        L"MW3 Native Split Screen wird installiert...",
        L"Bitte warten Sie, während Sicherungen erstellt, der Patch angewendet und SHA-256 geprüft werden.",
        L"Installation im Zielordner wird gestartet...",
        L"[OK] Sicherung in mw3_splitscreen_backup erstellt.",
        L"[OK] Bestehende Originalsicherung unverändert beibehalten.",
        L"[OK] Datei erfolgreich entpackt und geschrieben.",
        L"[OK] SHA-256-Integrität bestätigt.",
        L"[OK] Verknüpfungen erstellt.",
        L"[OK] Deinstallationsprogramm registriert.",
        L"Installation erfolgreich abgeschlossen!",
        L"[FEHLER] Vorgang fehlgeschlagen.",

        L"Patch erfolgreich installiert!",
        L"Wähle in Spezialeinheit den geteilten Bildschirm. Spieler 2 tritt mit Tab, A oder ✕ bei. Bestätige für Modus und Karte.",
        L"Schnellsteuerung im Überlebenskampf (Resistance):",
        L"Xbox   A    /    PlayStation   ✕    /    PC   Tab\r\n\r\nmw3-pads\\Guia.txt     ·     mw3-pads\\Mandos.md\r\nmw3-pads\\pads.ini",
        L"Resistance direkt im Splitscreen starten",
        L"MW3 Split Screen Hauptmenü starten",

        L"MW3 Split Screen (Menü)",
        L"MW3 Split Screen - Resistance Direkt",
        L"MW3 Split Screen deinstallieren",
        L"Möchten Sie die Installation wirklich abbrechen?",
        L"iw5sp.exe, main und zone sind erforderlich.",
        L"Für diesen Ordner sind Administratorrechte erforderlich. Setup jetzt als Administrator neu starten?",
        L"Installation fehlgeschlagen. Stellen Sie sicher, dass das Spiel geschlossen ist und Schreibrechte bestehen.",
        L"Möchten Sie MW3 Native Split Screen deinstallieren und die Originaldateien wiederherstellen?",
        L"MW3 Native Split Screen wurde deinstalliert und die Originaldateien wurden wiederhergestellt.",
        L"Wiederherstellung fehlgeschlagen. Schließe MW3 und prüfe die Programmdatei und ihre Sicherung.",
        L"iw5sp.exe scheint noch zu laufen. Bitte schließen Sie das Spiel zuerst."
    },

    // 5: Italian (Italiano)
    {
        0x10, L"it", L"Italiano",
        L"MW3 Native Split Screen — Installazione 1.1.0",
        L"MW3 Native Split Screen   1.1.0",
        L"Call of Duty® Modern Warfare® 3 (2011)    /    Local Co-op",
        L"< Indietro", L"Avanti >", L"Installa patch", L"Fine", L"Annulla",
        L"Sfoglia...", L"Riavvia come Amministratore", L"Disinstalla e ripristina",

        L"Lingua del programma di installazione:",
        L"Benvenuto nell'installazione di MW3 Native Split Screen",
        L"Questa procedura applica la patch a una copia compatibile di Modern Warfare 3 (2011). Verifica il file eseguibile originale e ne crea una copia di sicurezza prima di aggiornarlo.",
        L"Versione stabile 1.1.0",
        L"Include Operazioni speciali per due giocatori, tastiera e mouse, controller Xbox e PlayStation, audio e icone HD. I profili e le impostazioni vengono mantenuti. Chiudi il gioco prima di installare.",


        L"Seleziona la cartella di Modern Warfare 3",
        L"Scegli la cartella con iw5sp.exe, main e zone.",
        L"Cartella di installazione di MW3:",
        L"Seleziona la cartella principale di Call of Duty: Modern Warfare 3",
        L"Cartella di MW3 rilevata automaticamente.",
        L"✓   iw5sp.exe   +   main   +   zone",
        L"Servono iw5sp.exe, main e zone.",
        L"Il percorso selezionato non esiste o non sembra una cartella di MW3.",
        L"Sono necessari i privilegi di Amministratore per scrivere in questa cartella.",

        L"Opzioni di installazione",
        L"Scegli quali operazioni eseguire sulla tua copia di Modern Warfare 3:",
        L"MW3 Native Split Screen 1.1.0   ·   Special Ops   +   mw3-pads",
        L"Ripristina splash.bmp e logo.bmp mancanti dal backup locale",
        L"Crea collegamenti nella cartella del gioco",
        L"Crea collegamenti sul Desktop",
        L"Installa il programma di disinstallazione per ripristinare i file originali",
        L"SHA-256   ·   mw3_splitscreen_backup\\iw5sp.exe\r\nXbox   ·   PlayStation   ·   SDL3   ·   Opus   ·   Prompts HD",

        L"Installazione di MW3 Native Split Screen...",
        L"Attendere mentre viene creato il backup, applicata la patch e verificato l'hash SHA-256.",
        L"Avvio dell'installazione nella cartella selezionata...",
        L"[OK] Backup creato in mw3_splitscreen_backup.",
        L"[OK] Backup originale esistente conservato intatto.",
        L"[OK] File estratto e scritto correttamente.",
        L"[OK] Integrità SHA-256 verificata.",
        L"[OK] Collegamenti creati.",
        L"[OK] Disinstallatore registrato.",
        L"Installazione completata con successo!",
        L"[ERRORE] Impossibile completare l'operazione.",

        L"Patch installata con successo!",
        L"Scegli lo schermo condiviso in Operazioni speciali. G2 si unisce con Tab, A o ✕. Conferma per scegliere modalità e mappa.",
        L"Comandi rapidi in Sopravvivenza (Resistance):",
        L"Xbox   A    /    PlayStation   ✕    /    PC   Tab\r\n\r\nmw3-pads\\Guia.txt     ·     mw3-pads\\Mandos.md\r\nmw3-pads\\pads.ini",
        L"Avvia subito Resistance in schermo condiviso al termine",
        L"Avvia il menu principale MW3 Split Screen al termine",

        L"MW3 Split Screen (Menu)",
        L"MW3 Split Screen - Resistance Diretto",
        L"Disinstalla MW3 Split Screen",
        L"Sei sicuro di voler annullare l'installazione?",
        L"Servono iw5sp.exe, main e zone.",
        L"Servono i permessi di Amministratore per scrivere in questa cartella. Riavviare come Amministratore?",
        L"Installazione non riuscita. Assicurati che il gioco sia chiuso e di avere i permessi di scrittura.",
        L"Vuoi disinstallare MW3 Native Split Screen e ripristinare i file originali del gioco?",
        L"MW3 Native Split Screen è stato disinstallato e i file originali sono stati ripristinati.",
        L"Ripristino non riuscito. Chiudi MW3 e verifica l’eseguibile e la copia di sicurezza.",
        L"iw5sp.exe sembra essere in esecuzione. Chiudilo prima di continuare."
    },

    // 6: Russian (Русский)
    {
        0x19, L"ru", L"Русский",
        L"MW3 Native Split Screen — Установка 1.1.0",
        L"MW3 Native Split Screen   1.1.0",
        L"Call of Duty® Modern Warfare® 3 (2011)    /    Local Co-op",
        L"< Назад", L"Далее >", L"Установить патч", L"Готово", L"Отмена",
        L"Обзор...", L"Перезапустить от Администратора", L"Удалить и восстановить",

        L"Язык установщика:",
        L"Добро пожаловать в установщик MW3 Native Split Screen",
        L"Мастер применит патч к совместимой копии Modern Warfare 3 (2011). Перед обновлением он проверит исходный исполняемый файл и создаст его резервную копию.",
        L"Стабильная версия 1.1.0",
        L"Включает спецоперации для двоих, поддержку клавиатуры и мыши, геймпадов Xbox и PlayStation, звук и значки HD. Профили и настройки сохраняются. Перед установкой закройте игру.",


        L"Выберите папку Modern Warfare 3",
        L"Выберите папку с iw5sp.exe и каталогами main и zone.",
        L"Папка установки MW3:",
        L"Выберите корневую папку Call of Duty: Modern Warfare 3",
        L"Папка MW3 определена автоматически.",
        L"✓   iw5sp.exe   +   main   +   zone",
        L"Нужны iw5sp.exe, main и zone.",
        L"Указанный путь не существует или не похож на папку MW3.",
        L"Для записи в эту папку требуются права Администратора.",

        L"Параметры установки",
        L"Выберите действия, которые выполнит установщик в вашей копии Modern Warfare 3:",
        L"MW3 Native Split Screen 1.1.0   ·   Special Ops   +   mw3-pads",
        L"Восстановить отсутствующие splash.bmp и logo.bmp из локальной резервной копии",
        L"Создать ярлыки в папке с игрой",
        L"Создать ярлыки на Рабочем столе",
        L"Установить деинсталлятор для быстрого восстановления оригинала",
        L"SHA-256   ·   mw3_splitscreen_backup\\iw5sp.exe\r\nXbox   ·   PlayStation   ·   SDL3   ·   Opus   ·   Prompts HD",

        L"Установка MW3 Native Split Screen...",
        L"Подождите, выполняется резервное копирование, установка патча и проверка SHA-256.",
        L"Запуск установки в выбранную папку...",
        L"[OK] Резервная копия создана в mw3_splitscreen_backup.",
        L"[OK] Существующая резервная копия оригинала сохранена.",
        L"[OK] Файл успешно распакован и записан.",
        L"[OK] Контрольная сумма SHA-256 подтверждена.",
        L"[OK] Ярлыки созданы.",
        L"[OK] Деинсталлятор зарегистрирован.",
        L"Установка успешно завершена!",
        L"[ОШИБКА] Не удалось завершить операцию.",

        L"Патч успешно установлен!",
        L"Выберите разделённый экран в спецоперациях. Второй игрок входит по Tab, A или ✕. Подтвердите выбор режима и карты.",
        L"Быстрое управление в Выживании (Resistance):",
        L"Xbox   A    /    PlayStation   ✕    /    PC   Tab\r\n\r\nmw3-pads\\Guia.txt     ·     mw3-pads\\Mandos.md\r\nmw3-pads\\pads.ini",
        L"Запустить Resistance сразу с разделённым экраном",
        L"Запустить главное меню MW3 Split Screen",

        L"MW3 Split Screen (Меню)",
        L"MW3 Split Screen - Resistance напрямую",
        L"Удалить MW3 Split Screen",
        L"Вы уверены, что хотите отменить установку?",
        L"Нужны iw5sp.exe, main и zone.",
        L"Для записи в эту папку нужны права Администратора. Перезапустить установщик от имени Администратора?",
        L"Ошибка установки. Убедитесь, что игра закрыта и у вас есть права на запись.",
        L"Удалить MW3 Native Split Screen и восстановить исходные файлы игры?",
        L"MW3 Native Split Screen удалён, исходные файлы игры восстановлены.",
        L"Не удалось восстановить игру. Закройте MW3 и проверьте исполняемый файл и его резервную копию.",
        L"Похоже, iw5sp.exe сейчас запущен. Закройте игру перед продолжением."
    },

    // 7: Polish (Polski)
    {
        0x15, L"pl", L"Polski",
        L"MW3 Native Split Screen — Instalator 1.1.0",
        L"MW3 Native Split Screen   1.1.0",
        L"Call of Duty® Modern Warfare® 3 (2011)    /    Local Co-op",
        L"< Wstecz", L"Dalej >", L"Zainstaluj łatkę", L"Zakończ", L"Anuluj",
        L"Przeglądaj...", L"Uruchom ponownie jako Administrator", L"Odinstaluj i przywróć",

        L"Język instalatora:",
        L"Witamy w instalatorze MW3 Native Split Screen",
        L"Ten kreator aktualizuje obsługiwaną wersję Modern Warfare 3 (2011). Sprawdza oryginalny plik wykonywalny i tworzy jego kopię zapasową przed aktualizacją.",
        L"Wersja stabilna 1.1.0",
        L"Zawiera Operacje specjalne dla dwóch graczy, obsługę klawiatury, myszy i padów Xbox i PlayStation, dźwięk i ikony HD. Profile i ustawienia zostaną zachowane. Zamknij grę przed instalacją.",


        L"Wybierz folder Modern Warfare 3",
        L"Wybierz folder z plikiem iw5sp.exe i folderami main oraz zone.",
        L"Folder instalacji MW3:",
        L"Wybierz główny folder Call of Duty: Modern Warfare 3",
        L"Folder MW3 wykryty automatycznie.",
        L"✓   iw5sp.exe   +   main   +   zone",
        L"Wymagane są iw5sp.exe, main oraz zone.",
        L"Wybrana ścieżka nie istnieje lub nie wygląda na folder MW3.",
        L"Do zapisu w tym folderze wymagane są uprawnienia Administratora.",

        L"Opcje instalacji",
        L"Wybierz działania, które instalator wykona w Twojej kopii Modern Warfare 3:",
        L"MW3 Native Split Screen 1.1.0   ·   Special Ops   +   mw3-pads",
        L"Przywróć brakujące pliki splash.bmp i logo.bmp z lokalnej kopii zapasowej",
        L"Utwórz skróty w folderze gry",
        L"Utwórz skróty na Pulpicie",
        L"Zainstaluj deinstalator umożliwiający przywrócenie oryginalnych plików",
        L"SHA-256   ·   mw3_splitscreen_backup\\iw5sp.exe\r\nXbox   ·   PlayStation   ·   SDL3   ·   Opus   ·   Prompts HD",

        L"Instalowanie MW3 Native Split Screen...",
        L"Poczekaj na utworzenie kopii zapasowej, wgranie łatki i weryfikację sumy SHA-256.",
        L"Rozpoczynanie instalacji w wybranym folderze...",
        L"[OK] Utworzono kopię zapasową w mw3_splitscreen_backup.",
        L"[OK] Zachowano istniejącą kopię zapasową oryginału.",
        L"[OK] Plik rozpakowany i zapisany pomyślnie.",
        L"[OK] Integralność SHA-256 zweryfikowana.",
        L"[OK] Utworzono skróty.",
        L"[OK] Zarejestrowano deinstalator.",
        L"Instalacja zakończona pomyślnie!",
        L"[BŁĄD] Operacja nie powiodła się.",

        L"Łatka została zainstalowana!",
        L"W Operacjach specjalnych wybierz podzielony ekran. Gracz 2 dołącza przez Tab, A lub ✕. Potwierdź, aby wybrać tryb i mapę.",
        L"Szybkie sterowanie w Przetrwaniu (Resistance):",
        L"Xbox   A    /    PlayStation   ✕    /    PC   Tab\r\n\r\nmw3-pads\\Guia.txt     ·     mw3-pads\\Mandos.md\r\nmw3-pads\\pads.ini",
        L"Uruchom Resistance od razu na dzielonym ekranie po zakończeniu",
        L"Uruchom menu główne MW3 Split Screen po zakończeniu",

        L"MW3 Split Screen (Menu)",
        L"MW3 Split Screen - Resistance Bezpośrednio",
        L"Odinstaluj MW3 Split Screen",
        L"Czy na pewno chcesz anulować instalację?",
        L"Wymagane są iw5sp.exe, main oraz zone.",
        L"Do zapisu w tym folderze wymagane są prawa Administratora. Uruchomić ponownie jako Administrator?",
        L"Instalacja nie powiodła się. Upewnij się, że gra jest zamknięta i masz uprawnienia zapisu.",
        L"Czy chcesz odinstalować MW3 Native Split Screen i przywrócić oryginalne pliki gry?",
        L"MW3 Native Split Screen został odinstalowany, a oryginalne pliki zostały przywrócone.",
        L"Nie udało się przywrócić gry. Zamknij MW3 i sprawdź plik wykonywalny oraz kopię zapasową.",
        L"iw5sp.exe prawdopodobnie nadal działa. Zamknij grę przed kontynuacją."
    },

    // 8: Turkish (Türkçe)
    {
        0x1F, L"tr", L"Türkçe",
        L"MW3 Native Split Screen — Kurulum 1.1.0",
        L"MW3 Native Split Screen   1.1.0",
        L"Call of Duty® Modern Warfare® 3 (2011)    /    Local Co-op",
        L"< Geri", L"İleri >", L"Yamayı Kur", L"Bitir", L"İptal",
        L"Gözat...", L"Yönetici Olarak Yeniden Başlat", L"Kaldır ve Geri Yükle",

        L"Kurulum dili:",
        L"MW3 Native Split Screen Kurulumuna Hoş Geldiniz",
        L"Bu sihirbaz Modern Warfare 3 (2011) oyununun desteklenen bir kopyasına yamayı uygular. Güncellemeden önce orijinal çalıştırılabilir dosyayı doğrular ve yedekler.",
        L"Kararlı sürüm 1.1.0",
        L"İki kişilik Özel Operasyonlar, klavye ve fare, Xbox ve PlayStation kontrolcüleri, ses ve HD simgeler dahildir. Profiller ve ayarlar korunur. Kurulumdan önce oyunu kapatın.",


        L"Modern Warfare 3 Klasörünü Seçin",
        L"iw5sp.exe, main ve zone içeren klasörü seçin.",
        L"MW3 kurulum klasörü:",
        L"Call of Duty: Modern Warfare 3 ana klasörünü seçin",
        L"MW3 klasörü otomatik olarak algılandı.",
        L"✓   iw5sp.exe   +   main   +   zone",
        L"iw5sp.exe, main ve zone gereklidir.",
        L"Seçilen yol mevcut değil veya bir MW3 klasörüne benzemiyor.",
        L"Bu klasöre yazmak için Yönetici izinleri gereklidir.",

        L"Kurulum Seçenekleri",
        L"Modern Warfare 3 kopyanıza uygulanacak işlemleri seçin:",
        L"MW3 Native Split Screen 1.1.0   ·   Special Ops   +   mw3-pads",
        L"Eksik splash.bmp ve logo.bmp dosyalarını yerel yedekten geri yükle",
        L"Oyun klasörünün içine kısayollar oluştur",
        L"Masaüstüne kısayollar oluştur",
        L"Orijinal dosyaları geri yüklemek için kaldırıcıyı kaydet",
        L"SHA-256   ·   mw3_splitscreen_backup\\iw5sp.exe\r\nXbox   ·   PlayStation   ·   SDL3   ·   Opus   ·   Prompts HD",

        L"MW3 Native Split Screen kuruluyor...",
        L"Yedekleme yapılırken, yama uygulanırken ve SHA-256 doğrulaması sürerken lütfen bekleyin.",
        L"Seçilen klasörde kurulum başlatılıyor...",
        L"[OK] mw3_splitscreen_backup içinde yedek oluşturuldu.",
        L"[OK] Mevcut orijinal yedek bozulmadan korundu.",
        L"[OK] Dosya başarıyla çıkarıldı ve yazıldı.",
        L"[OK] SHA-256 bütünlüğü doğrulandı.",
        L"[OK] Kısayollar oluşturuldu.",
        L"[OK] Kaldırıcı kaydedildi.",
        L"Kurulum hatasız tamamlandı!",
        L"[HATA] İşlem tamamlanamadı.",

        L"Yama Başarıyla Kuruldu!",
        L"Özel Operasyonlar menüsünden bölünmüş ekranı seçin. İkinci oyuncu Tab, A veya ✕ ile katılır. Mod ve harita seçmek için onaylayın.",
        L"Hayatta Kalma (Resistance) Hızlı Kontrolleri:",
        L"Xbox   A    /    PlayStation   ✕    /    PC   Tab\r\n\r\nmw3-pads\\Guia.txt     ·     mw3-pads\\Mandos.md\r\nmw3-pads\\pads.ini",
        L"Bitirirken Resistance'ı doğrudan bölünmüş ekranda başlat",
        L"Bitirirken MW3 Split Screen Ana Menüsünü başlat",

        L"MW3 Split Screen (Menü)",
        L"MW3 Split Screen - Doğrudan Resistance",
        L"MW3 Split Screen Kaldır",
        L"Kurulumu iptal etmek istediğinizden emin misiniz?",
        L"iw5sp.exe, main ve zone gereklidir.",
        L"Bu klasöre yazmak için Yönetici hakları gerekiyor. Kurulum Yönetici olarak yeniden başlatılsın mı?",
        L"Kurulum başarısız oldu. Oyunun kapalı olduğundan ve yazma izniniz bulunduğundan emin olun.",
        L"MW3 Native Split Screen'i kaldırıp orijinal oyun dosyalarınızı geri yüklemek istiyor musunuz?",
        L"MW3 Native Split Screen kaldırıldı ve orijinal dosyalarınız geri yüklendi.",
        L"Oyun geri yüklenemedi. MW3’ü kapatın ve çalıştırılabilir dosya ile yedeğini kontrol edin.",
        L"iw5sp.exe çalışıyor görünüyor. Devam etmeden önce oyunu kapatın."
    },

    // 9: Japanese (日本語)
    {
        0x11, L"ja", L"日本語",
        L"MW3 Native Split Screen — セットアップ 1.1.0",
        L"MW3 Native Split Screen   1.1.0",
        L"Call of Duty® Modern Warfare® 3 (2011)    /    Local Co-op",
        L"< 戻る", L"次へ >", L"パッチを適用", L"完了", L"キャンセル",
        L"参照...", L"管理者として再起動", L"アンインストールと復元",

        L"インストーラーの言語:",
        L"MW3 Native Split Screen セットアップへようこそ",
        L"対応するバージョンの Modern Warfare 3 (2011) にパッチを適用します。更新の前に元の実行ファイルを検証し、バックアップします。",
        L"安定版 1.1.0",
        L"2人用スペシャルオプス、キーボードとマウス、Xbox と PlayStation のコントローラー、音声、HD アイコンを含みます。プロフィールと設定は保持されます。インストール前にゲームを終了してください。",


        L"Modern Warfare 3 のフォルダを選択",
        L"iw5sp.exe と main、zone があるフォルダーを選んでください。",
        L"MW3 インストールフォルダ:",
        L"Call of Duty: Modern Warfare 3 のメインフォルダを選択してください",
        L"MW3 フォルダを自動検出しました。",
        L"✓   iw5sp.exe   +   main   +   zone",
        L"iw5sp.exe と main、zone が必要です。",
        L"指定されたパスが存在しないか、MW3 のフォルダではないようです。",
        L"このフォルダへ書き込むには管理者権限が必要です。",

        L"インストールオプション",
        L"Modern Warfare 3 に適用する項目を選択してください:",
        L"MW3 Native Split Screen 1.1.0   ·   Special Ops   +   mw3-pads",
        L"不足している splash.bmp と logo.bmp をローカルのバックアップから復元",
        L"ゲームフォルダ内にショートカットを作成する",
        L"デスクトップにショートカットを作成する",
        L"いつでも元に戻せるアンインストーラーを登録する",
        L"SHA-256   ·   mw3_splitscreen_backup\\iw5sp.exe\r\nXbox   ·   PlayStation   ·   SDL3   ·   Opus   ·   Prompts HD",

        L"MW3 Native Split Screen をインストール中...",
        L"バックアップの作成、パッチの適用、および SHA-256 整合性検証を行っています。",
        L"選択されたフォルダへのインストールを開始します...",
        L"[OK] mw3_splitscreen_backup にバックアップを作成しました。",
        L"[OK] 既存のオリジナルバックアップをそのまま保持しました。",
        L"[OK] ファイルを正常に展開・書き込みました。",
        L"[OK] SHA-256 整合性を確認しました。",
        L"[OK] ショートカットを作成しました。",
        L"[OK] アンインストーラーを登録しました。",
        L"インストールが正常に完了しました！",
        L"[エラー] 処理を完了できませんでした。",

        L"パッチのインストールが完了しました！",
        L"スペシャルオプスで画面分割を選択し、2人目は Tab、A または ✕ で参加します。決定してモードとマップを選びます。",
        L"サバイバル (Resistance) クイック操作:",
        L"Xbox   A    /    PlayStation   ✕    /    PC   Tab\r\n\r\nmw3-pads\\Guia.txt     ·     mw3-pads\\Mandos.md\r\nmw3-pads\\pads.ini",
        L"完了時に Resistance を画面分割で直接起動する",
        L"完了時に MW3 Split Screen メインメニューを起動する",

        L"MW3 Split Screen (メニュー)",
        L"MW3 Split Screen - Resistance 直接起動",
        L"MW3 Split Screen をアンインストール",
        L"インストールをキャンセルしてもよろしいですか？",
        L"iw5sp.exe と main、zone が必要です。",
        L"このフォルダに書き込むには管理者権限が必要です。管理者として再起動しますか？",
        L"インストールに失敗しました。ゲームが終了していることと書き込み権限を確認してください。",
        L"MW3 Native Split Screen をアンインストールし、元のゲームファイルを復元しますか？",
        L"アンインストールが完了し、元のゲームファイルを復元しました。",
        L"復元できませんでした。MW3 を終了し、実行ファイルとバックアップを確認してください。",
        L"iw5sp.exe が実行中のようです。終了してから続行してください。"
    },

    // 10: Korean (한국어)
    {
        0x12, L"ko", L"한국어",
        L"MW3 Native Split Screen — 설치 프로그램 1.1.0",
        L"MW3 Native Split Screen   1.1.0",
        L"Call of Duty® Modern Warfare® 3 (2011)    /    Local Co-op",
        L"< 이전", L"다음 >", L"패치 설치", L"마침", L"취소",
        L"찾아보기...", L"관리자 권한으로 다시 시작", L"제거 및 복원",

        L"설치 프로그램 언어:",
        L"MW3 Native Split Screen 설치에 오신 것을 환영합니다",
        L"지원되는 Modern Warfare 3 (2011) 버전에 패치를 적용합니다. 업데이트 전에 원본 실행 파일을 확인하고 백업합니다.",
        L"안정 버전 1.1.0",
        L"2인용 스페셜 옵스, 키보드와 마우스, Xbox 및 PlayStation 컨트롤러 지원, 오디오와 HD 아이콘이 포함됩니다. 프로필과 설정은 보존됩니다. 설치 전에 게임을 종료하세요.",


        L"Modern Warfare 3 폴더 선택",
        L"iw5sp.exe, main, zone이 있는 폴더를 선택하세요.",
        L"MW3 설치 폴더:",
        L"Call of Duty: Modern Warfare 3 기본 폴더를 선택하세요",
        L"MW3 폴더가 자동으로 감지되었습니다.",
        L"✓   iw5sp.exe   +   main   +   zone",
        L"iw5sp.exe, main, zone이 필요합니다.",
        L"선택한 경로가 존재하지 않거나 MW3 폴더가 아닌 것 같습니다.",
        L"이 폴더에 쓰려면 관리자 권한이 필요합니다.",

        L"설치 옵션",
        L"Modern Warfare 3에 적용할 작업을 선택하세요:",
        L"MW3 Native Split Screen 1.1.0   ·   Special Ops   +   mw3-pads",
        L"누락된 splash.bmp 및 logo.bmp를 로컬 백업에서 복원",
        L"게임 폴더 안에 바로 가기 만들기",
        L"바탕 화면에 바로 가기 만들기",
        L"언제든 원본을 복원할 수 있는 제거 프로그램 등록",
        L"SHA-256   ·   mw3_splitscreen_backup\\iw5sp.exe\r\nXbox   ·   PlayStation   ·   SDL3   ·   Opus   ·   Prompts HD",

        L"MW3 Native Split Screen 설치 중...",
        L"원본 백업, 패치 적용 및 SHA-256 무결성 검증이 완료될 때까지 기다려 주세요.",
        L"선택한 폴더에 설치를 시작합니다...",
        L"[OK] mw3_splitscreen_backup에 백업을 생성했습니다.",
        L"[OK] 기존 원본 백업을 그대로 유지했습니다.",
        L"[OK] 파일 압축 해제 및 쓰기 완료.",
        L"[OK] SHA-256 무결성 검증 성공.",
        L"[OK] 바로 가기를 생성했습니다.",
        L"[OK] 제거 프로그램을 등록했습니다.",
        L"설치가 오류 없이 완료되었습니다!",
        L"[오류] 작업을 완료할 수 없습니다.",

        L"패치가 성공적으로 설치되었습니다!",
        L"스페셜 옵스에서 분할 화면을 선택하세요. 2P는 Tab, A 또는 ✕로 참가합니다. 확인 후 모드와 맵을 선택하세요.",
        L"서바이벌 (Resistance) 빠른 조작법:",
        L"Xbox   A    /    PlayStation   ✕    /    PC   Tab\r\n\r\nmw3-pads\\Guia.txt     ·     mw3-pads\\Mandos.md\r\nmw3-pads\\pads.ini",
        L"마침 후 Resistance 화면 분할로 바로 실행",
        L"마침 후 MW3 Split Screen 메인 메뉴 실행",

        L"MW3 Split Screen (메뉴)",
        L"MW3 Split Screen - Resistance 바로 실행",
        L"MW3 Split Screen 제거",
        L"설치를 취소하시겠습니까?",
        L"iw5sp.exe, main, zone이 필요합니다.",
        L"이 폴더에 쓰려면 관리자 권한이 필요합니다. 관리자 권한으로 다시 시작할까요?",
        L"설치에 실패했습니다. 게임이 종료되어 있는지와 쓰기 권한을 확인하세요.",
        L"MW3 Native Split Screen을 제거하고 원본 게임 파일을 복원하시겠습니까?",
        L"MW3 Native Split Screen이 제거되었으며 원본 파일이 복원되었습니다.",
        L"복원할 수 없습니다. MW3를 종료하고 실행 파일과 백업을 확인하세요.",
        L"iw5sp.exe가 실행 중인 것 같습니다. 게임을 종료한 뒤 다시 시도하세요."
    },

    // 11: Simplified Chinese (中文 (简体))
    {
        0x04, L"zh", L"中文 (简体)",
        L"MW3 Native Split Screen — 安装程序 1.1.0",
        L"MW3 Native Split Screen   1.1.0",
        L"Call of Duty® Modern Warfare® 3 (2011)    /    Local Co-op",
        L"< 上一步", L"下一步 >", L"安装补丁", L"完成", L"取消",
        L"浏览...", L"以管理员身份重启", L"卸载并还原",

        L"安装程序语言：",
        L"欢迎使用 MW3 Native Split Screen 安装程序",
        L"此向导为受支持的《使命召唤：现代战争 3》(2011) 安装补丁。更新前会验证原始可执行文件并创建备份。",
        L"稳定版 1.1.0",
        L"包含双人特别行动、键鼠支持、Xbox 和 PlayStation 手柄支持、音频和高清图标。保留个人档案和设置。请在安装前关闭游戏。",


        L"选择《现代战争3》游戏目录",
        L"请选择包含 iw5sp.exe、main 和 zone 的文件夹。",
        L"MW3 游戏目录：",
        L"请选择 Call of Duty: Modern Warfare 3 主目录",
        L"已自动检测到 MW3 游戏目录。",
        L"✓   iw5sp.exe   +   main   +   zone",
        L"需要 iw5sp.exe、main 和 zone。",
        L"所选路径不存在或似乎不是 MW3 游戏目录。",
        L"写入此目录需要管理员权限。",

        L"安装选项",
        L"选择要在你的《现代战争3》目录中执行的操作：",
        L"MW3 Native Split Screen 1.1.0   ·   Special Ops   +   mw3-pads",
        L"从本地备份还原缺失的 splash.bmp 和 logo.bmp",
        L"在游戏目录中创建快捷方式",
        L"在桌面创建快捷方式",
        L"安装卸载程序以便随时还原原始游戏文件",
        L"SHA-256   ·   mw3_splitscreen_backup\\iw5sp.exe\r\nXbox   ·   PlayStation   ·   SDL3   ·   Opus   ·   Prompts HD",

        L"正在安装 MW3 Native Split Screen...",
        L"请稍候，正在备份原始文件、应用补丁并校验 SHA-256 完整性。",
        L"正在所选目录开始安装...",
        L"[OK] 已在 mw3_splitscreen_backup 创建原始备份。",
        L"[OK] 已保留现有的原始备份文件。",
        L"[OK] 文件解压并写入成功。",
        L"[OK] SHA-256 完整性校验通过。",
        L"[OK] 快捷方式创建完成。",
        L"[OK] 卸载程序注册完成。",
        L"安装已成功完成！",
        L"[错误] 操作未能完成。",

        L"补丁安装成功！",
        L"在特别行动中选择分屏。玩家 2 按 Tab、A 或 ✕ 加入，确认后选择模式和地图。",
        L"生存模式 (Resistance) 快捷操作：",
        L"Xbox   A    /    PlayStation   ✕    /    PC   Tab\r\n\r\nmw3-pads\\Guia.txt     ·     mw3-pads\\Mandos.md\r\nmw3-pads\\pads.ini",
        L"完成后直接以分屏模式启动 Resistance",
        L"完成后启动 MW3 Split Screen 主菜单",

        L"MW3 Split Screen (主菜单)",
        L"MW3 Split Screen - 直接进入 Resistance",
        L"卸载 MW3 Split Screen",
        L"确定要取消安装吗？",
        L"需要 iw5sp.exe、main 和 zone。",
        L"写入此目录需要管理员权限。是否立即以管理员身份重新启动安装程序？",
        L"安装失败。请确认游戏已关闭且你拥有写入权限。",
        L"确定要卸载 MW3 Native Split Screen 并还原原始游戏文件吗？",
        L"MW3 Native Split Screen 已卸载，原始游戏文件已还原。",
        L"无法还原游戏。请关闭 MW3 并检查可执行文件和备份。",
        L"检测到 iw5sp.exe 正在运行，请先关闭游戏再继续。"
    }
};

inline int detect_default_lang(uint16_t lang_id) {
    uint16_t primary = lang_id & 0x3FFu;
    for (int i = 0; i < LANG_COUNT; ++i) {
        if (g_langs[i].primary_lang_id == primary) return i;
    }
    return 0; // Default to Spanish if unmatched
}
