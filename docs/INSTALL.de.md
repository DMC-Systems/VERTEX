# Installation, Entfernen und Wiederherstellung

Dies ist eine Alpha-Version, die bisher nur auf einer einzigen Konsole gestartet wurde. Nutze sie nur in einer emuMMC und behalte ein NAND-Backup.

## Welches Atmosphère?

Ein gelber Bildschirm direkt nach dem Start heißt meistens, dass Atmosphère älter ist als die Firmware. Schau zuerst im Originalsystem unter *Systemeinstellungen > Konsole* nach der Firmware.

| Firmware | Atmosphère |
| --- | --- |
| 22.5.0 | 1.11.2 oder neuer |
| 23.0.0, 23.0.1 | 1.12.0 oder neuer |
| 23.5.0 | 1.12.2 oder neuer |
| 23.6.0 | 1.12.3 oder neuer |

VERTEX 0.1.0-alpha.9 ist für Firmware bis 23.6.x gebaut und startet auf neueren Versionen nicht.

## 1. Karte vorbereiten

1. Kopiere alles von der SD-Karte auf deinen Computer. Beim Partitionieren wird die Karte formatiert.
2. Starte hekate. Falls du noch kein vollständiges Backup hast: *Tools > Backup eMMC*, dort *eMMC BOOT0 & BOOT1* und *eMMC RAW GPP*. Kopiere es auf den Computer.
3. *Tools > Partition SD Card*. Stelle den Regler *emuMMC (RAW)* mindestens auf die Größe des internen Speichers (29 GB bei der V1). Android und Linux bleiben auf 0. hekate sichert die Dateien und spielt sie zurück, aber nur bis etwa 1,2 GB. Dort muss "Your files will be backed up and restored!" stehen.
4. Zurück im Hauptmenü: *emuMMC > Create emuMMC > SD Partition*, dann die Partition wählen. Danach muss im Fenster *emuMMC* der Typ *SD Raw Partition* stehen und nicht mehr "emuMMC is disabled".
5. Starte Atmosphère über den emuMMC-Eintrag, **noch ohne VERTEX**. Unter *Systemeinstellungen > Konsole* muss die Version auf `E` enden. Starte einmal eines deiner Spiele.

Ohne Partitionieren geht es auch: Sind mehr als 30 GB frei, überspringe Schritt 3 und wähle in Schritt 4 *SD File*. Die Karte wird dann nicht formatiert, die emuMMC ist aber etwas langsamer.

Spiele auf der SD-Karte und Mods übernimmt hekate nicht in die emuMMC. Kopiere `/atmosphere/contents` aus deiner Sicherung zurück, damit Mods erhalten bleiben.

### emuMMC von Nintendo fernhalten

Die emuMMC ist eine Kopie der Konsole, samt Nintendo-Account. Atmosphère sperrt von sich aus nur die Telemetrie-Server. Kopiere `extras/atmosphere/hosts/emummc.txt` aus dem Repository nach `/atmosphere/hosts/emummc.txt`, um Nintendos Server nur in der emuMMC zu sperren. eShop, Updates und Online-Spiele gehen dort dann nicht mehr. Die Liste deckt die bekannten Server ab und ist keine Garantie. Am sichersten ist der Flugmodus.

## 2. VERTEX installieren

1. Falls es auf der Karte schon den Ordner `/atmosphere/contents/0100000000001000` gibt (uLaunch oder ein Theme), kopiere ihn auf den Computer und verschiebe ihn danach von dort weg. Es kann nur ein HOME-Menü-Ersatz aktiv sein.
2. Entpacke das Paket direkt auf die oberste Ebene der Karte. Es fügt `/vertex`, `/lib/uamrt.dnro`, `/switch/VERTEX-Recovery.nro` und `/atmosphere/contents/0100000000001000/exefs.nsp` hinzu. hekate, Atmosphère und deine Spiele bleiben unverändert. **Am Mac:** Ordner zusammenführen, nicht ersetzen. Wenn der Finder fragt, ob `atmosphere` oder `switch` ersetzt werden soll, brich ab und kopiere nur die Unterordner.
3. Starte den emuMMC-Eintrag. Nach dem Atmosphère-Logo erscheint die VERTEX-Startanimation.

## 3. VERTEX abschalten

Jeder dieser Wege bringt das originale HOME-Menü zurück:

- **L + Minus gedrückt halten**, ab dem Atmosphère-Logo, bis die Konsole neu startet.
- In VERTEX: *Ausschalten > Original-HOME-Menü*.
- Automatisch nach drei fehlgeschlagenen Starts hintereinander.
- Am Computer oder mit hekate über *Tools > USB Tools > SD Card*: `/atmosphere/contents/0100000000001000/exefs.nsp` in `exefs.nsp.vertex-off` umbenennen.

