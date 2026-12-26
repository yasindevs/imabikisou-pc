// Every sentence of the interface, in English and French.
// \u00a0 is a no-break space (French spacing before ? ! : ;).
#pragma once

#include "installer.hpp"

namespace launcher {

#define LAUNCHER_TEXT(X)                                                                                              \
    X(Tagline, "Fan-made, unofficial PC version",                                                                     \
      "Version PC non officielle, faite par des fans")                                                                \
    X(Play, "Play", "Jouer")                                                                                          \
    X(Running, "Game running", "Jeu en cours")                                                                        \
    X(Preparing, "Preparing\u2026", "Préparation\u2026")                                                              \
    X(GameText, "Game text", "Texte du jeu")                                                                          \
    X(French, "French", "Français")                                                                                  \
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
    X(Installed, "Installed. The disc image is only needed again for a repair: you can put it away.",                 \
      "Installation terminée. L’image disque ne resservira que pour une réparation\u00a0: vous pouvez la ranger.")    \
                                                                                                                      \
    X(SetupTitle, "Install the game",                                                                                 \
      "Installer le jeu")                                                                                             \
    X(SetupIntro, "All you need is your own disc, as a decrypted .iso image. Everything else happens by itself.",     \
      "Il suffit de votre propre disque, en image .iso déchiffrée. Le reste se fait tout seul.")                      \
    X(DiscTitle, "Your disc", "Votre disque")                                                                         \
    X(DiscAsk, "Drop the .iso on this window, or choose it. Japanese PS3 disc, BLJM60042.",                           \
      "Déposez le fichier .iso sur cette fenêtre, ou choisissez-le. Disque PS3 japonais, BLJM60042.")                 \
    X(DiscCopied, "Already copied. The image is not needed any more.", "Déjà copié. L’image n’est plus nécessaire.")   \
    X(DiscReading, "Reading the image\u2026", "Lecture de l’image\u2026")                                             \
    X(DiscFound, "Imabikis\u014d recognised, version %s", "Imabikis\u014d reconnu, version %s")                       \
    X(DecryptTitle, "RPCS3",                                                                                          \
      "RPCS3")                                                                                                        \
    X(DecryptAsk, "The game’s program must be decrypted once. For that, the launcher downloads RPCS3 %s, the PS3 emulator, from its official page (github.com/RPCS3, %s\u00a0MB), then deletes it.", \
      "Le programme du jeu doit être déchiffré une fois. Pour cela, le lanceur télécharge RPCS3 %s, l’émulateur PS3, sur sa page officielle (github.com/RPCS3, %s\u00a0Mo), puis le supprime.") \
    X(DecryptOwn, "Use my own copy\u2026",                                                                            \
      "Utiliser le mien\u2026")                                                                                       \
    X(DecryptFetch, "Download it instead",                                                                            \
      "Le télécharger plutôt")                                                                                        \
    X(DecryptRpcs3, "Your RPCS3 will be used once.",                                                                  \
      "Votre RPCS3 servira une seule fois.")                                                                          \
    X(DecryptElf, "EBOOT.ELF recognised.", "EBOOT.ELF reconnu.")                                                      \
    X(DecryptDone, "Already done.", "Déjà fait.")                                                                     \
    X(DecryptWrongElf, "This EBOOT.ELF is not from the supported version (BLJM60042 01.00).",                         \
      "Cet EBOOT.ELF ne vient pas de la version prise en charge (BLJM60042 01.00).")                                  \
    X(FolderTitle, "Location", "Emplacement")                                                                         \
    X(SpaceOk, "%s GB needed, %s GB free.", "%s Go nécessaires, %s Go libres.")                                         \
    X(SpaceBad, "%s GB needed, only %s GB free. Choose another drive.",                                               \
      "Il faut %s Go et il n’en reste que %s. Choisissez un autre disque.")                                           \
    X(NtfsBad, "This drive is not in NTFS format. Choose another drive of this PC.",                                  \
      "Ce disque n’est pas au format NTFS. Choisissez un autre disque de ce PC.")                                     \
    X(Choose, "Choose\u2026", "Choisir\u2026")                                                                        \
    X(Change, "Change\u2026", "Changer\u2026")                                                                        \
    X(Install, "Install", "Installer")                                                                                \
    X(Resume, "Resume", "Reprendre")                                                                                  \
    X(NeedDisc, "Choose your disc image first.", "Choisissez d’abord votre image disque.")                            \
    X(NeedDecrypt, "The EBOOT.ELF you chose does not fit.",                                                           \
      "L’EBOOT.ELF choisi ne convient pas.")                                                                          \
    X(NeedSpace, "There is not enough free space.", "Il n’y a pas assez de place.")                                   \
    X(NeedNtfs, "The game needs an NTFS drive.",                                                                      \
      "Le jeu a besoin d’un disque NTFS.")                                                                            \
                                                                                                                      \
    X(StepCheck, "Checking the disc", "Vérification du disque")                                                       \
    X(StepFetch, "Downloading RPCS3",                                                                                 \
      "Téléchargement de RPCS3")                                                                                      \
    X(FetchFrom, "Official build, from github.com/RPCS3",                                                             \
      "Version officielle, depuis github.com/RPCS3")                                                                  \
    X(FetchOnce, "Used once, then deleted.",                                                                          \
      "Utilisé une fois, puis supprimé.")                                                                             \
    X(StepExtract, "Copying the game", "Copie du jeu")                                                                \
    X(StepRecheck, "Checking the files", "Contrôle des fichiers")                                                     \
    X(StepProgram, "Preparing the program", "Préparation du programme")                                               \
    X(StepLanguage, "Preparing the translation", "Préparation de la traduction")                                      \
    X(Copied, "%s GB of %s GB", "%s Go sur %s Go")                                                                    \
    X(Megabytes, "%s MB of %s MB",                                                                                    \
      "%s Mo sur %s Mo")                                                                                              \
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
    X(TabGeneral, "General", "Général")                                                                               \
    X(WindowSize, "Window size", "Taille de la fenêtre")                                                              \
    X(Volume, "Volume", "Volume")                                                                                     \
    X(InGame, "These settings can also be changed in the game.", "Ces réglages sont aussi disponibles dans le jeu.")  \
    X(DiscordHint, "Shows on your Discord profile that you are playing, without story details.", "Votre profil Discord indique que vous jouez, sans détail sur l’histoire.")\
    X(DiscordGame, "This can also be changed in the game.", "Ce réglage est aussi disponible dans le jeu.")           \
    X(Mouse, "Mouse", "Souris")                                                                                       \
    X(LeftClick, "Left click", "Clic gauche")                                                                         \
    X(RightClick, "Right click", "Clic droit")                                                                        \
    X(Wheel, "Wheel", "Molette")                                                                                      \
    X(WheelUp, "Wheel up", "Molette vers le haut")                                                                    \
    X(FullKeys, "F11, Alt+Enter", "F11, Alt+Entrée")                                                                  \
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
    X(SubtitlesHint, "Translated versions only.", "Versions traduites seulement.")                                   \
    X(LauncherLanguage, "Launcher language", "Langue du lanceur")                                                     \
    X(Automatic, "Automatic", "Automatique")                                                                          \
    X(Keyboard, "Keyboard", "Clavier")                                                                                \
    X(ConfirmWith, "Confirm with", "Valider avec")                                                                    \
    X(ConfirmHint, "On controllers.", "Sur les manettes.")                                                            \
    X(CrossA, "Cross / A", "Croix / A")                                                                               \
    X(CircleB, "Circle / B", "Rond / B")                                                                              \
    X(CtlConfirm, "Confirm, next line", "Valider, ligne suivante")                                                    \
    X(CtlBack, "Back", "Retour")                                                                                      \
    X(CtlMove, "Move in menus", "Parcourir les menus")                                                                \
    X(CtlArrows, "Arrows", "Flèches")                                                                                 \
    X(CtlDpad, "D-pad", "Croix dir.")                                                                                 \
    X(CtlMenu, "Story menu", "Menu du récit")                                                                         \
    X(CtlSettings, "Settings", "Réglages")                                                                            \
    X(CtlDefaults, "Default settings", "Réglages d’origine")                                                          \
    X(CtlHistory, "Story text history", "Historique du récit")                                                        \
    X(CtlUp, "Up", "Haut")                                                                                            \
    X(CtlOther, "Other buttons", "Autres boutons")                                                                    \
    X(CtlEnter, "Enter", "Entrée")                                                                                    \
    X(CtlEsc, "Esc", "Échap")                                                                                         \
    X(CtlClose, "Quit the game", "Quitter le jeu")                                                                    \
    X(CtlNote, "The left stick also moves through menus. The game shows buttons for the last device used.",           \
      "Le stick gauche permet aussi de parcourir les menus. Le jeu affiche les boutons du dernier appareil utilisé.")                      \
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
    X(Updates, "Updates", "Mises à jour")                                                                             \
    X(UpdateHave, "You have %s.", "Vous avez la %s.")                                                                 \
    X(UpdateLatest, "You have %s, the latest version.", "Vous avez la %s, la version la plus récente.")               \
    X(UpdateReady, "New version: %s. You have %s.",                                                                    \
      "Nouvelle version\u00a0: %s. Vous avez la %s.")                                                                \
    X(UpdateChecking, "Looking for a new version\u2026", "Recherche d’une nouvelle version\u2026")                  \
    X(UpdateUnreachable, "GitHub did not answer. Try again later.", "GitHub ne répond pas. Réessayez plus tard.")     \
    X(UpdateCheck, "Check now", "Rechercher")                                                                         \
    X(UpdateNow, "Update", "Mettre à jour")                                                                           \
    X(UpdateTo, "Update to %s", "Mettre à jour\u00a0: %s")                                                           \
    X(UpdateRunning, "Updating\u2026 %s\u00a0%", "Mise à jour\u2026 %s\u00a0%")                                   \
    X(UpdateDone, "Updated: %s.", "Mise à jour terminée\u00a0: %s.")                                                 \
    X(UpdateStart, "Look for updates at the start", "Chercher les mises à jour au démarrage")                         \
    X(UpdateStartHint, "Asks GitHub for the latest version. Nothing is installed without your click.",                \
      "Demande à GitHub la dernière version. Rien ne s’installe sans votre clic.")                                    \
    X(Cancel, "Cancel", "Annuler")                                                                                    \
                                                                                                                      \
    X(Retry, "Try again", "Réessayer")                                                                                \
    X(ChangeChoices, "Change my choices", "Modifier mes choix")                                                       \
    X(ChooseDecrypter, "Choose my own rpcs3.exe or EBOOT.ELF",                                                        \
      "Choisir mon rpcs3.exe ou un EBOOT.ELF")                                                                        \
    X(GetRuntime, "Download it from microsoft.com", "Le télécharger sur microsoft.com")                               \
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
