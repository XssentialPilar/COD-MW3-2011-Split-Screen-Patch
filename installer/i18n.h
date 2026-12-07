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

    // Page 0: Welcome & Language & Primitive Alpha Warning
    const wchar_t* lbl_language;
    const wchar_t* welcome_heading;
    const wchar_t* welcome_body;
    const wchar_t* alpha_box_title;
    const wchar_t* alpha_warning_body;
    const wchar_t* chk_accept_alpha;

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
        L"MW3 Native Split Screen — Instalador (Pre-Alfa)",
        L"MW3 Native Split Screen",
        L"Parche de pantalla dividida local para Call of Duty: Modern Warfare 3 (XP a Windows 11)",
        L"< Atrás", L"Siguiente >", L"Instalar parche", L"Finalizar", L"Cancelar",
        L"Examinar...", L"Reiniciar como Administrador", L"Desinstalar y restaurar",

        L"Idioma del instalador:",
        L"Bienvenido al instalador de MW3 Native Split Screen",
        L"Este asistente aplicará el parche completo de pantalla dividida sobre tu copia de Modern Warfare 3 (Steam, disco o cualquier edición/repack). Se reemplazará iw5sp.exe tras crear una copia de seguridad automática y se añadirán los recursos necesarios (splash.bmp y logo.bmp).",
        L"AVISO IMPORTANTE — ESTADO MUY PRIMITIVO (PRE-ALFA)",
        L"Este proyecto se encuentra en una fase muy temprana y experimental. Faltan muchas funciones por añadir y numerosos errores por corregir (audio independiente, perfiles persistentes de J2, misiones cooperativas, pulido de HUD e IA). Instálalo solo para probarlo; podrás restaurar tu juego original en cualquier momento con el desinstalador.",
        L"Entiendo que esto es una versión muy primitiva en pruebas y deseo continuar.",

        L"Selecciona la carpeta de Modern Warfare 3",
        L"Elige la carpeta donde se encuentra instalado Call of Duty: Modern Warfare 3 (la carpeta que contiene iw5sp.exe, main y zone). Funciona en cualquier versión o edición del juego.",
        L"Carpeta de instalación de MW3:",
        L"Selecciona la carpeta principal de Call of Duty: Modern Warfare 3",
        L"Carpeta de MW3 detectada automáticamente.",
        L"Carpeta válida de MW3 detectada (compatible con cualquier edición).",
        L"Advertencia: faltan algunos archivos estándar (main/zone/iw5sp.exe), pero puedes forzar la instalación.",
        L"La ruta no existe o no parece ser una carpeta de MW3.",
        L"Esta carpeta requiere permisos de Administrador para escribir archivos.",

        L"Opciones de instalación",
        L"Configura qué acciones realizará el instalador en tu copia de Modern Warfare 3:",
        L"Reemplazar iw5sp.exe por completo (con copia de seguridad automática del original)",
        L"Añadir / reemplazar splash.bmp y logo.bmp si faltan (evita cierres de mss32.dll)",
        L"Crear accesos directos dentro de la carpeta del juego",
        L"Crear accesos directos en el Escritorio",
        L"Instalar desinstalador para restaurar la copia original cuando quieras",
        L"Nota: Tus archivos de idioma, mapas (zone/main) y steam_api.dll NO se modifican para mantener compatibilidad con cualquier versión del juego.",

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
        L"MW3 Native Split Screen (Pre-Alfa) ha sido instalado en tu copia de Modern Warfare 3. Recuerda que esta versión es muy primitiva y sigue en desarrollo activo.",
        L"Controles rápidos en Supervivencia (Resistance):",
        L"• Jugador 1: Teclado y ratón.\r\n• Jugador 2 (sin mando): Pulsa TAB en el menú de unión. Movimiento: teclado numérico 8/2/4/6, girar: Flechas, saltar: 0, disparar: ., apuntar: +, agacharse: 1, cambiar arma: -.\r\n• Jugador 2 (con mando XInput): Pulsa A en el menú o START en partida.",
        L"Abrir Resistance directo en pantalla dividida al finalizar",
        L"Abrir Menú Principal de MW3 Split Screen al finalizar",

        L"MW3 Split Screen (Menú)",
        L"MW3 Split Screen - Resistance Directo",
        L"Desinstalar MW3 Split Screen",
        L"¿Seguro que deseas cancelar la instalación?",
        L"Esta carpeta no contiene todos los archivos habituales de MW3 (iw5sp.exe / main / zone). ¿Deseas aplicar el parche aquí de todos modos?",
        L"Windows no permite escribir en esta carpeta sin privilegios de Administrador. ¿Deseas reiniciar el instalador como Administrador?",
        L"Error durante la instalación. Verifica que el juego no esté abierto y que tengas permisos de escritura.",
        L"¿Deseas desinstalar MW3 Native Split Screen y restaurar los archivos originales de tu juego?",
        L"MW3 Native Split Screen ha sido desinstalado y los archivos originales fueron restaurados.",
        L"No se encontró la copia de seguridad en mw3_splitscreen_backup. Se eliminarán únicamente los accesos directos y el registro.",
        L"iw5sp.exe parece estar en ejecución. Ciérralo antes de continuar."
    },

    // 1: English
    {
        0x09, L"en", L"English",
        L"MW3 Native Split Screen — Setup (Pre-Alpha)",
        L"MW3 Native Split Screen",
        L"Native local split-screen patch for Call of Duty: Modern Warfare 3 (Windows XP to 11)",
        L"< Back", L"Next >", L"Install Patch", L"Finish", L"Cancel",
        L"Browse...", L"Relaunch as Administrator", L"Uninstall & Restore",

        L"Installer language:",
        L"Welcome to MW3 Native Split Screen Setup",
        L"This wizard installs the complete native split-screen patch into your copy of Modern Warfare 3 (Steam, retail, or any repack/edition). It backs up your original iw5sp.exe automatically, replaces it cleanly, and adds required assets (splash.bmp and logo.bmp).",
        L"IMPORTANT NOTICE — VERY PRIMITIVE PRE-ALPHA BUILD",
        L"This project is in a very early, primitive experimental stage. Many features are still missing and numerous bugs remain to be fixed (separate audio, persistent P2 profiles, Spec Ops missions, HUD/AI polish). Install for testing only; you can restore your original game at any time using the uninstaller.",
        L"I understand this is a very primitive early test build and wish to continue.",

        L"Select Modern Warfare 3 Folder",
        L"Choose the folder where Call of Duty: Modern Warfare 3 is installed (containing iw5sp.exe, main, and zone). Compatible with any edition of the game.",
        L"MW3 installation folder:",
        L"Select the main Call of Duty: Modern Warfare 3 folder",
        L"MW3 folder detected automatically.",
        L"Valid MW3 folder detected (compatible with any edition).",
        L"Warning: some standard files (main/zone/iw5sp.exe) are missing, but you can still force installation.",
        L"The selected path does not exist or does not look like an MW3 folder.",
        L"Administrator privileges are required to write to this folder.",

        L"Installation Options",
        L"Choose what the installer should apply to your copy of Modern Warfare 3:",
        L"Completely replace iw5sp.exe (with automatic backup of the original file)",
        L"Add / replace splash.bmp and logo.bmp if missing (prevents mss32.dll crash)",
        L"Create shortcuts inside the game folder",
        L"Create shortcuts on the Desktop",
        L"Install uninstaller to restore your original files anytime",
        L"Note: Your language files, maps (zone/main), and steam_api.dll are left untouched so any version of the game stays compatible.",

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
        L"MW3 Native Split Screen (Pre-Alpha) has been installed into your copy of Modern Warfare 3. Please remember this build is very primitive and still under active development.",
        L"Quick Controls in Survival (Resistance):",
        L"• Player 1: Keyboard and Mouse.\r\n• Player 2 (no gamepad): Press TAB in the join menu. Move: Numpad 8/2/4/6, Look: Arrow keys, Jump: Numpad 0, Fire: Numpad ., ADS: Numpad +, Crouch: Numpad 1, Switch weapon: Numpad -.\r\n• Player 2 (XInput gamepad): Press A in menu or START in-game.",
        L"Launch Resistance directly in split screen on finish",
        L"Launch MW3 Split Screen Main Menu on finish",

        L"MW3 Split Screen (Menu)",
        L"MW3 Split Screen - Direct Resistance",
        L"Uninstall MW3 Split Screen",
        L"Are you sure you want to cancel installation?",
        L"This folder does not contain all expected MW3 files (iw5sp.exe / main / zone). Apply the patch here anyway?",
        L"Administrator privileges are required to modify this folder. Relaunch the installer as Administrator now?",
        L"Installation failed. Make sure the game is closed and you have write permissions.",
        L"Do you want to uninstall MW3 Native Split Screen and restore your original game files?",
        L"MW3 Native Split Screen has been uninstalled and your original files were restored.",
        L"No backup was found in mw3_splitscreen_backup. Only shortcuts and uninstaller registration will be removed.",
        L"iw5sp.exe appears to be running. Please close it before continuing."
    },

    // 2: Portuguese (Português)
    {
        0x16, L"pt", L"Português",
        L"MW3 Native Split Screen — Instalador (Pré-Alfa)",
        L"MW3 Native Split Screen",
        L"Patch nativo de tela dividida local para Call of Duty: Modern Warfare 3 (XP ao Windows 11)",
        L"< Voltar", L"Avançar >", L"Instalar patch", L"Concluir", L"Cancelar",
        L"Procurar...", L"Reiniciar como Administrador", L"Desinstalar e restaurar",

        L"Idioma do instalador:",
        L"Bem-vindo ao instalador do MW3 Native Split Screen",
        L"Este assistente aplicará o patch completo de tela dividida na sua cópia de Modern Warfare 3 (Steam, mídia física ou qualquer edição/repack). Ele faz backup automático do iw5sp.exe original, substitui o executável e adiciona splash.bmp e logo.bmp.",
        L"AVISO IMPORTANTE — ESTADO MUITO PRIMITIVO (PRÉ-ALFA)",
        L"Este projeto está em uma fase inicial muito primitiva e experimental. Faltam muitos recursos e ainda há vários bugs para corrigir (áudio separado, perfis persistentes do J2, missões cooperativas, ajustes de HUD e IA). Instale apenas para testes; você pode restaurar o jogo original a qualquer momento.",
        L"Entendo que esta é uma versão muito primitiva em testes e desejo continuar.",

        L"Selecione a pasta do Modern Warfare 3",
        L"Escolha a pasta onde Call of Duty: Modern Warfare 3 está instalado (contendo iw5sp.exe, main e zone). Funciona em qualquer versão do jogo.",
        L"Pasta de instalação do MW3:",
        L"Selecione a pasta principal do Call of Duty: Modern Warfare 3",
        L"Pasta do MW3 detectada automaticamente.",
        L"Pasta válida do MW3 detectada (compatível com qualquer edição).",
        L"Aviso: faltam alguns arquivos padrão (main/zone/iw5sp.exe), mas você pode forçar a instalação.",
        L"O caminho selecionado não existe ou não parece ser uma pasta do MW3.",
        L"Esta pasta requer privilégios de Administrador para gravar arquivos.",

        L"Opções de instalação",
        L"Escolha o que o instalador aplicará na sua cópia de Modern Warfare 3:",
        L"Substituir iw5sp.exe completamente (com backup automático do original)",
        L"Adicionar / substituir splash.bmp e logo.bmp se faltarem (evita falha no mss32.dll)",
        L"Criar atalhos dentro da pasta do jogo",
        L"Criar atalhos na Área de Trabalho",
        L"Instalar desinstalador para restaurar os arquivos originais quando quiser",
        L"Nota: Seus arquivos de idioma, mapas (zone/main) e steam_api.dll não são modificados, mantendo compatibilidade com qualquer edição.",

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
        L"O MW3 Native Split Screen (Pré-Alfa) foi instalado na sua cópia de Modern Warfare 3. Lembre-se de que esta versão ainda é muito primitiva e está em desenvolvimento.",
        L"Controles rápidos no Sobrevivência (Resistance):",
        L"• Jogador 1: Teclado e mouse.\r\n• Jogador 2 (sem controle): Pressione TAB no menu de entrada. Mover: NumPad 8/2/4/6, Câmera: Setas, Pular: 0, Atirar: ., Mirar: +, Agachar: 1, Trocar arma: -.\r\n• Jogador 2 (controle XInput): Pressione A no menu ou START na partida.",
        L"Abrir Resistance direto em tela dividida ao concluir",
        L"Abrir Menu Principal do MW3 Split Screen ao concluir",

        L"MW3 Split Screen (Menu)",
        L"MW3 Split Screen - Resistance Direto",
        L"Desinstalar MW3 Split Screen",
        L"Tem certeza de que deseja cancelar a instalação?",
        L"Esta pasta não contém todos os arquivos esperados do MW3 (iw5sp.exe / main / zone). Deseja instalar aqui mesmo assim?",
        L"São necessários privilégios de Administrador para gravar nesta pasta. Reiniciar como Administrador agora?",
        L"Falha na instalação. Verifique se o jogo está fechado e se você tem permissão de escrita.",
        L"Deseja desinstalar o MW3 Native Split Screen e restaurar os arquivos originais do jogo?",
        L"O MW3 Native Split Screen foi desinstalado e os arquivos originais foram restaurados.",
        L"Nenhum backup encontrado em mw3_splitscreen_backup. Apenas atalhos e registros serão removidos.",
        L"iw5sp.exe parece estar em execução. Feche o jogo antes de continuar."
    },

    // 3: French (Français)
    {
        0x0C, L"fr", L"Français",
        L"MW3 Native Split Screen — Installation (Pré-Alpha)",
        L"MW3 Native Split Screen",
        L"Correctif d'écran scindé local pour Call of Duty: Modern Warfare 3 (XP à Windows 11)",
        L"< Précédent", L"Suivant >", L"Installer le patch", L"Terminer", L"Annuler",
        L"Parcourir...", L"Relancer en Administrateur", L"Désinstaller et restaurer",

        L"Langue de l'installateur :",
        L"Bienvenue dans l'installateur MW3 Native Split Screen",
        L"Cet assistant applique le patch complet d'écran scindé sur votre copie de Modern Warfare 3 (Steam, DVD ou toute autre édition). Il sauvegarde automatiquement iw5sp.exe, le remplace et ajoute splash.bmp et logo.bmp si nécessaires.",
        L"AVERTISSEMENT IMPORTANT — VERSION TRÈS PRIMITIVE (PRÉ-ALPHA)",
        L"Ce projet est à un stade très précoce et expérimental. De nombreuses fonctionnalités manquent encore et plusieurs bugs restent à corriger (audio séparé, profils J2 persistants, missions Coop, finitions HUD/IA). Installez-le uniquement pour tester ; vous pouvez restaurer le jeu original à tout moment.",
        L"Je comprends qu'il s'agit d'une version très primitive de test et je souhaite continuer.",

        L"Sélectionner le dossier de Modern Warfare 3",
        L"Choisissez le dossier où Call of Duty: Modern Warfare 3 est installé (contenant iw5sp.exe, main et zone). Compatible avec toutes les éditions.",
        L"Dossier d'installation de MW3 :",
        L"Sélectionnez le dossier principal de Call of Duty: Modern Warfare 3",
        L"Dossier MW3 détecté automatiquement.",
        L"Dossier MW3 valide détecté (compatible avec toute édition).",
        L"Attention : certains fichiers standard (main/zone/iw5sp.exe) manquent, mais vous pouvez forcer l'installation.",
        L"Le chemin sélectionné n'existe pas ou ne semble pas être un dossier MW3.",
        L"Des droits d'Administrateur sont requis pour écrire dans ce dossier.",

        L"Options d'installation",
        L"Choisissez les actions à appliquer sur votre copie de Modern Warfare 3 :",
        L"Remplacer complètement iw5sp.exe (avec sauvegarde automatique de l'original)",
        L"Ajouter / remplacer splash.bmp et logo.bmp s'ils manquent (évite le crash mss32.dll)",
        L"Créer des raccourcis dans le dossier du jeu",
        L"Créer des raccourcis sur le Bureau",
        L"Installer le désinstalleur pour restaurer la copie d'origine à tout moment",
        L"Remarque : Vos fichiers de langue, cartes (zone/main) et steam_api.dll ne sont pas modifiés afin de rester compatible avec toute version.",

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
        L"MW3 Native Split Screen (Pré-Alpha) a été installé dans votre copie de Modern Warfare 3. N'oubliez pas que cette version reste très primitive et en développement actif.",
        L"Commandes rapides en Survie (Resistance) :",
        L"• Joueur 1 : Clavier et souris.\r\n• Joueur 2 (sans manette) : Appuyez sur TAB dans le menu. Déplacer : Pavé num. 8/2/4/6, Regarder : Flèches, Sauter : 0, Tirer : ., Viser : +, S'accroupir : 1, Changer d'arme : -.\r\n• Joueur 2 (manette XInput) : Appuyez sur A dans le menu ou START en jeu.",
        L"Lancer Resistance directement en écran scindé en quittant",
        L"Lancer le menu principal MW3 Split Screen en quittant",

        L"MW3 Split Screen (Menu)",
        L"MW3 Split Screen - Resistance Direct",
        L"Désinstaller MW3 Split Screen",
        L"Voulez-vous vraiment annuler l'installation ?",
        L"Ce dossier ne contient pas tous les fichiers attendus de MW3 (iw5sp.exe / main / zone). Installer ici malgré tout ?",
        L"Des privilèges d'Administrateur sont nécessaires pour écrire ici. Relancer en tant qu'Administrateur ?",
        L"Échec de l'installation. Vérifiez que le jeu est fermé et que vous avez les droits d'écriture.",
        L"Voulez-vous désinstaller MW3 Native Split Screen et restaurer les fichiers d'origine ?",
        L"MW3 Native Split Screen a été désinstallé et vos fichiers d'origine ont été restaurés.",
        L"Aucune sauvegarde trouvée dans mw3_splitscreen_backup. Seuls les raccourcis et l'entrée de désinstallation seront supprimés.",
        L"iw5sp.exe semble être en cours d'exécution. Fermez-le avant de continuer."
    },

    // 4: German (Deutsch)
    {
        0x07, L"de", L"Deutsch",
        L"MW3 Native Split Screen — Setup (Pre-Alpha)",
        L"MW3 Native Split Screen",
        L"Nativer lokaler Splitscreen-Patch für Call of Duty: Modern Warfare 3 (XP bis Windows 11)",
        L"< Zurück", L"Weiter >", L"Patch installieren", L"Fertigstellen", L"Abbrechen",
        L"Durchsuchen...", L"Als Administrator neu starten", L"Deinstallieren & Wiederherstellen",

        L"Installationssprache:",
        L"Willkommen beim MW3 Native Split Screen Setup",
        L"Dieser Assistent installiert den vollständigen Splitscreen-Patch in Ihre Kopie von Modern Warfare 3 (Steam, DVD oder jede andere Edition). Die ursprüngliche iw5sp.exe wird automatisch gesichert, ersetzt und fehlende Dateien (splash.bmp, logo.bmp) werden ergänzt.",
        L"WICHTIGER HINWEIS — SEHR PRIMITIVE PRE-ALPHA-VERSION",
        L"Dieses Projekt befindet sich in einem sehr frühen, experimentellen Zustand. Viele Funktionen fehlen noch und zahlreiche Fehler müssen behoben werden (getrenntes Audio, dauerhafte S2-Profile, Koop-Missionen, HUD-/KI-Feinschliff). Nur zum Testen installieren; das Originalspiel lässt sich jederzeit wiederherstellen.",
        L"Ich verstehe, dass dies eine sehr primitive frühe Testversion ist, und möchte fortfahren.",

        L"Modern Warfare 3-Ordner auswählen",
        L"Wählen Sie den Installationsordner von Call of Duty: Modern Warfare 3 (enthält iw5sp.exe, main und zone). Funktioniert mit jeder Spielversion.",
        L"MW3-Installationsordner:",
        L"Hauptordner von Call of Duty: Modern Warfare 3 auswählen",
        L"MW3-Ordner automatisch erkannt.",
        L"Gültiger MW3-Ordner erkannt (mit jeder Edition kompatibel).",
        L"Warnung: Einige Standarddateien (main/zone/iw5sp.exe) fehlen, die Installation kann dennoch erzwungen werden.",
        L"Der Pfad existiert nicht oder scheint kein MW3-Ordner zu sein.",
        L"Für Schreibzugriff auf diesen Ordner sind Administratorrechte erforderlich.",

        L"Installationsoptionen",
        L"Wählen Sie aus, was auf Ihre Kopie von Modern Warfare 3 angewendet werden soll:",
        L"iw5sp.exe vollständig ersetzen (mit automatischer Sicherung des Originals)",
        L"splash.bmp und logo.bmp hinzufügen / ersetzen (verhindert mss32.dll-Absturz)",
        L"Verknüpfungen im Spielordner erstellen",
        L"Verknüpfungen auf dem Desktop erstellen",
        L"Deinstallationsprogramm zum jederzeitigen Wiederherstellen einrichten",
        L"Hinweis: Sprachdateien, Karten (zone/main) und steam_api.dll bleiben unverändert, damit jede Version kompatibel bleibt.",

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
        L"MW3 Native Split Screen (Pre-Alpha) wurde in Ihre Kopie von Modern Warfare 3 installiert. Denken Sie daran, dass diese Version noch sehr primitiv ist.",
        L"Schnellsteuerung im Überlebenskampf (Resistance):",
        L"• Spieler 1: Tastatur und Maus.\r\n• Spieler 2 (ohne Controller): TAB im Beitrittsmenü drücken. Bewegen: NumPad 8/2/4/6, Umsehen: Pfeiltasten, Springen: 0, Schießen: ., Zielen: +, Ducken: 1, Waffe wechseln: -.\r\n• Spieler 2 (XInput-Controller): A im Menü oder START im Spiel drücken.",
        L"Resistance direkt im Splitscreen starten",
        L"MW3 Split Screen Hauptmenü starten",

        L"MW3 Split Screen (Menü)",
        L"MW3 Split Screen - Resistance Direkt",
        L"MW3 Split Screen deinstallieren",
        L"Möchten Sie die Installation wirklich abbrechen?",
        L"Dieser Ordner enthält nicht alle erwarteten MW3-Dateien (iw5sp.exe / main / zone). Patch trotzdem hier installieren?",
        L"Für diesen Ordner sind Administratorrechte erforderlich. Setup jetzt als Administrator neu starten?",
        L"Installation fehlgeschlagen. Stellen Sie sicher, dass das Spiel geschlossen ist und Schreibrechte bestehen.",
        L"Möchten Sie MW3 Native Split Screen deinstallieren und die Originaldateien wiederherstellen?",
        L"MW3 Native Split Screen wurde deinstalliert und die Originaldateien wurden wiederhergestellt.",
        L"Keine Sicherung in mw3_splitscreen_backup gefunden. Es werden nur Verknüpfungen und Einträge entfernt.",
        L"iw5sp.exe scheint noch zu laufen. Bitte schließen Sie das Spiel zuerst."
    },

    // 5: Italian (Italiano)
    {
        0x10, L"it", L"Italiano",
        L"MW3 Native Split Screen — Installazione (Pre-Alpha)",
        L"MW3 Native Split Screen",
        L"Patch nativa a schermo condiviso locale per Call of Duty: Modern Warfare 3 (XP - Windows 11)",
        L"< Indietro", L"Avanti >", L"Installa patch", L"Fine", L"Annulla",
        L"Sfoglia...", L"Riavvia come Amministratore", L"Disinstalla e ripristina",

        L"Lingua del programma di installazione:",
        L"Benvenuto nell'installazione di MW3 Native Split Screen",
        L"Questa procedura applica la patch completa di schermo condiviso alla tua copia di Modern Warfare 3 (Steam, disco o qualsiasi edizione/repack). Esegue il backup automatico di iw5sp.exe, lo sostituisce e aggiunge splash.bmp e logo.bmp.",
        L"AVVISO IMPORTANTE — STATO MOLTO PRIMITIVO (PRE-ALPHA)",
        L"Questo progetto è in una fase iniziale molto primitiva e sperimentale. Mancano ancora molte funzioni e ci sono diversi bug da risolvere (audio separato, profili G2 permanenti, missioni coop, rifiniture HUD e IA). Installalo solo per test; potrai ripristinare il gioco originale in qualsiasi momento.",
        L"Comprendo che si tratta di una versione di prova molto primitiva e desidero continuare.",

        L"Seleziona la cartella di Modern Warfare 3",
        L"Scegli la cartella in cui è installato Call of Duty: Modern Warfare 3 (contenente iw5sp.exe, main e zone). Funziona su qualsiasi versione del gioco.",
        L"Cartella di installazione di MW3:",
        L"Seleziona la cartella principale di Call of Duty: Modern Warfare 3",
        L"Cartella di MW3 rilevata automaticamente.",
        L"Cartella MW3 valida rilevata (compatibile con qualsiasi edizione).",
        L"Attenzione: mancano alcuni file standard (main/zone/iw5sp.exe), ma puoi comunque forzare l'installazione.",
        L"Il percorso selezionato non esiste o non sembra una cartella di MW3.",
        L"Sono necessari i privilegi di Amministratore per scrivere in questa cartella.",

        L"Opzioni di installazione",
        L"Scegli quali operazioni eseguire sulla tua copia di Modern Warfare 3:",
        L"Sostituisci completamente iw5sp.exe (con backup automatico dell'originale)",
        L"Aggiungi / sostituisci splash.bmp e logo.bmp se mancanti (evita crash mss32.dll)",
        L"Crea collegamenti nella cartella del gioco",
        L"Crea collegamenti sul Desktop",
        L"Installa il programma di disinstallazione per ripristinare i file originali",
        L"Nota: I file di lingua, le mappe (zone/main) e steam_api.dll non vengono modificati per garantire compatibilità con ogni versione.",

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
        L"MW3 Native Split Screen (Pre-Alpha) è stato installato nella tua copia di Modern Warfare 3. Ricorda che questa versione è ancora molto primitiva e in sviluppo attivo.",
        L"Comandi rapidi in Sopravvivenza (Resistance):",
        L"• Giocatore 1: Tastiera e mouse.\r\n• Giocatore 2 (senza controller): Premi TAB nel menu. Movimento: Tastierino 8/2/4/6, Visuale: Frecce, Salta: 0, Spara: ., Mira: +, Abbassati: 1, Cambia arma: -.\r\n• Giocatore 2 (controller XInput): Premi A nel menu o START in partita.",
        L"Avvia subito Resistance in schermo condiviso al termine",
        L"Avvia il menu principale MW3 Split Screen al termine",

        L"MW3 Split Screen (Menu)",
        L"MW3 Split Screen - Resistance Diretto",
        L"Disinstalla MW3 Split Screen",
        L"Sei sicuro di voler annullare l'installazione?",
        L"Questa cartella non contiene tutti i file tipici di MW3 (iw5sp.exe / main / zone). Applicare comunque la patch qui?",
        L"Servono i permessi di Amministratore per scrivere in questa cartella. Riavviare come Amministratore?",
        L"Installazione non riuscita. Assicurati che il gioco sia chiuso e di avere i permessi di scrittura.",
        L"Vuoi disinstallare MW3 Native Split Screen e ripristinare i file originali del gioco?",
        L"MW3 Native Split Screen è stato disinstallato e i file originali sono stati ripristinati.",
        L"Nessun backup trovato in mw3_splitscreen_backup. Verranno rimossi solo i collegamenti e la voce di sistema.",
        L"iw5sp.exe sembra essere in esecuzione. Chiudilo prima di continuare."
    },

    // 6: Russian (Русский)
    {
        0x19, L"ru", L"Русский",
        L"MW3 Native Split Screen — Установка (Пре-Альфа)",
        L"MW3 Native Split Screen",
        L"Патч локального разделённого экрана для Call of Duty: Modern Warfare 3 (XP – Windows 11)",
        L"< Назад", L"Далее >", L"Установить патч", L"Готово", L"Отмена",
        L"Обзор...", L"Перезапустить от Администратора", L"Удалить и восстановить",

        L"Язык установщика:",
        L"Добро пожаловать в установщик MW3 Native Split Screen",
        L"Мастер установит полный патч разделённого экрана в вашу копию Modern Warfare 3 (Steam, диск или любая сборка/репак). Оригинальный iw5sp.exe будет автоматически сохранён в резервную копию и заменён, а недостающие файлы splash.bmp и logo.bmp добавлены.",
        L"ВАЖНОЕ ПРЕДУПРЕЖДЕНИЕ — ОЧЕНЬ РАННЯЯ ПРЕ-АЛЬФА",
        L"Проект находится на очень ранней, примитивной стадии разработки. Многие функции ещё не реализованы, а ряд ошибок предстоит исправить (раздельный звук, сохранения И2, спецоперации, доработка HUD и ИИ). Устанавливайте только для тестирования — оригинал можно вернуть в любой момент.",
        L"Я понимаю, что это очень ранняя тестовая версия, и хочу продолжить.",

        L"Выберите папку Modern Warfare 3",
        L"Укажите папку, в которой установлена Call of Duty: Modern Warfare 3 (с файлами iw5sp.exe, main и zone). Подходит для любой версии игры.",
        L"Папка установки MW3:",
        L"Выберите корневую папку Call of Duty: Modern Warfare 3",
        L"Папка MW3 определена автоматически.",
        L"Обнаружена корректная папка MW3 (совместимо с любым изданием).",
        L"Внимание: отсутствуют некоторые стандартные файлы (main/zone/iw5sp.exe), но установку можно выполнить принудительно.",
        L"Указанный путь не существует или не похож на папку MW3.",
        L"Для записи в эту папку требуются права Администратора.",

        L"Параметры установки",
        L"Выберите действия, которые выполнит установщик в вашей копии Modern Warfare 3:",
        L"Полностью заменить iw5sp.exe (с автоматической резервной копией оригинала)",
        L"Добавить / заменить splash.bmp и logo.bmp (предотвращает вылет mss32.dll)",
        L"Создать ярлыки в папке с игрой",
        L"Создать ярлыки на Рабочем столе",
        L"Установить деинсталлятор для быстрого восстановления оригинала",
        L"Примечание: файлы локализации, карты (zone/main) и steam_api.dll не изменяются для совместимости с любой версией.",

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
        L"MW3 Native Split Screen (Пре-Альфа) установлен в вашу копию Modern Warfare 3. Помните, что это очень ранняя версия в активной разработке.",
        L"Быстрое управление в Выживании (Resistance):",
        L"• Игрок 1: Клавиатура и мышь.\r\n• Игрок 2 (без геймпада): Нажмите TAB в меню подключения. Движение: NumPad 8/2/4/6, Обзор: Стрелки, Прыжок: 0, Огонь: ., Прицел: +, Присесть: 1, Смена оружия: -.\r\n• Игрок 2 (геймпад XInput): Нажмите A в меню или START в игре.",
        L"Запустить Resistance сразу с разделённым экраном",
        L"Запустить главное меню MW3 Split Screen",

        L"MW3 Split Screen (Меню)",
        L"MW3 Split Screen - Resistance напрямую",
        L"Удалить MW3 Split Screen",
        L"Вы уверены, что хотите отменить установку?",
        L"В этой папке отсутствуют некоторые стандартные файлы MW3 (iw5sp.exe / main / zone). Всё равно установить патч сюда?",
        L"Для записи в эту папку нужны права Администратора. Перезапустить установщик от имени Администратора?",
        L"Ошибка установки. Убедитесь, что игра закрыта и у вас есть права на запись.",
        L"Удалить MW3 Native Split Screen и восстановить исходные файлы игры?",
        L"MW3 Native Split Screen удалён, исходные файлы игры восстановлены.",
        L"Резервная копия в mw3_splitscreen_backup не найдена. Будут удалены только ярлыки и запись в системе.",
        L"Похоже, iw5sp.exe сейчас запущен. Закройте игру перед продолжением."
    },

    // 7: Polish (Polski)
    {
        0x15, L"pl", L"Polski",
        L"MW3 Native Split Screen — Instalator (Pre-Alfa)",
        L"MW3 Native Split Screen",
        L"Natywna łatka dzielonego ekranu dla Call of Duty: Modern Warfare 3 (XP do Windows 11)",
        L"< Wstecz", L"Dalej >", L"Zainstaluj łatkę", L"Zakończ", L"Anuluj",
        L"Przeglądaj...", L"Uruchom ponownie jako Administrator", L"Odinstaluj i przywróć",

        L"Język instalatora:",
        L"Witamy w instalatorze MW3 Native Split Screen",
        L"Ten kreator zainstaluje pełną łatkę dzielonego ekranu w Twojej kopii Modern Warfare 3 (Steam, pudełkowej lub dowolnym wydaniu). Oryginalny plik iw5sp.exe zostanie automatycznie skopiowany i zastąpiony, a brakujące zasoby (splash.bmp, logo.bmp) zostaną dodane.",
        L"WAŻNE OSTRZEŻENIE — BARDZO PRYMITYWNA WERSJA PRE-ALFA",
        L"Projekt znajduje się na bardzo wczesnym, eksperymentalnym etapie. Brakuje jeszcze wielu funkcji i pozostaje sporo błędów do naprawienia (niezależny dźwięk, profile G2, misje kooperacyjne, poprawki HUD i SI). Instaluj wyłącznie do testów — w każdej chwili możesz przywrócić oryginał.",
        L"Rozumiem, że to bardzo prymitywna wczesna wersja testowa i chcę kontynuować.",

        L"Wybierz folder Modern Warfare 3",
        L"Wskaż folder instalacji Call of Duty: Modern Warfare 3 (zawierający iw5sp.exe, main i zone). Działa z każdą edycją gry.",
        L"Folder instalacji MW3:",
        L"Wybierz główny folder Call of Duty: Modern Warfare 3",
        L"Folder MW3 wykryty automatycznie.",
        L"Wykryto prawidłowy folder MW3 (kompatybilny z każdą wersją).",
        L"Uwaga: brakuje części standardowych plików (main/zone/iw5sp.exe), ale możesz wymusić instalację.",
        L"Wybrana ścieżka nie istnieje lub nie wygląda na folder MW3.",
        L"Do zapisu w tym folderze wymagane są uprawnienia Administratora.",

        L"Opcje instalacji",
        L"Wybierz działania, które instalator wykona w Twojej kopii Modern Warfare 3:",
        L"Całkowicie zastąp iw5sp.exe (z automatyczną kopią zapasową oryginału)",
        L"Dodaj / zastąp splash.bmp i logo.bmp jeśli ich brak (zapobiega awarii mss32.dll)",
        L"Utwórz skróty w folderze gry",
        L"Utwórz skróty na Pulpicie",
        L"Zainstaluj deinstalator umożliwiający przywrócenie oryginalnych plików",
        L"Uwaga: Pliki językowe, mapy (zone/main) oraz steam_api.dll pozostają nienaruszone dla pełnej zgodności z każdą wersją.",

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
        L"MW3 Native Split Screen (Pre-Alfa) został zainstalowany w Twojej kopii Modern Warfare 3. Pamiętaj, że ta wersja jest wciąż bardzo prymitywna i intensywnie rozwijana.",
        L"Szybkie sterowanie w Przetrwaniu (Resistance):",
        L"• Gracz 1: Klawiatura i mysz.\r\n• Gracz 2 (bez pada): Naciśnij TAB w menu dołączania. Ruch: NumPad 8/2/4/6, Kamera: Strzałki, Skok: 0, Strzał: ., Celowanie: +, Kucanie: 1, Zmiana broni: -.\r\n• Gracz 2 (pad XInput): Naciśnij A w menu lub START w grze.",
        L"Uruchom Resistance od razu na dzielonym ekranie po zakończeniu",
        L"Uruchom menu główne MW3 Split Screen po zakończeniu",

        L"MW3 Split Screen (Menu)",
        L"MW3 Split Screen - Resistance Bezpośrednio",
        L"Odinstaluj MW3 Split Screen",
        L"Czy na pewno chcesz anulować instalację?",
        L"Ten folder nie zawiera wszystkich typowych plików MW3 (iw5sp.exe / main / zone). Czy mimo to zastosować łatkę tutaj?",
        L"Do zapisu w tym folderze wymagane są prawa Administratora. Uruchomić ponownie jako Administrator?",
        L"Instalacja nie powiodła się. Upewnij się, że gra jest zamknięta i masz uprawnienia zapisu.",
        L"Czy chcesz odinstalować MW3 Native Split Screen i przywrócić oryginalne pliki gry?",
        L"MW3 Native Split Screen został odinstalowany, a oryginalne pliki zostały przywrócone.",
        L"Nie znaleziono kopii zapasowej w mw3_splitscreen_backup. Usunięte zostaną tylko skróty i wpis deinstalatora.",
        L"iw5sp.exe prawdopodobnie nadal działa. Zamknij grę przed kontynuacją."
    },

    // 8: Turkish (Türkçe)
    {
        0x1F, L"tr", L"Türkçe",
        L"MW3 Native Split Screen — Kurulum (Ön-Alfa)",
        L"MW3 Native Split Screen",
        L"Call of Duty: Modern Warfare 3 için yerel bölünmüş ekran yaması (XP - Windows 11)",
        L"< Geri", L"İleri >", L"Yamayı Kur", L"Bitir", L"İptal",
        L"Gözat...", L"Yönetici Olarak Yeniden Başlat", L"Kaldır ve Geri Yükle",

        L"Kurulum dili:",
        L"MW3 Native Split Screen Kurulumuna Hoş Geldiniz",
        L"Bu sihirbaz, Modern Warfare 3 kopyanıza (Steam, kutulu veya herhangi bir sürüm/repack) tam bölünmüş ekran yamasını uygular. Orijinal iw5sp.exe otomatik yedeklenir, tamamen değiştirilir ve eksik splash.bmp / logo.bmp dosyaları eklenir.",
        L"ÖNEMLİ UYARI — ÇOK İLKEL ÖN-ALFA SÜRÜMÜ",
        L"Bu proje henüz çok erken ve ilkel bir geliştirme aşamasındadır. Pek çok özellik eksiktir ve düzeltilmesi gereken birçok hata vardır (ayrı ses, kalıcı O2 profilleri, görevler, HUD ve yapay zeka iyileştirmeleri). Yalnızca deneme amaçlı kurun; orijinal oyunu istediğiniz zaman geri yükleyebilirsiniz.",
        L"Bunun çok ilkel bir erken test sürümü olduğunu anlıyorum ve devam etmek istiyorum.",

        L"Modern Warfare 3 Klasörünü Seçin",
        L"Call of Duty: Modern Warfare 3 kurulum klasörünü seçin (iw5sp.exe, main ve zone içeren). Oyunun tüm sürümleriyle uyumludur.",
        L"MW3 kurulum klasörü:",
        L"Call of Duty: Modern Warfare 3 ana klasörünü seçin",
        L"MW3 klasörü otomatik olarak algılandı.",
        L"Geçerli MW3 klasörü algılandı (tüm sürümlerle uyumlu).",
        L"Uyarı: Bazı standart dosyalar (main/zone/iw5sp.exe) eksik, yine de kurulumu zorlayabilirsiniz.",
        L"Seçilen yol mevcut değil veya bir MW3 klasörüne benzemiyor.",
        L"Bu klasöre yazmak için Yönetici izinleri gereklidir.",

        L"Kurulum Seçenekleri",
        L"Modern Warfare 3 kopyanıza uygulanacak işlemleri seçin:",
        L"iw5sp.exe dosyasını tamamen değiştir (orijinali otomatik yedekleyerek)",
        L"Eksikse splash.bmp ve logo.bmp ekle / değiştir (mss32.dll çökmesini önler)",
        L"Oyun klasörünün içine kısayollar oluştur",
        L"Masaüstüne kısayollar oluştur",
        L"Orijinal dosyaları geri yüklemek için kaldırıcıyı kaydet",
        L"Not: Dil dosyalarınız, haritalar (zone/main) ve steam_api.dll değiştirilmez; böylece her sürüm uyumlu kalır.",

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
        L"MW3 Native Split Screen (Ön-Alfa) Modern Warfare 3 kopyanıza kuruldu. Bu sürümün hâlâ çok ilkel ve aktif geliştirmede olduğunu unutmayın.",
        L"Hayatta Kalma (Resistance) Hızlı Kontrolleri:",
        L"• Oyuncu 1: Klavye ve fare.\r\n• Oyuncu 2 (kolsuz): Katılım menüsünde TAB'a basın. Hareket: NumPad 8/2/4/6, Bakış: Yön tuşları, Zıpla: 0, Ateş: ., Nişan: +, Eğil: 1, Silah değiştir: -.\r\n• Oyuncu 2 (XInput kolu): Menüde A veya oyunda START'a basın.",
        L"Bitirirken Resistance'ı doğrudan bölünmüş ekranda başlat",
        L"Bitirirken MW3 Split Screen Ana Menüsünü başlat",

        L"MW3 Split Screen (Menü)",
        L"MW3 Split Screen - Doğrudan Resistance",
        L"MW3 Split Screen Kaldır",
        L"Kurulumu iptal etmek istediğinizden emin misiniz?",
        L"Bu klasör beklenen tüm MW3 dosyalarını (iw5sp.exe / main / zone) içermiyor. Yine de yamayı buraya uygulamak ister misiniz?",
        L"Bu klasöre yazmak için Yönetici hakları gerekiyor. Kurulum Yönetici olarak yeniden başlatılsın mı?",
        L"Kurulum başarısız oldu. Oyunun kapalı olduğundan ve yazma izniniz bulunduğundan emin olun.",
        L"MW3 Native Split Screen'i kaldırıp orijinal oyun dosyalarınızı geri yüklemek istiyor musunuz?",
        L"MW3 Native Split Screen kaldırıldı ve orijinal dosyalarınız geri yüklendi.",
        L"mw3_splitscreen_backup içinde yedek bulunamadı. Yalnızca kısayollar ve kaldırıcı kaydı silinecek.",
        L"iw5sp.exe çalışıyor görünüyor. Devam etmeden önce oyunu kapatın."
    },

    // 9: Japanese (日本語)
    {
        0x11, L"ja", L"日本語",
        L"MW3 Native Split Screen — セットアップ (プレアルファ)",
        L"MW3 Native Split Screen",
        L"Call of Duty: Modern Warfare 3 ローカル画面分割パッチ (Windows XP ～ 11 対応)",
        L"< 戻る", L"次へ >", L"パッチを適用", L"完了", L"キャンセル",
        L"参照...", L"管理者として再起動", L"アンインストールと復元",

        L"インストーラーの言語:",
        L"MW3 Native Split Screen セットアップへようこそ",
        L"このウィザードは、お持ちの Modern Warfare 3（Steam版・ディスク版・その他すべてのエディション）に画面分割パッチを適用します。元の iw5sp.exe を自動バックアップして置き換え、必要な splash.bmp と logo.bmp を追加します。",
        L"重要な注意 — 非常に初期のプリミティブなテスト版 (プレアルファ)",
        L"本プロジェクトは非常に初期の実験段階にあります。未実装の機能や修正すべき不具合が多数残っています（音声分離、2Pプロファイル保存、ミッション対応、HUD/AI調整など）。テスト目的でのみ導入してください。アンインストーラーでいつでも元の状態に戻せます。",
        L"これが非常に初期のテスト版であることを理解し、続行します。",

        L"Modern Warfare 3 のフォルダを選択",
        L"Call of Duty: Modern Warfare 3 がインストールされているフォルダ（iw5sp.exe、main、zone がある場所）を選択してください。どのエディションでも動作します。",
        L"MW3 インストールフォルダ:",
        L"Call of Duty: Modern Warfare 3 のメインフォルダを選択してください",
        L"MW3 フォルダを自動検出しました。",
        L"有効な MW3 フォルダを検出しました（全エディション対応）。",
        L"警告: 一部の標準ファイル（main/zone/iw5sp.exe）が見つかりませんが、強制的に適用することもできます。",
        L"指定されたパスが存在しないか、MW3 のフォルダではないようです。",
        L"このフォルダへ書き込むには管理者権限が必要です。",

        L"インストールオプション",
        L"Modern Warfare 3 に適用する項目を選択してください:",
        L"iw5sp.exe を完全に置き換える（元のファイルを自動バックアップ）",
        L"不足している splash.bmp / logo.bmp を追加・置換する（mss32.dll クラッシュ防止）",
        L"ゲームフォルダ内にショートカットを作成する",
        L"デスクトップにショートカットを作成する",
        L"いつでも元に戻せるアンインストーラーを登録する",
        L"注: 言語ファイル、マップ（zone/main）、steam_api.dll は変更しないため、どのバージョンでも互換性が保たれます。",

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
        L"MW3 Native Split Screen（プレアルファ）が適用されました。非常に初期のテスト版であり、現在も開発中であることをご留意ください。",
        L"サバイバル (Resistance) クイック操作:",
        L"• プレイヤー1: キーボード＆マウス。\r\n• プレイヤー2 (コントローラーなし): 参加メニューで TAB キー。移動: テンキー 8/2/4/6、視点: 矢印キー、ジャンプ: 0、射撃: .、照準: +、しゃがむ: 1、武器切替: -。\r\n• プレイヤー2 (XInput コントローラー): メニューで A または試合中に START。",
        L"完了時に Resistance を画面分割で直接起動する",
        L"完了時に MW3 Split Screen メインメニューを起動する",

        L"MW3 Split Screen (メニュー)",
        L"MW3 Split Screen - Resistance 直接起動",
        L"MW3 Split Screen をアンインストール",
        L"インストールをキャンセルしてもよろしいですか？",
        L"このフォルダには MW3 の標準ファイル（iw5sp.exe / main / zone）がすべて揃っていません。このまま適用しますか？",
        L"このフォルダに書き込むには管理者権限が必要です。管理者として再起動しますか？",
        L"インストールに失敗しました。ゲームが終了していることと書き込み権限を確認してください。",
        L"MW3 Native Split Screen をアンインストールし、元のゲームファイルを復元しますか？",
        L"アンインストールが完了し、元のゲームファイルを復元しました。",
        L"mw3_splitscreen_backup にバックアップが見つかりません。ショートカットと登録のみ削除します。",
        L"iw5sp.exe が実行中のようです。終了してから続行してください。"
    },

    // 10: Korean (한국어)
    {
        0x12, L"ko", L"한국어",
        L"MW3 Native Split Screen — 설치 프로그램 (프리-알파)",
        L"MW3 Native Split Screen",
        L"Call of Duty: Modern Warfare 3 로컬 화면 분할 패치 (Windows XP ~ 11 지원)",
        L"< 이전", L"다음 >", L"패치 설치", L"마침", L"취소",
        L"찾아보기...", L"관리자 권한으로 다시 시작", L"제거 및 복원",

        L"설치 프로그램 언어:",
        L"MW3 Native Split Screen 설치에 오신 것을 환영합니다",
        L"이 마법사는 보유하신 Modern Warfare 3(Steam, 패키지 및 모든 에디션/리팩)에 완전한 화면 분할 패치를 적용합니다. 원본 iw5sp.exe를 자동 백업한 뒤 교체하고 필요한 splash.bmp 및 logo.bmp를 추가합니다.",
        L"중요 안내 — 매우 초기 단계의 프리-알파 버전",
        L"이 프로젝트는 아직 매우 초기의 실험적 상태입니다. 추가해야 할 기능과 수정해야 할 버그가 매우 많습니다(독립 오디오, 2P 프로필 저장, 협동 미션, HUD/AI 개선 등). 테스트 목적으로만 설치하세요. 제거 프로그램으로 언제든 원본을 복원할 수 있습니다.",
        L"매우 초기 단계의 테스트 버전임을 이해하며 계속 진행합니다.",

        L"Modern Warfare 3 폴더 선택",
        L"Call of Duty: Modern Warfare 3가 설치된 폴더(iw5sp.exe, main, zone 포함)를 선택하세요. 모든 버전의 게임에서 작동합니다.",
        L"MW3 설치 폴더:",
        L"Call of Duty: Modern Warfare 3 기본 폴더를 선택하세요",
        L"MW3 폴더가 자동으로 감지되었습니다.",
        L"유효한 MW3 폴더가 감지되었습니다(모든 에디션 호환).",
        L"경고: 일부 기본 파일(main/zone/iw5sp.exe)이 없지만 강제로 설치할 수 있습니다.",
        L"선택한 경로가 존재하지 않거나 MW3 폴더가 아닌 것 같습니다.",
        L"이 폴더에 쓰려면 관리자 권한이 필요합니다.",

        L"설치 옵션",
        L"Modern Warfare 3에 적용할 작업을 선택하세요:",
        L"iw5sp.exe 완전히 교체 (원본 파일 자동 백업 포함)",
        L"누락된 splash.bmp 및 logo.bmp 추가 / 교체 (mss32.dll 충돌 방지)",
        L"게임 폴더 안에 바로 가기 만들기",
        L"바탕 화면에 바로 가기 만들기",
        L"언제든 원본을 복원할 수 있는 제거 프로그램 등록",
        L"참고: 언어 파일, 맵(zone/main) 및 steam_api.dll은 수정하지 않으므로 모든 게임 버전과 호환됩니다.",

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
        L"MW3 Native Split Screen(프리-알파)이 Modern Warfare 3에 설치되었습니다. 아직 매우 초기 단계이며 계속 개발 중임을 기억해 주세요.",
        L"서바이벌 (Resistance) 빠른 조작법:",
        L"• 플레이어 1: 키보드 및 마우스.\r\n• 플레이어 2 (패드 없음): 참가 메뉴에서 TAB 키. 이동: 숫자패드 8/2/4/6, 시점: 방향키, 점프: 0, 사격: ., 조준: +, 앉기: 1, 무기 변경: -.\r\n• 플레이어 2 (XInput 패드): 메뉴에서 A 또는 게임 중 START.",
        L"마침 후 Resistance 화면 분할로 바로 실행",
        L"마침 후 MW3 Split Screen 메인 메뉴 실행",

        L"MW3 Split Screen (메뉴)",
        L"MW3 Split Screen - Resistance 바로 실행",
        L"MW3 Split Screen 제거",
        L"설치를 취소하시겠습니까?",
        L"이 폴더에 일부 MW3 기본 파일(iw5sp.exe / main / zone)이 없습니다. 그래도 여기에 패치를 적용할까요?",
        L"이 폴더에 쓰려면 관리자 권한이 필요합니다. 관리자 권한으로 다시 시작할까요?",
        L"설치에 실패했습니다. 게임이 종료되어 있는지와 쓰기 권한을 확인하세요.",
        L"MW3 Native Split Screen을 제거하고 원본 게임 파일을 복원하시겠습니까?",
        L"MW3 Native Split Screen이 제거되었으며 원본 파일이 복원되었습니다.",
        L"mw3_splitscreen_backup에서 백업을 찾을 수 없습니다. 바로 가기와 등록 정보만 삭제됩니다.",
        L"iw5sp.exe가 실행 중인 것 같습니다. 게임을 종료한 뒤 다시 시도하세요."
    },

    // 11: Simplified Chinese (中文 (简体))
    {
        0x04, L"zh", L"中文 (简体)",
        L"MW3 Native Split Screen — 安装程序 (早期预览版)",
        L"MW3 Native Split Screen",
        L"《使命召唤：现代战争3》原生本地分屏补丁（兼容 Windows XP 至 Windows 11）",
        L"< 上一步", L"下一步 >", L"安装补丁", L"完成", L"取消",
        L"浏览...", L"以管理员身份重启", L"卸载并还原",

        L"安装程序语言：",
        L"欢迎使用 MW3 Native Split Screen 安装程序",
        L"本向导将把完整的本地分屏补丁安装到你的《现代战争3》副本中（支持 Steam 正版、光盘版或任意整合/免安装版）。程序会自动备份原版 iw5sp.exe 并完整替换，同时补全所需的 splash.bmp 与 logo.bmp。",
        L"重要提示 — 非常早期的原始测试版本 (Pre-Alpha)",
        L"本项目目前处于非常早期、原始的实验阶段，仍有大量功能待开发、诸多问题待修复（独立音频、2P 存档、合作任务、HUD 与 AI 完善等）。仅供抢先体验测试，随时可通过卸载程序一键还原原版游戏。",
        L"我理解这是一个非常早期的原始测试版本，并希望继续安装。",

        L"选择《现代战争3》游戏目录",
        L"请选择 Call of Duty: Modern Warfare 3 的主目录（包含 iw5sp.exe、main 和 zone 文件夹）。适用于任意版本。",
        L"MW3 游戏目录：",
        L"请选择 Call of Duty: Modern Warfare 3 主目录",
        L"已自动检测到 MW3 游戏目录。",
        L"已检测到有效的 MW3 目录（兼容所有版本）。",
        L"警告：缺少部分标准文件（main/zone/iw5sp.exe），但仍可强制安装补丁。",
        L"所选路径不存在或似乎不是 MW3 游戏目录。",
        L"写入此目录需要管理员权限。",

        L"安装选项",
        L"选择要在你的《现代战争3》目录中执行的操作：",
        L"完整替换 iw5sp.exe（自动备份原始文件）",
        L"添加 / 替换缺失的 splash.bmp 和 logo.bmp（防止 mss32.dll 崩溃）",
        L"在游戏目录中创建快捷方式",
        L"在桌面创建快捷方式",
        L"安装卸载程序以便随时还原原始游戏文件",
        L"说明：不会修改你的语言文件、地图（zone/main）和 steam_api.dll，确保兼容所有版本。",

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
        L"MW3 Native Split Screen（早期预览版）已安装到你的《现代战争3》副本中。请注意本版本仍处于非常原始的开发阶段。",
        L"生存模式 (Resistance) 快捷操作：",
        L"• 玩家 1：键盘与鼠标。\r\n• 玩家 2（无手柄）：在加入菜单按 TAB 键。移动：小键盘 8/2/4/6，视角：方向键，跳跃：0，开火：.，瞄准：+，蹲下：1，切枪：-。\r\n• 玩家 2（XInput 手柄）：菜单按 A 键或游戏中按 START 键。",
        L"完成后直接以分屏模式启动 Resistance",
        L"完成后启动 MW3 Split Screen 主菜单",

        L"MW3 Split Screen (主菜单)",
        L"MW3 Split Screen - 直接进入 Resistance",
        L"卸载 MW3 Split Screen",
        L"确定要取消安装吗？",
        L"此目录缺少部分常见 MW3 文件（iw5sp.exe / main / zone）。仍要在此目录应用补丁吗？",
        L"写入此目录需要管理员权限。是否立即以管理员身份重新启动安装程序？",
        L"安装失败。请确认游戏已关闭且你拥有写入权限。",
        L"确定要卸载 MW3 Native Split Screen 并还原原始游戏文件吗？",
        L"MW3 Native Split Screen 已卸载，原始游戏文件已还原。",
        L"未在 mw3_splitscreen_backup 中找到备份，仅移除快捷方式和卸载记录。",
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
