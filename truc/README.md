# Venice ESP

Externe, lecture seule, sans driver, sans injection.
Build cible : 43.11 — offsets a mettre a jour apres chaque patch.

## Build

1. Installer MinGW-w64 (ou WinLibs) et l'ajouter au PATH.
2. Double-clic sur `build.bat`.
3. Resultat : `fn_esp.exe` + `keygen.exe`.

## Utilisation

1. Lancer Fortnite, passer en **Fenetre sans bordure** (obligatoire : l'overlay
   ne s'affiche pas en plein ecran exclusif).
2. Lancer `fn_esp.exe` (UAC demande : oui, l'acces memoire l'exige).
3. Coller une cle, ou cliquer `Essai 2 h` une seule fois par machine.
4. `INSERT` ouvre/ferme le menu. `SUPPR` ferme tout.

## Cles

    keygen.exe --hwid              -> identifiant de cette machine
    keygen.exe 30 1                -> 30 jours, cle non liee
    keygen.exe 30 1 1A2B3C4D       -> 30 jours, liee a cette machine
    keygen.exe 0 3                 -> illimite, tier 3
    keygen.exe 7 1 1A2B3C4D 10     -> 10 cles de 7 jours

Le HWID du client s'affiche dans l'onglet INFOS (bouton copier).
La cle est stockee dans `%LOCALAPPDATA%\VeniceESP`, elle se relance toute seule.

## Notes

- L'overlay est un simple `WS_EX_LAYERED` + colorkey, click-through hors menu.
- Aucune ecriture dans le jeu : `PROCESS_VM_READ` uniquement.
- Le monde est resolu par `gEngine -> GameViewport -> World`, avec repli sur le
  slot chiffre puis sur un scan du tas : ca survit a la plupart des patchs.
- Rien n'est jamais 100 % indetectable. Teste en pubs avant de jouer de l'argent.