Wieder einschalten kannst du es mit *VERTEX Recovery* im Homebrew-Menü oder indem du die Datei zurück umbenennst.

### Wenn VERTEX gar nicht startet

Schwarzer Bildschirm oder Atmosphère-Fehler vor der Animation: Halte die Power-Taste 12 Sekunden, starte hekate, verbinde USB und benenne die Datei wie oben um. Die sysMMC ist zu keinem Zeitpunkt betroffen.

## 4. VERTEX entfernen

Entferne `/atmosphere/contents/0100000000001000/exefs.nsp` (und `exefs.nsp.vertex-off`), `/switch/VERTEX-Recovery.nro`, `/lib/uamrt.dnro` und `/vertex`. **In `/vertex` liegen deine ROMs und Emulator-Spielstände.** Sichere vorher `/vertex/games` und `/vertex/saves`. Die eigenständigen Emulatoren speichern in `/switch/cemu`, `/switch/dekopon`, `/switch/nezumiiruka`, `/switch/yabasanshiro` und `/switch/yadokari`. Hast du vorher einen anderen Ordner weggeschoben, lege ihn zurück.

## 5. VERTEX aktualisieren

Auf der Konsole (ab alpha.4): *Store > Updates* zeigt eine neue Version mit ihren Neuerungen und installiert sie per Knopfdruck. Das Paket kommt von GitHub, wenn es dort einen öffentlichen Release gibt, oder von deinem PC: Starte unter *Store > Spiele installieren* den Server und lade das ZIP im Browser hoch. VERTEX prüft jede Datei, startet neu und kehrt von selbst zur vorherigen Version zurück, wenn die neue dreimal nicht startet.

Mit dem Kartenleser: Entpacke das neue Paket über das alte. Spiele, Spielstände und Einstellungen sind nicht im Paket und bleiben erhalten. VERTEX aktualisiert niemals Horizon OS, Atmosphère oder hekate.

## 6. BIOS-Dateien und Emulatoren

VERTEX enthält keine BIOS-Dateien. Nimm Dateien von deinen eigenen Geräten und schicke sie wie ein Spiel über die VERTEX-Store-Seite. VERTEX legt sie an die richtige Stelle.

| System | Datei | Nötig? |
| --- | --- | --- |
| PlayStation 2 | das BIOS deiner PS2, Dateiname egal (4 MB) | ja |
| Saturn | `mpr-17933.bin` oder `sega_101.bin` | ja |
| Neo Geo | `neogeo.zip` | ja |
| Dreamcast | `dc_boot.bin`, `dc_flash.bin` | freiwillig |
| PlayStation, Mega-CD, PC Engine CD, FDS | steht auf der Spielseite in VERTEX | teilweise |
| Wii U | `/switch/cemu/keys.txt`, nur für verschlüsselte WUD/WUX-Abbilder | nicht für WUA und entpackte Spiele |

- **N64, DS, PSP, Dreamcast, Arcade, Neo Geo, 3DS, GameCube, Wii, Wii U, PS2 und Saturn** brauchen mehr Arbeitsspeicher, als ein HOME-Menü-Programm bekommt. VERTEX startet sie im Prozess eines installierten Switch-Spiels, wenn Horizon eins starten lässt. Das Spiel, seine Spielstände und seine Mods werden dabei nicht verändert. Ohne ein solches Spiel laufen sie als Applet mit demselben Arbeitsspeicher. Die HOME-Taste beendet den Emulator dann, statt ihn zu pausieren. Speichere also vorher im Emulator.
- Arcade- und Neo-Geo-Spiele müssen ZIP-Sets für ein aktuelles FinalBurn Neo sein und ihren originalen Dateinamen behalten.
- 3DS-Spiele müssen entschlüsselte `.3ds`- oder `.cci`-Dateien sein. Verschlüsselte Dateien und `.cia` werden abgelehnt.
- Spiele dürfen in einer `.zip` oder `.7z` mit einem Spiel darin liegen. VERTEX entpackt sie, wenn der Emulator das nicht kann. `.rar`-Archive und Discs aus mehreren Dateien musst du am PC entpacken.
- 3DS, GameCube, Wii, Wii U, PS2 und Saturn laufen in eigenen Emulatoren. Deren Einstellungen und Spielstände liegen in `/switch/<Emulator>` und gelten für alle Profile.

## 7. Problem melden

Schicke den Ordner `/vertex/state` (Bildzeiten, Grund der letzten Abschaltung, Fehler), die Dateien `/vertex/system/*.log` und nach einem Atmosphère-Fehler die neueste Datei aus `/atmosphere/crash_reports` oder `/atmosphere/fatal_reports`. Die Berichte können Daten deiner Konsole enthalten, stelle sie also nicht öffentlich ins Netz.
