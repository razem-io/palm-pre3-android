# HP Pre 3 mit webOS 2.2.4

Das Ziel ist ein reversibler Android-Test. Der erste Versuch verwendet Android 2.3.3. Die wichtigsten Originale sind die Apps, deren Zustand und die Möglichkeit, zum jetzigen webOS zurückzukehren.

## Sicherung

Das getestete Gerät meldet sich als 0830:8052, Nova-WR-Mantaray, ARMv7, Board Rib, Kernel 2.6.32.9-palm-rib. Die folgenden Werkzeuge sind für dieses Layout mit 15.515.648 Sektoren à 512 Byte ausgelegt. Ein anderes Modell erfordert eine neue Prüfung.

Die Sicherungen bleiben lokal in `backups/`. Das Verzeichnis ist aus Git ausgeschlossen und nur für den lokalen Benutzer zugänglich. Die Dateien sind nicht separat verschlüsselt. Sie können Anmeldedaten, persönliche Daten und gerätespezifische Schlüssel enthalten. Keine Sicherung und keine App-Datei ins Repository oder in einen öffentlichen Fehlerbericht kopieren.

1. `tools/usb` und `tools/probe` prüfen die Verbindung. Für die eigentliche Sicherung den einmaligen Dienst `out/novacomd -A -L` in einem separaten Terminal im Vordergrund laufen lassen. Nur ein webOS-Gerät anschließen.
2. `tools/pre3-backup` legt eine neue Sicherung an. Die Option `--apps-only` überspringt das gesamte Blockgerät. Während der Übertragung das Telefon verbunden lassen und nicht benutzen. Nach Abschluss den eigenen temporären Dienst beenden.
3. `tools/pre3-audit VERZEICHNIS` prüft die drei Archive und liest die einzelnen App-Dateien in einem temporären Verzeichnis zurück. `tools/pre3-gallery VERZEICHNIS` erzeugt die lokale Galerie. `tools/pre3-rehearse VERZEICHNIS` rekonstruiert das kombinierte HP-Image im Arbeitsspeicher und vergleicht es vollständig mit dem Original.
4. `tools/pre3-image-audit PFAD_ZU_mmcblk0.img VERZEICHNIS` prüft das Rohabbild und liest Boot-Dateien und die Systemkennung über debugfs in einem isolierten Docker-Container zurück. Dafür wird das Image aus Dockerfile.gingerbread benötigt.

| Datei | Inhalt und Grenzen |
|---|---|
| apps.tar | Entschlüsselte Dateien aus /media/cryptofs/apps und /media/cryptofs/data sowie /media/internal/.app-storage. Enthält Dienste und Paketdateien. Kein Satz signierter Original-IPKs. |
| state.tar | Datenbanken, Einstellungen und Dateicache aus /var. Während des Betriebs gelesen. Datenbanken können offene Transaktionen enthalten. |
| boot.tar | /boot einschließlich update-uimage, Kernelmodule, System-Apps und Dienste. |
| mmcblk0.img | Live-Abbild des zugänglichen eMMC-Benutzerbereichs mit Partitionstabelle und LVM. Keine atomare Momentaufnahme und kein Abbild gesonderter Hardware-Bootbereiche. |
| Apps.html und Apps.csv | Privater Katalog der App-Manifeste mit Versionen. |

## Wiederherstellung

Erst die Prüfsummen in jedem Sicherungsverzeichnis mit `shasum -a 256 -c SHA256SUMS` kontrollieren und nur mit einer Arbeitskopie experimentieren. Vor einer Änderung an persistenten Partitionen eine zweite Kopie auf einem unabhängigen Datenträger und einen vom installierten System unabhängigen Startweg prüfen. Das bestehende Live-Abbild bleibt unverändert. Dateisystemreparaturen gehören ausschließlich auf eine Kopie.

Für einzelne Apps zuerst Verzeichnis, Paket, Dienste, Rechte und zugehörige Daten in einer isolierten Umgebung abgleichen. Dateien der verschlüsselten und entschlüsselten Ansichten nicht mischen. Die Anmeldung an abgeschalteten Diensten, Lizenzen und die tatsächliche Neuinstallation sind durch eine Dateisicherung nicht garantiert.

`tools/pre3-doctor` lädt den [webOS Doctor für Pre 3 WR 2.2.4](https://archive.org/details/webOSDoctors) und prüft die Archivprüfsumme sowie die ZIP-Struktur. Es startet keine Java-Anwendung. `tools/pre3-match VERZEICHNIS` vergleicht Build-Kennung, boot.bin, Kernel und Kernel-Konfiguration im Paket mit der Gerätesicherung. Das Paket ist ein Werkswiederherstellungsweg und kann Daten löschen. Es stellt die individuellen Apps und Einstellungen nicht wieder her. Eine Wiederherstellung am Gerät wurde nicht durchgeführt.

## Offline-Entwicklung

```sh
tools/fetch pre3.lock
mkdir -p out/pre3
tar -xOf "$APP_BACKUP/boot.tar" boot/config-2.6.32.9-palm-rib >out/pre3/config
tools/pre3-kernel
tools/pre3-android
tools/guest-dex
tools/guest-build
tools/pre3-emulate
```

APP_BACKUP bezeichnet den lokalen Ordner mit den drei TAR-Dateien. Die Tools nutzen Docker, Git, Python 3.11 oder neuer und für das Testprogramm ein JDK mit Java-8-Ziel. Der historische [Pre-3-Quellstand pre220](https://github.com/jauderho/webos-linux-kernel-pre3/tree/pre220) enthält den Palm-Patch für 2.6.32.9. Seine genaue Übereinstimmung mit HPs 2.2.4-Build ist unbewiesen. Das Skript kombiniert ihn mit der gesicherten Konfiguration, Binder und Android-Logger. Der Android-Linker des SDK liegt bei 0xb0001000. Daher verwendet der Versuch 3 GiB virtuellen Benutzeradressraum. Der originale Kernel hat eine 2-GiB-Aufteilung. Treiber und Modulkompatibilität sind ungeprüft.

Der Linux-Build unterdrückt die zusätzliche Build-ID, damit die erste ARM-Startsektion an der erwarteten Adresse beginnt. Benötigt werden außerdem Anpassungen für aktuelle Perl- und GCC-Versionen. Compiler- und Linkerwarnungen bleiben offen. Das Ergebnis in out/pre3/zImage ist ein ungetesteter Kernel ohne Ramdisk.

Der getrennte Test verwendet QEMUs VersatilePB mit ARM926, einen dafür gebauten Kernel und reguläre Dateien aus dem [Android SDK für API 10](https://dl.google.com/android/repository/android-2.3.3_r02.zip). Er führt Smoke.java als DEX in Dalvik aus. Erfolg bedeutet PRE3_GUEST_OK Dalvik und Status 0. Das ist ein Test der Laufzeit ohne Android-Oberfläche. Das Testprogramm für PID 1 ist ausschließlich für die virtuelle Maschine vorgesehen. Keine der Dateien aus der Emulation auf das Telefon flashen.

Nächster Versuch nach der Sicherung ist ein unabhängiger, temporärer Startweg mit Protokollausgabe und Rückkehr zu webOS. Erst danach folgen Android-Start, Display, Touch, Tastatur und WLAN. Für Telefonie und neuere Android-Versionen gibt es noch keinen Funktionsnachweis.
