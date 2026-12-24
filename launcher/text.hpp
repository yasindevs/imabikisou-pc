// Every sentence of the interface, in English and French.
// \u00a0 is a no-break space (French spacing before ? ! : ;).
#pragma once

#include "installer.hpp"

namespace launcher {

#define LAUNCHER_TEXT(X)                                                                                              \
    X(Tagline, "Unofficial PC port", "Portage PC non officiel")                                                       \
    X(Play, "Play", "Jouer")                                                                                          \
    X(Running, "Game running", "Jeu en cours")                                                                        \
    X(Preparing, "Preparing\u2026", "Préparation\u2026")                                                              \
    X(GameText, "Game text", "Texte du jeu")                                                                          \
    X(English, "English", "Anglais")                                                                                  \
    X(JapaneseFallback, "Japanese", "Japonais")                                                                       \
    X(EnglishNote, "Machine translation. Only the first scenes for now.",                                             \
      "Traduction automatique. Seulement les premières scènes pour l’instant.")                                       \
    X(EnglishNoteAll, "Machine translation of the whole game.", "Traduction automatique de tout le jeu.")             \
    X(JapaneseNote, "The original text of the disc.", "Le texte d’origine du disque.")                                \
    X(Settings, "Settings", "Réglages")                                                                               \
    X(Saves, "Saves", "Sauvegardes")                                                                                  \
    X(Quit, "Quit", "Quitter")                                                                                        \
    X(Back, "Back", "Retour")                                                                                         \
    X(MissingGame, "game\\ImabikisoPC.exe is missing next to the launcher.",                                          \
      "Il manque game\\ImabikisoPC.exe à côté du lanceur.")                                                           \
                                                                                                                      \
    X(SetupTitle, "Before you start", "Avant de commencer")                                                           \
    X(SetupIntro, "No part of the game is included. Everything is taken from your own disc, on this PC.",             \
      "Rien du jeu n’est fourni. Tout est pris sur votre propre disque, sur ce PC.")                                  \
    X(DiscTitle, "Your disc", "Votre disque")                                                                         \
    X(DiscAsk, "The .iso image of the Japanese PS3 disc (BLJM60042). You can drop it on this window.",                \
      "L’image .iso du disque PS3 japonais (BLJM60042). Vous pouvez la déposer sur cette fenêtre.")                   \
    X(DiscCopied, "Already copied. The image is not needed any more.", "Déjà copié. L’image n’est plus nécessaire.")   \
    X(DiscReading, "Reading the image\u2026", "Lecture de l’image\u2026")                                             \
    X(DiscFound, "Imabikis\u014d recognised, version %s", "Imabikis\u014d reconnu, version %s")                       \
    X(DecryptTitle, "Decryption", "Déchiffrement")                                                                    \
    X(DecryptAsk, "rpcs3.exe, used once to decrypt the game’s program. An already decrypted EBOOT.ELF works too.",    \
      "rpcs3.exe, utilisé une seule fois pour déchiffrer le programme du jeu. Un EBOOT.ELF déjà déchiffré convient aussi.") \
    X(DecryptRpcs3, "RPCS3 will be used once.", "RPCS3 servira une seule fois.")                                      \
    X(DecryptElf, "EBOOT.ELF recognised.", "EBOOT.ELF reconnu.")                                                      \
    X(DecryptDone, "Already done.", "Déjà fait.")                                                                     \
    X(DecryptWrongElf, "This EBOOT.ELF is not from the supported version (BLJM60042 01.00).",                         \
      "Cet EBOOT.ELF ne vient pas de la version prise en charge (BLJM60042 01.00).")                                  \
    X(FolderTitle, "Location", "Emplacement")                                                                         \
    X(SpaceOk, "%s GB needed, %s GB free.", "%s Go nécessaires, %s Go libres.")                                         \
    X(SpaceBad, "%s GB needed, only %s GB free. Choose another drive.",                                               \
      "Il faut %s Go et il n’en reste que %s. Choisissez un autre disque.")                                           \
    X(Choose, "Choose\u2026", "Choisir\u2026")                                                                        \
    X(Change, "Change\u2026", "Changer\u2026")                                                                        \
    X(Install, "Install", "Installer")                                                                                \
    X(Resume, "Resume", "Reprendre")                                                                                  \
    X(NeedDisc, "Choose your disc image first.", "Choisissez d’abord votre image disque.")                            \
    X(NeedDecrypt, "rpcs3.exe or EBOOT.ELF is still missing.", "Il manque encore rpcs3.exe ou EBOOT.ELF.")            \
    X(NeedSpace, "There is not enough free space.", "Il n’y a pas assez de place.")                                   \
                                                                                                                      \
    X(StepCheck, "Checking the disc", "Vérification du disque")                                                       \
    X(StepExtract, "Copying the game", "Copie du jeu")                                                                \
    X(StepRecheck, "Checking the files", "Contrôle des fichiers")                                                     \
    X(StepProgram, "Preparing the program", "Préparation du programme")                                               \
    X(StepLanguage, "Preparing the English text", "Préparation du texte anglais")                                     \
    X(Copied, "%s GB of %s GB", "%s Go sur %s Go")                                                                    \
    X(LeftMin, "about %d min left", "encore %d min environ")                                                          \
    X(LeftSec, "less than a minute left", "encore moins d’une minute")                                                \
    X(Pause, "Pause", "Mettre en pause")                                                                              \
    X(Pausing, "Stopping\u2026", "Arrêt en cours\u2026")                                                              \
    X(QuitTitle, "Leave during the installation?", "Quitter pendant l’installation\u00a0?")                           \
    X(QuitText, "What is already copied is kept. The installation will continue from there next time.",               \
      "Ce qui est déjà copié est conservé. L’installation reprendra à cet endroit la prochaine fois.")                \
    X(KeepInstalling, "Keep installing", "Continuer")                                                                 \
                                                                                                                      \
    X(TabDisplay, "Picture and sound", "Image et son")                                                                \
    X(TabControls, "Controls", "Commandes")                                                                           \
    X(TabFolders, "Folders", "Dossiers")                                                                              \
    X(TabInstall, "Installation", "Installation")                                                                     \
    X(Display, "Display", "Affichage")                                                                                \
    X(Windowed, "Window", "Fenêtre")                                                                                  \
    X(FullScreen, "Full screen", "Plein écran")                                                                       \
    X(VSync, "Vertical sync", "Synchronisation verticale")                                                            \
    X(VSyncHint, "Prevents tearing, may add a little delay.", "Évite les déchirures d’image, peut ajouter un léger retard.") \
    X(On, "On", "Oui")                                                                                                \
    X(Off, "Off", "Non")                                                                                              \
    X(Sound, "Sound", "Son")                                                                                          \
    X(SoundOn, "On", "Activé")                                                                                        \
    X(SoundOff, "Muted", "Coupé")                                                                                     \
    X(Subtitles, "Video subtitles", "Sous-titres des vidéos")                                                         \
    X(SubtitlesHint, "English version only.", "Version anglaise seulement.")                                          \
    X(LauncherLanguage, "Launcher language", "Langue du lanceur")                                                     \
    X(Automatic, "Automatic", "Automatique")                                                                          \
    X(Keyboard, "Keyboard", "Clavier")                                                                                \
    X(Gamepad, "Xbox controller", "Manette Xbox")                                                                     \
    X(CtlConfirm, "Confirm, next line", "Valider, ligne suivante")                                                    \
    X(CtlBack, "Back", "Retour")                                                                                      \
    X(CtlMove, "Move", "Se déplacer")                                                                                 \
    X(CtlArrows, "Arrows", "Flèches")                                                                                 \
    X(CtlDpad, "D-pad, left stick", "Croix dir., stick gauche")                                                       \
    X(CtlStart, "Start", "Start")                                                                                     \
    X(CtlSelect, "Select", "Select")                                                                                  \
    X(CtlEnter, "Enter", "Entrée")                                                                                    \
    X(CtlTab, "Tab", "Tab")                                                                                           \
    X(CtlEsc, "Esc", "Échap")                                                                                         \
    X(CtlClose, "Close the game (without saving)", "Fermer le jeu (sans sauvegarder)")                                \
    X(CtlNote, "The keyboard is ignored while a controller is connected.",                                            \
      "Le clavier est ignoré tant qu’une manette est branchée.")                                                      \
    X(FolderGame, "Installed game", "Jeu installé")                                                                   \
    X(FolderSaves, "Saves (%s)", "Sauvegardes (%s)")                                                                  \
    X(FolderLogs, "Logs", "Journaux")                                                                                 \
    X(Open, "Open", "Ouvrir")                                                                                         \
    X(DiscImage, "Disc image", "Image disque")                                                                        \
    X(DiscImageHint, "Only needed to repair or reinstall.", "Utile seulement pour réparer ou réinstaller.")           \
    X(NotChosen, "Not chosen", "Non choisie")                                                                         \
    X(Verify, "Check the files", "Contrôler les fichiers")                                                            \
    X(VerifyHint, "Reads the whole game again and replaces what is damaged. Takes a few minutes.",                    \
      "Relit tout le jeu et remplace ce qui est abîmé. Dure quelques minutes.")                                       \
    X(VerifyStart, "Start", "Lancer")                                                                                 \
    X(Version, "Launcher %s", "Lanceur %s")                                                                           \
                                                                                                                      \
    X(Retry, "Try again", "Réessayer")                                                                                \
    X(ChangeChoices, "Change my choices", "Modifier mes choix")                                                       \
    X(OpenLogs, "Open the logs", "Ouvrir les journaux")                                                               \
    X(PlayAgain, "Restart the game", "Relancer le jeu")                                                               \
    X(Minimize, "Minimise", "Réduire")                                                                                \
    X(PickDisc, "Choose the disc image", "Choisir l’image disque")                                                    \
    X(PickDecrypt, "Choose rpcs3.exe or EBOOT.ELF", "Choisir rpcs3.exe ou EBOOT.ELF")                                 \
    X(PickFolder, "Choose where to install the game", "Choisir où installer le jeu")                                  \
    X(FilterDisc, "Disc images", "Images disque")                                                                     \
    X(FilterAll, "All files", "Tous les fichiers")

enum class T {
#define X(id, en, fr) id,
    LAUNCHER_TEXT(X)
#undef X
    Count
};

// `french` selects the column.
const char* text(T id, bool french);

// What went wrong and what to do about it. `%s` in the body stands for the
// detail recorded with the error.
struct Problem {
    const char* title;
    const char* body;
    bool choices; // solved by changing the disc image, the folder...: offer that first
};
Problem problem(Err e, bool french);

} // namespace launcher
