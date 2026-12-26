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
                    "Choose the complete .iso of the game. If you have a .zip, .rar or .7z file, extract it first.",
                    "Choisissez l’image .iso complète du jeu. Si vous avez un fichier .zip, .rar ou .7z, extrayez-le d’abord.");
    case Err::Encrypted:
        return pick(true, "This image is still encrypted", "Cette image est encore chiffrée",
                    "Its files cannot be read. Make a decrypted image of your disc, the kind RPCS3 can start: the RPCS3 quickstart guide explains how.",
                    "Ses fichiers sont illisibles. Il faut une image déchiffrée de votre disque, comme celles que RPCS3 sait lancer\u00a0: le guide de démarrage de RPCS3 explique comment la faire.");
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
        return pick(true, "This drive does not suit the game", "Ce disque ne convient pas au jeu",
                    "%s is not in NTFS format, which the game needs. Choose a folder on another drive of this PC: Windows formats its own in NTFS.",
                    "%s n’est pas au format NTFS, nécessaire au jeu. Choisissez un dossier sur un autre disque de ce PC\u00a0: celui de Windows est en NTFS.");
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
    case Err::OldWindows:
        return pick(false, "This Windows is too old", "Ce Windows est trop ancien",
                    "The game needs 64-bit Windows 10 (version 1903 or later) or Windows 11. Run Windows Update, then try again.",
                    "Le jeu demande Windows 10 64 bits (version 1903 ou plus récente) ou Windows 11. Lancez Windows Update, puis réessayez.");
    case Err::OldProcessor:
        return pick(false, "This processor cannot run the game", "Ce processeur ne peut pas lancer le jeu",
                    "The game needs a processor with AVX2: Intel Core from 2013 on, AMD Ryzen. No setting can replace it. On a virtual machine, give it the processor of the host.",
                    "Le jeu demande un processeur avec AVX2\u00a0: Intel Core depuis 2013, AMD Ryzen. Aucun réglage ne peut le remplacer. Dans une machine virtuelle, donnez-lui le processeur de l’hôte.");
    case Err::NoGraphics:
        return pick(false, "No DirectX 12 graphics card found", "Aucune carte graphique DirectX 12",
                    "Install the latest driver from the maker of your card (NVIDIA, AMD or Intel), restart the PC, then try again. Cards from before 2012 are often too old.",
                    "Installez le dernier pilote du fabricant de votre carte (NVIDIA, AMD ou Intel), redémarrez le PC, puis réessayez. Les cartes d’avant 2012 sont souvent trop anciennes.");
    case Err::NotUnzipped:
        return pick(false, "Extract the zip file first", "Extrayez d’abord le fichier zip",
                    "The launcher was opened from inside the zip. Close it, right-click the zip, choose Extract All, then start the launcher from the new folder.",
                    "Le lanceur a été ouvert depuis l’intérieur du zip. Fermez-le, faites un clic droit sur le zip, choisissez Extraire tout, puis lancez-le depuis le nouveau dossier.");
    case Err::NoRuntime:
        return pick(false, "A Microsoft component is missing", "Il manque un composant de Microsoft",
                    "RPCS3 needs the Visual C++ runtime, which many games install. Get it from Microsoft (free, one file), run it, then try again.",
                    "RPCS3 a besoin du composant Visual C++, que beaucoup de jeux installent. Téléchargez-le chez Microsoft (gratuit, un seul fichier), lancez-le, puis réessayez.");
    case Err::NoVulkan:
        return pick(false, "The graphics driver is incomplete", "Le pilote graphique est incomplet",
                    "RPCS3 needs Vulkan, which comes with the driver. Install the latest one from the maker of your card (NVIDIA, AMD or Intel), then try again.",
                    "RPCS3 a besoin de Vulkan, fourni avec le pilote. Installez le dernier du fabricant de votre carte (NVIDIA, AMD ou Intel), puis réessayez.");
    case Err::Download:
        return pick(false, "RPCS3 could not be downloaded", "RPCS3 n’a pas pu être téléchargé",
                    "Check the internet connection, and that nothing blocks github.com, then try again. Without internet, choose an rpcs3.exe or an already decrypted EBOOT.ELF yourself.",
                    "Vérifiez la connexion internet, et que rien ne bloque github.com, puis réessayez. Sans internet, choisissez vous-même un rpcs3.exe ou un EBOOT.ELF déjà déchiffré.");
    case Err::DownloadAltered:
        return pick(false, "The download is not the right file", "Le fichier téléchargé n’est pas le bon",
                    "It differs from the official RPCS3 build, so it was thrown away without being used. Something on the network may have changed it: try again, or from another connection.",
                    "Il diffère de la version officielle de RPCS3\u00a0: il a été jeté sans être utilisé. Le réseau l’a peut-être modifié. Réessayez, ou essayez depuis une autre connexion.");
    case Err::UpdateDownload:
        return pick(false, "The new version could not be downloaded", "La nouvelle version n’a pas pu être téléchargée",
                    "Nothing was changed. Check the internet connection, and that nothing blocks github.com, then try again.",
                    "Rien n’a été modifié. Vérifiez la connexion internet, et que rien ne bloque github.com, puis réessayez.");
    case Err::UpdateFiles:
        return pick(false, "The new version could not be put in place", "La nouvelle version n’a pas pu être mise en place",
                    "Windows does not let %s be replaced. Your version was kept. Close what may be using it, or look in your antivirus, then try again.",
                    "Windows empêche de remplacer %s. Votre version a été conservée. Fermez ce qui peut s’en servir, ou regardez dans votre antivirus, puis réessayez.");
    case Err::Unpack:
        return pick(false, "RPCS3 could not be unpacked", "RPCS3 n’a pas pu être extrait",
                    "An antivirus may have blocked it: look in its quarantine, then try again. You can also choose your own rpcs3.exe.",
                    "Un antivirus l’a peut-être bloqué\u00a0: regardez dans sa quarantaine, puis réessayez. Vous pouvez aussi choisir votre propre rpcs3.exe.");
    case Err::DecryptTimeout:
        return pick(false, "RPCS3 does not answer", "RPCS3 ne répond pas",
                    "Try again. If you chose your own RPCS3, start it once by hand and close any window it shows, or let the launcher download it.",
                    "Réessayez. Si vous avez choisi votre propre RPCS3, lancez-le une fois et fermez les fenêtres qu’il affiche, ou laissez le lanceur le télécharger.");
    case Err::DecryptFailed:
        return pick(false, "RPCS3 could not decrypt the program", "RPCS3 n’a pas pu déchiffrer le programme",
                    "An antivirus may have blocked it, or the graphics driver is missing: check both, then try again (code %s). You can also choose your own rpcs3.exe.",
                    "Un antivirus l’a peut-être bloqué, ou le pilote graphique manque\u00a0: vérifiez les deux, puis réessayez (code %s). Vous pouvez aussi choisir votre propre rpcs3.exe.");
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
