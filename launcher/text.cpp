#include "text.hpp"

namespace launcher {

const char* text(T id, bool french) {
    static const char* const table[][2] = {
#define X(id, en, fr) {en, fr},
        LAUNCHER_TEXT(X)
#undef X
    };
    return table[(int)id][french ? 1 : 0];
}

Problem problem(Err e, bool fr) {
    const auto pick = [fr](bool choices, const char* titleEn, const char* titleFr, const char* bodyEn, const char* bodyFr) {
        return fr ? Problem{titleFr, bodyFr, choices} : Problem{titleEn, bodyEn, choices};
    };
    switch (e) {
    case Err::Cancelled:
        return pick(false, "Installation paused", "Installation en pause",
                    "What is already copied is kept. The installation continues from there.",
                    "Ce qui est déjà copié est conservé. L’installation reprendra à cet endroit.");
    case Err::NoIso:
        return pick(true, "The disc image is missing", "L’image disque est introuvable",
                    "Choose the .iso image of your copy. If you moved the file, show the launcher where it is now.",
                    "Choisissez l’image .iso de votre exemplaire. Si vous avez déplacé le fichier, indiquez où il se trouve.");
    case Err::NotADisc:
        return pick(true, "This is not a PS3 disc image", "Ce n’est pas une image de disque PS3",
                    "The launcher needs the complete .iso of the game, not an archive or a part of it.",
                    "Il faut l’image .iso complète du jeu, pas une archive ni un morceau du disque.");
    case Err::Encrypted:
        return pick(true, "This image is still encrypted", "Cette image est encore chiffrée",
                    "The launcher needs a decrypted disc image, the kind RPCS3 can start.",
                    "Il faut une image disque déchiffrée, comme celles que RPCS3 sait lancer.");
    case Err::WrongDisc:
        return pick(true, "This is another disc", "Ce n’est pas le bon disque",
                    "The image contains %s. Only the original Japanese release works: BLJM60042, version 01.00.",
                    "L’image contient %s. Seule l’édition japonaise d’origine fonctionne\u00a0: BLJM60042, version 01.00.");
    case Err::AlteredDisc:
        return pick(true, "This copy differs from the original", "Cette copie diffère de l’original",
                    "It is the right game, but the image is damaged, patched or from another edition. Use an untouched image of the original disc (version 01.00).",
                    "C’est le bon jeu, mais l’image est abîmée, modifiée ou vient d’une autre édition. Il faut une image intacte du disque d’origine (version 01.00).");
    case Err::NoTool:
        return pick(false, "Part of the launcher is missing", "Il manque un morceau du lanceur",
                    "imbk.exe should be next to the launcher. Extract the launcher’s archive again; if the file disappears, "
                    "look in your antivirus quarantine.",
                    "imbk.exe devrait se trouver à côté du lanceur. Extrayez de nouveau l’archive du lanceur\u00a0; si le fichier "
                    "disparaît, regardez dans la quarantaine de l’antivirus.");
    case Err::Settings:
        return pick(false, "The settings cannot be saved", "Impossible d’enregistrer les réglages",
                    "Windows does not let the launcher write in its own folder, %s. Close it, move that folder outside Program Files for example, and start again.",
                    "Windows empêche le lanceur d’écrire dans son propre dossier, %s. Fermez-le, déplacez ce dossier, hors de Program Files par exemple, puis recommencez.");
    case Err::OtherFolder:
        return pick(true, "This folder holds something else", "Ce dossier contient autre chose",
                    "%s is not an Imabikis\u014d installation, and the launcher will not mix its files with yours. Choose an empty folder.",
                    "%s n’est pas une installation d’Imabikis\u014d, et le lanceur ne mêlera pas ses fichiers aux vôtres. Choisissez un dossier vide.");
    case Err::NotWritable:
        return pick(true, "The launcher cannot write there", "Impossible d’écrire à cet endroit",
                    "Windows refuses access to %s. Choose another folder, outside Program Files for example.",
                    "Windows refuse l’accès à %s. Choisissez un autre dossier, hors de Program Files par exemple.");
    case Err::NoSpace:
        return pick(true, "Not enough free space", "Il n’y a plus assez de place",
                    "%s GB are needed and only %s GB are free. Free some space or choose another drive. What is already copied is kept.",
                    "Il faut %s Go et il n’en reste que %s. Libérez de la place ou choisissez un autre disque. Ce qui est déjà copié est conservé.");
    case Err::NotNtfs:
        return pick(true, "This drive cannot hold the English text", "Ce disque ne convient pas au texte anglais",
                    "The translation relies on links that only NTFS drives support. Install on an NTFS drive, or play in Japanese.",
                    "La traduction utilise des liens que seuls les disques NTFS permettent. Installez le jeu sur un disque NTFS, ou jouez en japonais.");
    case Err::Busy:
        return pick(false, "The game folder is in use", "Le dossier du jeu est déjà utilisé",
                    "The game or another launcher is using it. Close it, then try again.",
                    "Le jeu ou un autre lanceur s’en sert. Fermez-le, puis réessayez.");
    case Err::Locked:
        return pick(false, "A game file is still open", "Un fichier du jeu est encore ouvert",
                    "Another program is using %s. Close it, then try again.",
                    "Un autre programme utilise %s. Fermez-le, puis réessayez.");
    case Err::Extract:
        return pick(false, "The copy stopped", "La copie s’est arrêtée",
                    "Check that the disc image and the game folder are still reachable. The copy will continue where it stopped.",
                    "Vérifiez que l’image disque et le dossier du jeu sont toujours accessibles. La copie reprendra où elle s’est arrêtée.");
    case Err::NoDecrypter:
        return pick(true, "rpcs3.exe is missing", "rpcs3.exe est introuvable",
                    "It is used once to decrypt the game’s program. Show the launcher where it is, or choose an EBOOT.ELF that is already decrypted.",
                    "Il sert une seule fois, à déchiffrer le programme du jeu. Indiquez où il se trouve, ou choisissez un EBOOT.ELF déjà déchiffré.");
    case Err::DecryptTimeout:
        return pick(false, "RPCS3 does not answer", "RPCS3 ne répond pas",
                    "Start RPCS3 once by hand and close any window it shows, then try again.",
                    "Lancez RPCS3 une fois vous-même et fermez les fenêtres qu’il affiche, puis réessayez.");
    case Err::DecryptFailed:
        return pick(true, "RPCS3 could not decrypt the program", "RPCS3 n’a pas pu déchiffrer le programme",
                    "Update RPCS3 and check that its firmware is installed, or choose an EBOOT.ELF that is already decrypted.",
                    "Mettez RPCS3 à jour et vérifiez que son firmware est installé, ou choisissez un EBOOT.ELF déjà déchiffré.");
    case Err::WrongElf:
        return pick(true, "This program is from another version", "Ce programme vient d’une autre version",
                    "%s does not match BLJM60042, version 01.00.", "%s ne correspond pas à BLJM60042, version 01.00.");
    case Err::LangFiles:
        return pick(false, "The translation is damaged", "La traduction est abîmée",
                    "Problem with %s. Extract the launcher’s archive again.",
                    "Problème avec %s. Extrayez de nouveau l’archive du lanceur.");
    case Err::Patch:
        return pick(false, "The translation could not be applied", "La traduction n’a pas pu être appliquée",
                    "The details are in the logs. In the meantime the game works in Japanese.",
                    "Les détails sont dans les journaux. En attendant, le jeu fonctionne en japonais.");
    case Err::NotInstalled:
        return pick(true, "The game is not completely installed", "Le jeu n’est pas entièrement installé",
                    "Some files are missing. Start the installation again: only those will be copied.",
                    "Des fichiers manquent. Relancez l’installation\u00a0: seuls ceux-là seront copiés.");
    case Err::NoGameExe:
        return pick(false, "The port itself is missing", "Il manque le portage",
                    "game\\ImabikisoPC.exe should be next to the launcher. If it disappeared, look in your antivirus quarantine.",
                    "game\\ImabikisoPC.exe devrait se trouver à côté du lanceur. S’il a disparu, regardez dans la quarantaine de l’antivirus.");
    case Err::GameStart:
        return pick(false, "The game did not start", "Le jeu n’a pas démarré",
                    "Windows refused to start it (error %s).", "Windows a refusé de le lancer (erreur %s).");
    case Err::GameCrash:
        return pick(false, "The game stopped unexpectedly", "Le jeu s’est arrêté brutalement",
                    "Your saves are in their usual folder. The logs may tell why (code %s).",
                    "Vos sauvegardes sont toujours dans leur dossier. Les journaux en diront peut-être plus (code %s).");
    default:
        return pick(false, "Something went wrong", "Un problème est survenu",
                    "The details are in the logs.", "Les détails sont dans les journaux.");
    }
}

} // namespace launcher
