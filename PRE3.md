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

### webOS aus der eigenen Sicherung zurückholen

`tools/pre3-restore SICHERUNG` schreibt `/boot` und den Medienbereich von webOS so zurück, wie sie in `mmcblk0.img` stehen. Nur dort liegt Android, alles andere hat die Installation nie verändert. Das Skript bringt das Telefon selbst in bootie und startet von dort das Setup-Abbild (`tools/rib49/setup.c`, gebaut von `tools/rib-kernel49` als `Pre3-49-setup.uImage`). Es schreibt nur, wenn Partitionstabelle, bootie und LVM-Metadaten mit der Sicherung übereinstimmen, schickt nur abweichende MiB-Blöcke, liest jeden zurück und vergleicht am Ende beide Bereiche vollständig. Der Kernel erlaubt im Modus 2 der Schreibsperre nur `/boot` und einen Bereich hinter den LVM-Metadaten, den das Setup-Programm nennt.

`--check` vergleicht nur und misst die Leitung. Am 20.12.2026 auf dem Telefon: Sicherung erkannt, 5224 von 5536 MiB im Medienbereich und 15 von 32 MiB in `/boot` weichen ab, Vergleich 267 s, USB 6,8 MiB/s. Ein Zurückholen dauert damit etwa 25 Minuten (die Zahl 5224 war zu hoch, siehe unten). Mit `--test-disk DATEI` läuft das Setup-Programm in Docker gegen eine Kopie: Eine absichtlich veränderte Kopie war danach Byte für Byte gleich der Sicherung, Schreibversuche außerhalb der erlaubten Bereiche wurden abgelehnt, und eine Kopie mit anderer Partitionstabelle wurde nicht angefasst. Am 21.12.2026 kurz nach Mitternacht am Telefon zurückgeschrieben: Das Telefon kam aus dem installierten Android 8.1 in bootie, das Setup-Abbild erkannte die Sicherung, 2245 MiB im Medienbereich und 15 MiB in `/boot` wurden geschrieben (2,4 MiB/s, je MiB zurückgelesen), die Schlussprüfung fand keine Abweichung mehr, und das Telefon startete webOS (USB `0830:8052 Pre 3 webOS`). Dauer des letzten Laufs 35 Minuten. Zwei Fehler zeigten sich erst am Telefon:

- Das Setup-Programm las und schrieb mit 32-Bit-Dateipositionen. Hinter 2 GiB schlug jeder Zugriff fehl (`errno=22`), und der Vergleich hielt diese Blöcke für abweichend. Jetzt `_FILE_OFFSET_BITS 64`. Der Test in Docker auf 64-Bit-Linux konnte das nicht zeigen.
- Es startete nach 300 Sekunden ohne Eingabe neu, auch wenn ein Befehl so lange lief. Der Vergleich von 5,5 GB dauert länger. Die Zeit zählt jetzt erst ab dem Ende eines Befehls.

Nach einem abgebrochenen ersten Lauf war der Anfang des Medienbereichs schon zurückgeschrieben; das Telefon startete dann über den Rückfall von 4.1.2 in bootie, und der nächste Lauf machte weiter. `log` im Setup-Programm liefert die Kernelmeldungen auch früherer Starts.

### Android direkt von webOS installieren

**Paket ohne Palm-Dateien (21.12.2026):** Das Paket von `tools/rib81/pack` enthält Palms Dateien, die WLAN-Kalibrierung und die Tastaturbelegung nur noch als leere Dateien (`tools/rib81/vendor.list`), Adreno gar nicht mehr. `tools/pre3vendor.py` holt sie beim Installieren aus HPs webOS Doctor (`--doctor`, Standard `backups/recovery/webosdoctorp224mantawr.jar`): Palms Bibliotheken für den Touchscreen, `rib-ld`, die Grafik-Firmware (`yamato_*.fw`, Palms eigene Fassung, läuft mit Mesa), die WLAN-Firmware und die deutsche Tastatur aus `libLunaKeymaps.so` auf Androids `Generic.kl`. Die WLAN-Kalibrierung berechnet webOS bei jedem Start aus den Werten des Telefons; der Installer liest sie aus dem laufenden webOS (Entwicklermodus) oder aus `--board DATEI`, sonst nimmt er Palms allgemeine Werte. Die WLAN-Adresse wird dabei durch eine zufällige private ersetzt. Alles landet in `android81/vendor`, und `android81.h` legt jede Datei beim Start über ihre leere Stelle und hängt sie danach schreibgeschützt und ohne `nosuid` ein: Mit dem `nosuid` des Datenbereichs startete init `rib-ld` nicht (`security_bounded_transition denied`), der Touchscreen ging dann nicht. Am Telefon mit Kernel #116 geprüft: Android startet, Touch-Programm und Grafik (freedreno) laufen, die WLAN-Firmware lädt. Danach am Telefon geprüft: Touch, Browser, Ton, WLAN und Tastatur gehen.

Die Tastatur ist eingebaut, Android fragt seitdem nicht mehr nach einer Belegung (`InputManagerService` nur noch bei externen Tastaturen, `rib81/prepare`).

`tools/pre3-install SICHERUNG` bringt Android 8.1 mit Linux 4.9 auf ein Telefon mit webOS, ohne den früheren Umweg über Android 4.1.2. Auf dem Mac entsteht der Datenbereich als ext3 mit `android81/system.img` aus dem Paket (`tools/rib81/pack full`), die Ordner `data` und `cache` mit den Rechten von `prepare81`, und `/boot` wird vom Telefon gelesen und um `uImage-rib81` samt Link ergänzt; alte Kernel von 4.1.2 und 4.4 fallen weg. Übertragen werden nur Blöcke, die das Dateisystem belegt (719 von 5024 MiB), Nullblöcke schreibt das Telefon selbst. `/boot` kommt zuletzt.

Das installierte System erkannte das Telefon bisher nur an der Prüfsumme seiner LVM-Metadaten (`LVM_SHA`). Andere Telefone bekommen vom Installer im Sektor `SLOT_START+2` die Marke `RIBLAYT1` mit der Prüfsumme ihrer Metadaten, nachdem er die Lage des Medienbereichs aus der Sicherung gelesen hat. Ohne Android 4.1.2 startet das Telefon nach drei unfertigen Starts in bootie statt in 4.1.2.

Geprüft am 20.12.2026 nur gegen eine Kopie der Sicherung: Danach waren beide Dateisysteme fehlerfrei, `system.img` passte zu `system.sha`, die Marke stimmte, und außerhalb von `/boot` und dem Medienbereich war kein Byte anders. `tools/pre3-restore` machte die Kopie danach wieder Byte für Byte gleich der Sicherung.

Am 21.12.2026 auf dem Telefon gelaufen, von webOS aus (dafür muss in webOS der Entwicklermodus an sein, sonst Lautstärke hoch beim Einschalten für bootie). Der erste Lauf schrieb alles, aber Android brach in Schritt 8 ab (`RIB34_BACK step 8 errno=2`) und ging nach bootie: `mke2fs -d` legt Nullblöcke von `system.img` nicht an, der Kernel bildet die Datei aber Block für Block auf den Speicher ab und lehnt Lücken ab. Jetzt füllt `debugfs fallocate` die Lücken, und der Installer prüft die Blockzahl einschließlich der indirekten Blöcke von ext3 (170408 für 170240 Datenblöcke). Der zweite Lauf schrieb nur noch 106 MiB, und Android 8.1 startete mit Kernel #110 bis `sys.boot_completed=1`. Ein noch laufendes Setup-Abbild schickt der Installer jetzt selbst zurück nach bootie. Am Telefon geprüft: Bild, Touch, Ton, Browser und WLAN (Passwort neu eingegeben) gehen.

Vorsicht: Ein aus dem RAM gestarteter Kernel startet nach 130 Sekunden neu, wenn das Programm sich nicht über `rib_test` (`alive`) meldet.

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

## Auf echter Hardware bestätigt

Die Tests unter webOS verwenden den unveränderten Kernel 2.6.32.9-palm-rib. Die Programme laufen nativ auf ARMv7, ohne Emulator. Novacom überträgt die ausgewählten Dateien in ein neues Verzeichnis auf dem tmpfs unter /media/ram. Nach der Übertragung prüft das Skript die Prüfsumme. Der Starthelfer innerhalb von chroot entfernt die ergänzenden Gruppen und wechselt vor dem Android-Programm zu UID und GID 65534. Die Testdateien werden im finally-Block entfernt. Ein chroot ersetzt keine Sicherheitsisolierung für beliebige Apps. Nur die geprüften SDK-Dateien und das eigene Testprogramm verwenden.

| Stand | Geprüft |
|---|---|
| Android 2.3.3 | In QEMU auf VersatilePB mit ARM926. Dalvik, Binder-Protokoll 7 und Abfrage des Service Managers funktionieren. |
| Android 2.3.7 | Der SDK-Linker hat eine feste Adresse oberhalb des webOS-Benutzeradressraums. Kein Start am Gerät. |
| Android 4.1.2 | Toolbox, Dalvik und DEX mit android.net.Uri und android.util.Base64 auf dem Pre 3 ausgeführt. |
| Android 4.4.2 | Gleicher Test auf dem Pre 3 erfolgreich. Die Testumgebung liefert eine leere Property Area nach dem [Bionic-Format von KitKat](https://android.googlesource.com/platform/bionic/+/android-4.4.2_r1/libc/bionic/system_properties.c). |

Die Klassen verarbeiten eine URI mit Umlaut und Sonderzeichen, kodieren und dekodieren sie und vergleichen den Text. Der Lauf gibt den Kernel und die Architektur der tatsächlichen Laufzeit aus. Die Android-Version stammt aus der jeweiligen SDK-Datei build.prop. Es wurden weder ein Android-Launcher noch eine APK-Installation, Touchscreen oder Telefonie getestet.

### Reproduktion der einzelnen Prozesse

Nach dem Offline-Build, mit temporär laufendem Novacom-Dienst und einem angeschlossenen Pre 3 im normalen webOS-Modus. Für dieselben Prüfsummen die [Google-Systemabbildliste](https://dl.google.com/android/repository/sys-img/android/sys-img2-1.xml) verwenden.

```sh
tools/guest-dex
tools/pre3-sdk 16
tools/pre3-unpack 16
tools/ram-pack --framework
tools/pre3-ram
tools/pre3-sdk 19
tools/pre3-unpack 19
tools/ram-pack --framework --kitkat
tools/pre3-ram
```

Die Option --trace protokolliert nur den eigens gestarteten Prozess in seinem temporären Testordner. Die Programme erfordern eine unveränderte lokale Build-Umgebung. Die extrahierten SDK-Dateien sind lokal und nicht zur Weitergabe vorgesehen.

### Experimenteller eigenständiger Start

`tools/pre3-kernel --ram` baut ein gesondertes Image für das Board Rib mit der ursprünglichen 2-GiB-Aufteilung und Android 4.1.2. Das eingebettete initramfs enthält ein minimales Startprogramm, den Android Service Manager, einen eigenen Binder-Testdienst mit separatem Client und Dalvik. CONFIG_MMC_BLOCK ist deaktiviert. Das Startprogramm mountet nur proc und sysfs, wertet Binder, den Service Manager und den DEX-Test aus und versucht die Ausgabe auf dem 480 × 800-Framebuffer. Nach 12 Sekunden Anzeige ist ein Neustart vorgesehen. Ein 75-Sekunden-Timer in PID 1 hilft nur, wenn der Kernel bereits weit genug gekommen ist.

`tools/check-pre3-ram` prüft den U-Boot-Header und vergleicht den eingebetteten CPIO-Inhalt bytegenau mit den Build-Dateien. Nach einem erneuten Aufruf von ram-pack vor dieser Prüfung das ursprüngliche Paket mit `tools/ram-pack --vm --boot` wiederherstellen. `tools/pre3-emulate --ram-init` prüft dasselbe PID-1-Programm in QEMU mit dem Gastkernel und Android 2.3.3. Das Gastmodell bildet die echte Pre-3-Hardware nicht nach. Der Test registriert den Dienst pre3.probe, sucht ihn aus einem zweiten Prozess über den Service Manager und prüft die Antwort auf eine Zahlenanfrage. Die Binder-Hilfsbibliothek stammt aus [AOSP 4.1.2](https://android.googlesource.com/platform/frameworks/base/+/android-4.1.2_r1/cmds/servicemanager/). Der Build prüft die heruntergeladenen Quellen mit SHA-256.

Für den genaueren ARMv7-Test nach dem RAM-Build zunächst `tools/guest-build --armv7` und dann `tools/ram-emulate` aufrufen. Das zweite Werkzeug entnimmt das CPIO-Archiv direkt dem geprüften Pre-3-Image. QEMU verwendet es unverändert mit einem Gastkernel für RealView PB-A8, Cortex-A8, 2 GiB virtuellem Benutzeradressraum und Android 4.1.2. Die Tests erfordern Binder-Protokoll 7, die passende Antwort des Testdienstes, den erfolgreichen DEX-Test auf ARMv7 und eine Neustartanforderung. Ein Fehler im Kernel oder ein fehlgeschlagener Reset lässt den Test scheitern.

Der erste ARMv7-Lauf zeigte Ausrichtungsfehler im Gastkernel. Beide Kernel-Builds verwenden jetzt -mno-unaligned-access. Nur der RealView-Gast erhält zusätzlich einen Reset-Handler nach dem [Registermodell von QEMU](https://github.com/qemu/qemu/blob/v7.2.0/hw/misc/arm_sysctl.c). Der Pre 3 nutzt den eigenen Qualcomm-Neustartpfad. Seine Funktion und die Bildschirmausgabe bleiben am Gerät zu prüfen.

Ein erfolgreicher Start von out/pre3/Pre3-RAM.uImage auf dem Telefon ist noch nicht bestätigt. Der Bootloader, das Display und die Rückkehr zu webOS bleiben unbestätigt. Keine Installation oder Änderung der Bootpartition. Für den temporären Start muss jemand das Telefon vor Ort bedienen und beobachten können.

### Grafiktest im Emulator

Nach `tools/guest-dex`, `tools/guest-build --armv7`, `tools/pre3-sdk 16` und `tools/pre3-unpack 16` startet `tools/graphics-emulate` einen separaten RealView-Gast ohne Netzwerk oder virtuelle Festplatte. Das größere Testsystem enthält die Android-Schriften und die nativen Grafikbibliotheken. Es verändert das Pre-3-Startimage nicht.

Android 4.1.2 führt über app_process und Dalvik die Klasse CanvasProbe aus. Sie zeichnet in eine Bitmap, prüft zwei Farbwerte und überträgt das PNG über die serielle Konsole. Der Host prüft Prozessstatus, Länge und Auflösung. Der Test erzeugte ein lesbares Bild in `out/pre3/android-canvas.png` mit 480 × 800 Pixeln. Das Protokoll liegt in `out/pre3/graphics.log`. SurfaceFlinger, Displaytreiber, Hintergrundbeleuchtung und Touch-Eingaben sind damit noch nicht getestet.

### Erster RAM-Startversuch am 18.12.2026

Der Pre 3 meldete sich als 0830:8051 und mantaray-bootie. Um 17:35:08 startete einmalig `novacom boot mem://` mit dem lokal geprüften Pre3-RAM.uImage (10.490.396 Bytes, SHA-256 `605ff0ecb821e889981024335ca1b108bef94b270456fd6e2e80c616b868761c`). Nach rund 14 Sekunden meldete der Client ein unerwartetes Verbindungsende und Exit-Code 255. macOS führte das Gerät danach noch über 90 Sekunden als 0830:8051, Novacom listete kein Gerät mehr. Das Display war bei der Kontrolle schwarz.

Es gibt keine Bestätigung für die vollständige Übertragung, den Kernelstart oder PID 1. Das Ausbleiben des automatischen Neustarts lässt sich keiner dieser Phasen eindeutig zuordnen. Kein Flash-Befehl. Vor einem weiteren Versuch zuerst die normale Rückkehr zu webOS prüfen. Nächster sinnvoller Vergleich ist ein kleineres Diagnoseimage mit frühem Neustart vor der Displayinitialisierung und ohne Android-Nutzlast.

Nach dem manuellen Eingriff erschien der webOS-Startbildschirm. Der Mac erkannte 0830:8052 und nach Neustart des lokalen Novacom-Diensts mantaray-linux. BUILDNAME=Nova-WR-Mantaray und Kernel 2.6.32.9-palm-rib stimmen. Die Pfade und MD5-Prüfsummen aller 44 appinfo.json stimmen mit apps.tar überein. Dieser Vergleich umfasst nur die Manifeste. Das lokale USB-Protokoll liegt in out/pre3/first-boot.log.

### Kleiner Neustarttest

`tools/pre3-kernel --mini` baut ein eigenes `out/pre3/Pre3-Mini.uImage` auf Basis der webOS-Konfiguration. Der MMC-Blocktreiber bleibt deaktiviert. Das einzige reguläre Programm im initramfs ist ein 444 Byte großes ARM-EABI-Programm. Als PID 1 schreibt es eine Meldung auf die Konsole, wartet fünf Sekunden und fordert den regulären Kernel-Neustart an. Kein Android-Nutzersystem, kein Binder, keine Mounts und kein Zugriff des Programms auf den Framebuffer. Die Initialisierung von Gerätetreibern im Kernel läuft weiterhin.

`tools/check-pre3-ram --mini` prüft das Abbild. `tools/mini-emulate` extrahiert sein initramfs und testet es mit dem RealView-Gastkernel aus `tools/guest-build --armv7`. Der erste Build hatte 3.363.460 Bytes und SHA-256 `0bdc2a26b69e2e545c541351f93cd8e97348b07448954c0e27ad18e456ab0228`. PID-1-Meldung und Neustart im Gast waren erfolgreich. Der Test deckt weder den Pre-3-Kernel noch das Qualcomm-Resetverfahren ab. Auf dem Telefon ist ein schwarzes Display während des Tests erwartbar. Die Rückkehr zu webOS allein belegt keinen erfolgreichen PID-1-Start, auch ein Fehler kann zum Neustart führen.

### Mini-Test am Pre 3 am 18.12.2026

Um 17:41:21 wurde das oben geprüfte Mini-Image einmalig über `novacom boot mem://` gestartet. Der Client beendete die Übertragung mit Status 0. Die folgenden Zeiten sind Sekunden nach Ende des Novacom-Befehls, mit etwa 0,7 Sekunden Abtastintervall.

| Zeit | Beobachtung am Mac |
| --- | --- |
| 0,1 s | 0830:8051, Bootloader |
| 4,5 s | 0830:8054, Palm USB |
| 11,9 s | USB-Gerät abgemeldet |
| 31,1 s | 0830:8054, Palm USB |
| 40,7 s | 0830:8052, webOS |

Das HP-Logo erschien ohne Tastendruck. Novacom erreichte wieder mantaray-linux, Nova-WR-Mantaray und 2.6.32.9-palm-rib. Alle 44 App-Manifeste stimmten nach Pfad und MD5 mit apps.tar überein. Protokoll lokal in `out/pre3/mini-boot.log`.

Die Rückkehr ohne manuellen Eingriff ist bestätigt. Der zeitliche Ablauf passt zur Neustartanforderung des Mini-Programms. Es liegt keine direkte Ausgabe von PID 1 vor. Als Kontrollversuch nur die Wartezeit von 5 auf 15 Sekunden erhöhen und das Intervall vom ersten Auftreten von 0830:8054 bis zur Abmeldung mit den hier gemessenen 7,4 Sekunden vergleichen. Das große Image unterscheidet sich zusätzlich durch Binder, Android-Dateien und Startprogramm. Eine feste Größenbegrenzung ist nicht belegt.

### Automatischer Bootloader-Wechsel und Kontrollversuch

Bei aktivem Entwicklermodus und laufendem lokalem Novacom-Dienst prüft `tools/pre3-recover` ohne Argumente das einzelne WR-Gerät, die Prüfsumme seines Skripts und das tmpfs. Nur `tools/pre3-recover --once` startet das Gerät einmal über das vorhandene `/sbin/recover` neu. Es schreibt den Grund recover nach /tmp/reboot_reason. Beim Herunterfahren liest /etc/init.d/reboot den Wert und übergibt ihn an tellbootie. Der passende HP Doctor benutzt in GoIntoUpdateModeStage ebenfalls tellbootie mit recover. Der Doctor wurde nicht gestartet. Das Werkzeug wartet auf 0830:8051 plus mantaray-bootie, lädt selbst kein Image und wiederholt keinen Neustart. Bei einem Hänger vor der Rückkehr von Novacom kann weiterhin ein Eingriff am Gerät nötig sein.

`tools/pre3-kernel --mini15` und `tools/mini-emulate --mini15` erzeugen und prüfen die Variante separat in out/pre3/mini15. Die Kernel-Konfiguration entspricht bis auf den Zeitstempel dem 5-Sekunden-Versuch. Die Wartezeit und der zugehörige Konsolentext wurden angepasst. Das Image mit SHA-256 `fb09fc1159ccb82124069cce6844fc6daf1074904bea8713e50a42f47d58ac8d` wurde am 18.12.2026 um 17:45:15 nach automatischem Wechsel per Novacom aus dem RAM gestartet. Der Client meldete Status 0.

| Wartezeit | Erstes 0830:8054 | USB abgemeldet | Intervall |
| --- | --- | --- | --- |
| 5 s | 4,5 s | 11,9 s | 7,4 s |
| 15 s | 4,5 s | 21,5 s | 17,0 s |

Beim zweiten Versuch führte macOS zwischen 4,5 und 9,7 Sekunden zusätzlich noch 0830:8051. Für beide Messungen zählt das erste Auftreten von 0830:8054. Die Differenz von 9,6 Sekunden entspricht innerhalb der Abtastgenauigkeit der programmierten Änderung um zehn Sekunden. Das ist ein starker indirekter Nachweis für die Ausführung des eigenen PID-1-Programms. Es liegt keine direkte Konsolenausgabe des Telefons vor.

Nach 51,2 Sekunden erschien wieder 0830:8052. Der lokale Novacom-Dienst musste auf dem Mac neu gestartet werden. Danach stimmten die WR-Kennung, 2.6.32.9-palm-rib und alle 44 App-Manifeste mit der Sicherung überein. Die erneute Prüfung ohne --once bestätigte, dass keine Neustartanforderung übrig war. Die lokalen Messdaten stehen in out/pre3/mini15/boot.log und recover.log.

### Display und USB-Diagnose am Pre 3

`tools/pre3-kernel --display` baut den Test mit Binder, Service Manager und dem seriellen USB-Gerät CDC ACM. `tools/ram-emulate --display` prüft die Prozesskommunikation und den Neustart in QEMU. Das 1024 × 768 große virtuelle Display wird absichtlich übersprungen. Für den Gerätetest verwendet `tools/pre3-cycle display SHA256` nach Prüfung des Images und des Geräts einmalig den webOS-Neustart in den Bootloader, überträgt das Image in den RAM und liest den neu auftauchenden seriellen Anschluss. Es gibt keinen automatischen Wiederholungsversuch. Der Dienst novacomd auf dem Host muss laufen. Nach Rückkehr zu webOS kann ein Neustart dieses Diensts nötig sein.

Am 18.12.2026 um 17:50:19 lief das Image mit SHA-256 `8acf18b823ae54cc6b4b80bddf22ea3b6f998c3a680566e2dc52ded8b6a290ec` auf dem Gerät. LCD-Helligkeit 40, fünf erfolgreiche Bildschirmaktualisierungen und alle geprüften Schriftpixel korrekt. Das Foto vom Gerät bestätigt die Darstellung. Binder v7 und der Aufruf des Testdienstes durch einen zweiten Prozess waren erfolgreich. Nach 53,6 Sekunden wurde webOS wieder erkannt, alle 44 App-Manifeste stimmten. Das Protokoll liegt in out/pre3/display/serial.log.

### Dalvik und getrennte Übertragung

Die Variante `--serial` enthält die VM im Image. Die ICU-Daten sind für diesen Laufzeittest gekürzt und ungeeignet für eine vollständige Installation. Die Emulation war erfolgreich. Beim Hardwareversuch mit 8.188.516 Bytes meldete Novacom einen Verbindungsabbruch und Status 255. Kein serielles Signal, keine automatische Rückkehr innerhalb von 165 Sekunden. Der Fehler trat bei den beiden größeren Images auf, seine genaue Ursache ist offen.

`tools/pre3-kernel --stream` verwendet das kleinere System und erstellt aus dem Archiv der serial-Variante eine separate Datei. Für einen frischen Build zuerst `tools/icu-test-pack` und `RAM_OUTPUT="$PWD/out/pre3/serial" tools/ram-pack --boot --vm --small-icu` ausführen. Die Pfade, Dateilängen und SHA-256 sind im Startprogramm fest eingebaut. Der Empfänger führt keine vom Host gelieferten Befehle aus. Erst nach erfolgreicher Prüfung werden die Dateien im initramfs angelegt. `tools/ram-emulate --stream` nutzt für die Emulation eine lokale Datei im zusätzlichen Gastarchiv. `tools/stream-negative` kippt ein Bit in einer Testkopie und erwartet Abbruch mit Code 4 vor dem VM-Start. Beide Tests verwenden den RealView-Kernel. Sie prüfen den Empfänger ohne die physische USB-Verbindung.

### Android Canvas aus dem RAM

`tools/pre3-kernel --canvas` erstellt ein kleines Startimage und ein getrenntes Paket mit Android 4.1.2, Roboto, DEX-Test und den für app_process benötigten Bibliotheken. `tools/ram-emulate --canvas` hat das Paket mit 40.646.388 Bytes im ARMv7-Gast erfolgreich geprüft. Dalvik, Uri, Base64 und Android Canvas liefen. Die Bilddatei im Gast enthielt genau 480 × 800 ARGB-Werte, zwei Farbstichproben stimmten. Das virtuelle Display hat ein anderes Format. Der tatsächliche Bildtransfer zum Pre-3-Panel bleibt am Gerät zu prüfen.

Für den nächsten Hardwarelauf nach Rückkehr zu webOS zuerst `tools/pre3-recover` ohne Option und die App-Manifeste prüfen. Anschließend die kleinere Variante `tools/pre3-cycle stream SHA256` verwenden. Der Stand vom 18.12.2026 hat den Image-Hash `952a6a4b64c8e5ce57abd15a7364de726317f3091f277e3af15035c56974e322`. Im USB-Protokoll sind PRE3_HASH_OK, PRE3_TRANSFER 0 und PRE3_GUEST_OK Dalvik die relevanten Marker. Erst nach Erfolg und bestätigter Rückkehr die Variante canvas mit dem geprüften Hash `e0789745bcf42070beded9d93efe34d4ba9ed5525e3c579375ceb8b5a198134c` testen. Nach einem Neubau jeweils die neuen Prüfsummen verwenden. `tools/pre3-frame out/pre3/canvas/serial.log` prüft Länge und Prüfsumme des aus dem Bildspeicher gelesenen Bildes vor der Ausgabe als PNG.

Die Canvas-Demo nutzt Androids Grafikbibliothek und einen eigenen direkten Ausgabepfad. Sie enthält keinen Launcher, SurfaceFlinger oder vollständigen Android-Systemstart.

### Test der seriellen Übertragung ohne Telefon

`PYTHONDONTWRITEBYTECODE=1 tools/test-pre3-transfer` setzt die erzeugten Dateien payload und manifest.h in den Verzeichnissen stream und canvas voraus. Der Test kompiliert den Empfänger mit dem lokalen C-Compiler und verwendet ein Pseudoterminal auf dem Mac. Nur die Ausgabepfade werden in ein temporäres Verzeichnis umgeleitet. Die Dateiquelle des QEMU-Tests ist deaktiviert. Der Sender wartet auf die Anforderung mit dem erwarteten Hash. Der Empfänger prüft die Binärdaten und schreibt die Dateien, ohne die Android-Programme auszuführen. Damit werden kurze Schreibvorgänge und die bidirektionale Kommunikation getestet. Die tatsächliche USB-Verbindung und der Qualcomm-Kernel bleiben separate Hardwaretests.

Am 18.12.2026 brauchte der erste Sender für 9.068.108 Bytes 26,33 Sekunden und überschritt bei 40.646.388 Bytes das 70-Sekunden-Limit. Nach Umstellung der Pausen auf tatsächlich übertragene Bytes waren beide Prüfungen in 13,42 und 58,89 Sekunden erfolgreich. Die Werte hängen vom Host und vom Pseudoterminal ab.

### Hardwareergebnisse vom 18.12.2026

Nach dem manuellen Neustart waren webOS und die 44 App-Manifeste erneut geprüft. Bei den folgenden automatischen RAM-Starts war der MMC-Blocktreiber deaktiviert. Es wurde kein Flash-Befehl benutzt.

| Variante | Übertragung nach Kernelstart | Befund | webOS USB nach Übertragung des Kernels |
| --- | ---: | --- | ---: |
| stream, 18:06:14 | 9.068.108 Bytes | Dalvik, Binder v7 und Dienstaufruf auf ARMv7 mit 2.6.32.9-palm-rib | 59,7 s |
| canvas, 18:08:08 | 40.646.388 Bytes | app_process, Android-Framework und Canvas, 384.000 von 384.000 Panelpixeln stimmten | 81,2 s |

Beide verwendeten die oben genannten Image-Hashes. Das Telefon bestätigte beide Paketprüfsummen. Nach beiden Versuchen wurden Nova-WR-Mantaray und derselbe webOS-Kernel erkannt, die Pfade und MD5-Werte aller 44 App-Manifeste stimmten. Der Vergleich erfasst keine laufenden App-Datenbanken. Die Canvas-Ausgabe benutzt einen eigenen Kopiervorgang in den Bildspeicher. Die übertragenen Screenshots sind in out/pre3/stream/serial.png und out/pre3/canvas/serial.png abgelegt. Mit `tools/pre3-verify-cycle stream` und `tools/pre3-verify-cycle canvas` lassen sich die lokalen Protokolle und Bildprüfsummen nachprüfen.

### SurfaceFlinger unter Android 4.1.2

`tools/surface-emulate` testet die SDK-Bibliotheken im RealView-Gast. `tools/pre3-kernel --layers` erzeugt das Bild samt separatem Paket. Danach prüft `tools/ram-emulate --layers` die exakten Startdateien mit einem RealView-Kernel. Der Test verwendet den Software-Renderer PixelFlinger und gralloc.default. Der Java-Prozess legt zwei getrennte Android-Flächen an und übergibt die gezeichneten Puffer an SurfaceFlinger. Die Anzeige des Tests läuft ohne Launcher und ohne WindowManager. Das Werkzeug screencap liest die zusammengesetzte Ausgabe. Anders als beim vorherigen Canvas-Test kommt das Bild aus dem Android-Compositor. Ein Screenshot allein beweist keine optische Ausgabe auf dem LCD.

Der erste Gerätelauf um 18:13:50 zeigte zwei eingereihte Puffer und keine VSYNC-Ereignisse. SurfaceFlinger meldete 0,007 Hz. Alle fünf Farbproben waren schwarz. Der Prüfer lehnte das Ergebnis ab. Die Protokolle liegen in out/pre3/layers-before-period. Die normale Rückkehr zu webOS und die 44 App-Manifeste wurden geprüft.

Im Palm-Quellbaum 12659cb8 setzt drivers/video/msm/msm_fb.c den Wert pixclock auf die MDDI-Busfrequenz in Hz. mddi.c verwendet ihn auch als solche. include/linux/fb.h spezifiziert für Benutzerprogramme dagegen Pikosekunden. mddi_nt35560.c gibt 816 × 60 Zeilen je Sekunde für 816 Zeilen je Bild vor. Nur die Variante layers übersetzt in der lokalen Kopie von fbmem.c die 368.640.000 Hz auf 43.403 ps für 480 × 800 aktive Pixel bei 60 Hz. Bei der Übergabe an fb_set_var bleibt die Frequenz des MDDI-Treibers unverändert. Der Build prüft vor dem Patch die SHA-256 der Quelldatei.

Der zweite Versuch um 18:17:16 verwendete das Image `8a53699a3bf08e42f43a6ef58967eaf7f0700337255ad6eaa9b987542e911c77`. Die Android-Dateien einschließlich des entpackten DEX-Codes blieben identisch. SurfaceFlinger meldete 59,999001 Hz und drei ausgelieferte VSYNC-Ereignisse. Beide Ebenen hatten aktive Puffer und keine wartenden Bilder mehr. Die fünf Stichproben zeigten die erwarteten Farben. Der vollständige 480 × 800 RGBX-Screenshot in out/pre3/layers/serial.png hat die Übertragungsprüfsumme 284ddba3. Die Bildwiederholrate ist der vom Treiber gemeldete Wert, kein Benchmark.

Noch offen sind der vollständige Android-Systemstart, Eingabe, Systemdienste und die eigentliche Benutzeroberfläche. Hardware-Composer und GPU-Beschleunigung werden nicht verwendet. Eine explizite Android-Dichteeinstellung und mehrere Ersatzschriften fehlen. Der Grafiktest nutzt Roboto. Die gespeicherten Hardwareprotokolle lassen sich mit `tools/pre3-verify-cycle layers` nachprüfen.

Nach 103,1 Sekunden war der normale USB-Modus wieder da. Anschließend wurden Nova-WR-Mantaray, 2.6.32.9-palm-rib und die 44 App-Manifeste gegen die Sicherung geprüft.

### Android 4.1.2 mit Launcher2 aus dem RAM

Für diese Stufe werden der gesicherte Palm-Kernelconfig, der Rib-Quellbaum und das lokale Docker-Image webos-android:gingerbread wie oben vorausgesetzt. Den USB-Start erst nach Prüfung des Geräts und der lokalen Sicherung ausführen.

```sh
tools/pre3-sdk 16
tools/pre3-unpack 16
tools/guest-build --system
tools/pre3-kernel --system
tools/test-pre3-transfer --system
tools/system-emulate
tools/check-pre3-ram --system
```

Der Bootloader erhält nur den Kernel mit einem kleinen initramfs. Der Kernel enthält Loop und SquashFS, die Treiber MMC_BLOCK, MTD und BLK_DEV_SD sind ausgeschaltet. Die Displaykorrektur stammt aus dem Layers-Test. Der Empfänger prüft den SHA-256-Wert der nachgeladenen Datei gegen den eingebauten Wert, bevor er sie über ein schreibgeschütztes Loop-Gerät unter /system einbindet. Der Emulator liest dieselbe Datei aus einem zusätzlichen initramfs-Archiv. Der PTY-Test prüft den seriellen Empfang separat.

Anschließend übernimmt Android init aus dem ARMv7-SDK-Image API 16 Revision 6. Die Startregeln verwenden tmpfs für /data und /cache und eine leere vold.fstab. Es gibt keinen ADB-Dienst, kein externes Speichermedium und keinen Wiederherstellungsdienst. Launcher2, SystemUI, Settings, SettingsProvider, MediaProvider, LatinIME und PackageInstaller sind enthalten. Die Grafikausgabe nutzt Software-Rendering und 240 dpi. Die SDK-Einstellung ro.kernel.qemu=1 ist auch auf dem Telefon gesetzt. Sie aktiviert Kompatibilitätspfade im Framework. Es läuft dort kein Emulator.

Für einen einzelnen Gerätelauf `tools/pre3-cycle system GEPRÜFTE_SHA256` mit der SHA-256 des Startimages aufrufen. Der Bildschirm kann während der Übertragung dunkel bleiben. Nach dem Systemstart soll der Beobachter nach 32 Sekunden die Startmarkierung, Dienste, Fenster und einen Screenshot erfassen. 15 Sekunden nach der Ausgabe fordert er einen Neustart an. Separate Prozesse fordern nach 90 Sekunden ab Paketprüfung bzw. nach 230 Sekunden ab PID 1 einen Neustart an. Sie können einen blockierten Kernel nicht zurücksetzen.

`tools/pre3-verify-cycle system` prüft Startimage, USB-Ablauf, Paket, Helligkeitswert, die durch sys.boot_completed gesetzte RAM-Markierung, Launcher-Fokus und die Prüfsummen der PNG-Blöcke. Der physische Screenshot liegt in out/pre3/system/serial.png, der emulierte in out/pre3/system/armv7.png. Rückkehr zu webOS und App-Manifeste zusätzlich über Novacom prüfen.

#### Gerätelauf am 18.12.2026 um 18:30:46

Das RAM-Image umfasste 3.632.328 Bytes mit SHA-256 `dde3dac476ac099f96776ef3b3eb8447152ee4e04cb25c1439a13decd2195b2a`. Das Telefon bestätigte das 78.135.296 Bytes große Paket `02ec1abaeb9cbcfa835a9360213c58ae7a95920c1ced661711c12ae3654ee4ef`. Nach Android init meldete der Beobachter LCD-Helligkeit 40 und den Abschluss des Starts. 61 Dienste waren angemeldet. Der WindowManager meldete com.android.launcher/com.android.launcher2.Launcher als aktives Fenster. Der 480 × 800 Screenshot (SHA-256 `a20ca030f565fe1935e5c11bc291487eb4ddf5e21f16d08eda95e10a468e062b`) zeigt die Ersteinführung von Launcher2. Die optische Ausgabe dieses Bildes auf dem LCD wurde nicht separat fotografiert.

Touch und Tastatur wurden im Launcher noch nicht getestet. Der Touchcontroller erscheint unter webOS über /dev/ctp_uart, bislang ohne eigenes Linux-Eingabegerät. Die Akkuanzeige ist mangels passender Messwerte unbekannt. Das Protokoll enthält Fehler für Sensoren, Energieverwaltung, WLAN, Download- und Medienverwaltung. Telefonie, Kamera, Ton und WLAN wurden nicht als funktionsfähig nachgewiesen. Android speichert keine Änderungen über den Neustart hinaus.

Ab Ende des Bootloader-Transfers vergingen 141,2 Sekunden bis zum erneuten USB-Modus von webOS. Nach erneutem Start des lokalen Novacom-Dienstes bestätigte `tools/pre3-return backups/pre3-20261218-162600/apps.tar` zweimal Nova-WR-Mantaray, 2.6.32.9-palm-rib und alle 44 Pfade und MD5-Werte der appinfo.json-Dateien. Der Vergleich prüft weder App-Datenbanken noch eine vollständige Wiederherstellung. Eine separate lokale Kopie von Bild, Geräteprotokoll, Startimage, Kernelkonfiguration und Paketkennung liegt unter out/pre3/evidence-183046.

Der wiederholte lokale PTY-Test übertrug alle 78.135.296 Bytes in 112,78 Sekunden und verglich die gespeicherte Datei byteweise. Das frühere Zeitlimit von 90 Sekunden war dafür zu kurz. Ein separater Neubau bestand die Imageprüfung. Seine Prüfsumme weicht vom getesteten Gerätelauf ab. Bei jedem Neubau die neue Prüfsumme prüfen.

### Hardwareintegration im RAM

Auf dem Pre 3 WR enthält drivers/misc/a6/a6.c die webOS-Batterieattribute. Die RAM-Variante registriert battery und usb als Linux power_supply-Geräte. Alle fünf Sekunden liest sie RARC, Spannung, Strom und Temperatur mit den Palm-Umrechnungen. Der USB-Wert ist der aktive serielle Datenanschluss. Ein reines Ladegerät wird darüber nicht erkannt. Der Treiber programmiert keine Ladeströme. Health bleibt unbekannt.

Beim Lauf power1 zeigte Android 100 Prozent und 310 Zehntelgrad. Die gemessenen 4.162.640 und 4.167.520 Mikrovolt erschienen als 4162 und 4167 mV im BatteryService. Der native Android-Eingabedienst erkannte rib-keypad als eingebaute Tastatur mit eigener Keylayout-Datei. Scan-Code 100 ist Zurück, 246 Home. Die Rohwerte, Meldungen und Einstellungen sind mit `tools/rib-result power1` prüfbar.

Der laufende Android-Test kann mit dem Palm-spezifischen Neustartargument recover in den Bootloader wechseln. Die USB-Kennung änderte sich beim Lauf power1 in 14,1 Sekunden vom Verschwinden der seriellen Schnittstelle bis zum Bootloader. Beim Folgetest touch1 akzeptierte Novacom direkt aus diesem Zustand das nächste geprüfte Image. Danach kehrte webOS wieder zurück. Die Original-Apps wurden anhand der Manifeste überprüft. Bei einem gemeinsamen Versuch mit dem binären webOS-WLAN-Modul und der neuen Audioausgabe erfolgte ein vorzeitiger Neustart. Die Ursache ist nicht belegt. Dieses Modul wird nicht mehr ins RAM-Image übernommen.

Für die Hardwarevariante zuerst mit laufendem webOS einmal tools/rib-calibration ausführen. Die Kalibrierung bleibt im ignorierten Verzeichnis out. tools/rib-stock benötigt den lokalen Doctor. tools/pre3-kernel --system erzeugt ram.config. Für den optionalen WLAN-Treiber danach tools/rib-module ausführen, out/pre3/rib-built anlegen und out/pre3/module/ar6000.ko dorthin kopieren. Anschließend Kernel und Paket erneut bauen und prüfen. Jeder Paketbau erzeugt eine neue lokale WLAN-Adresse und damit neue Prüfsummen.

Mit --stay hält tools/pre3-cycle system SHA256 --stay die Sitzung nach dem ersten Screenshot über USB offen. Das Terminal akzeptiert wifi zum einmaligen Laden des Moduls, recover zum Wechsel nach bootie und webos für den normalen Neustart. Aus bootie zusätzlich --bootie verwenden. Alle 15 Sekunden sendet der Host ein Lebenszeichen. Nur bei erfolgreichem Android-Start und gültiger Messung von 20 bis 100 Prozent und 0 bis unter 40 Grad verlängert der Beobachter die beiden Neustartfristen auf 55 Sekunden. Ohne Verlängerung gelten anfangs 280 Sekunden ab PID 1 und 110 Sekunden ab Paketprüfung. Das ist kein Hardware-Watchdog. WLAN nur mit isoliertem Testnetz erproben. Die Touchbrücke ist experimentell und für einen Kontakt ausgelegt.

Im Lauf input2 mit SHA-256 `8b79f97a62c29db6a0ec9a3b8ae24c84b4a4fc7586e99b1ba57c581774ba5b77` blieb Android mit gesperrtem Ton über zehn USB-Bestätigungen aktiv. Android erkannte Rib Panel als Touchscreen mit 480 × 800 Punkten. Der Benutzer beobachtete die Hervorhebung der Schaltfläche OK, aber keinen verlässlichen Klick. Das Kontaktflag belegt nur mindestens ein vom Adapter gesendetes Ereignispaar. Der WLAN-Befehl lieferte noch keine Schnittstelle. Android und A6 meldeten 100 Prozent, 32 °C und rund 4152 mV.

Im nächsten Build zählt der Beobachter nur BTN_TOUCH am evdev-Gerät Rib Panel. Die Summen für Drücken, Loslassen und Synchronisationsverlust gehen an den Host. Der Befehl tone schaltet einmal pro Sitzung die Wiedergabe frei und fordert einen kurzen Test über AudioTrack an. Die PCM-Ausgabe ist auf 48 kHz und die MSM-Medienroute für den hinteren Lautsprecher eingestellt. Der Test bleibt experimentell.

Im Lauf input3 bestätigte der Benutzer zunächst drei und anschließend zwei weitere Tipps mittig auf OK. Die evdev-Summen stiegen von 3/3 auf 5/5 ohne SYN_DROPPED. OK wurde wieder normal, die Einführung blieb sichtbar. Die Rohmessung von 32 °C erreichte BatteryService beim zweiten Vergleich nach anfänglich 31 °C. tools/rib-result meldet einen einzelnen Grad Differenz nur dann als aufgeholt, wenn der nächste Messwert stabil bleibt und Android ihn übernimmt.

Der WLAN-Start kam bis PRE3_WLAN_BEGIN, ohne PRE3_WLAN_LOAD zu erreichen. Nach PRE3_AUDIO_REQUEST brach die Verbindung ab und webOS startete erneut. Diese Kombination wurde nicht als erfolgreicher Ton gewertet. Keine erneute Wiedergabe ohne weitere Eingrenzung. Alle 44 App-Manifeste stimmten anschließend überein. Im nächsten Lauf wird das Modul per lseek und Leseschleife geladen. Ein Filter prüft zwei benachbarte Positionsmessungen und zwei fehlende Messungen vor dem Loslassen.

Für einen Kontrollversuch nach tools/system-emulate dient tools/test-launcher-tap. Das Skript ergänzt nur die separate QEMU-RAM-Disk in out/pre3/tap-test um einen simulierten Tipp bei (394,738). Der QEMU-Lauf zu input4 ergab PRE3_TAP_EXIT=0 und zeigte den Launcher ohne Einführung auf dem emulierten Bildschirm. Der Rückgabewert allein belegt den visuellen Erfolg nicht. Das echte Gerät erhält die zusätzliche Startregel nicht.

Der Lauf input4 bestätigte einen einzelnen Tipp mit einem vollständigen evdev-Paar. Der Benutzer beobachtete keine Aktion. Beim WLAN las das System nun 316280 Bytes und erhielt ENOEXEC. Der alte Modul-Loader weist SHN_COMMON in kernel/module.c ausdrücklich mit diesem Fehler zurück. tools/rib-module belegt diese Symbole mit einem abschließenden relocatable Link in .bss. Der Neubau hat keine COMMON-Symbole mehr. Für die ersten drei Kontakte vergleicht der Beobachter die rohen Eingabeachsen mit dem sichtbaren OK-Rechteck (x 329–458, y 708–770) und meldet Summen für Beginn, Ende und durchgängigen Treffer. Weder Koordinaten noch Tasten werden gespeichert. Die Prüfung setzt die unveränderte Hochformatansicht voraus.

### WLAN-Hardwarelauf input5

Das Startimage `9980c0df8ca0aa547ec56f37c869e3184a6b5aa33846f9ed0aec72ea83d6db07` wurde direkt aus bootie übernommen. Der Wechsel aus dem laufenden Android input4 dauerte 13,2 Sekunden. Nach dem expliziten Befehl wifi meldete der Kernel erfolgreichen Modulstart, SDIO und Firmwareaktivität. wlan0 erschien und der lokale Supplicant antwortete mit PONG. Eine Netzverbindung, eine IP-Adresse und Datenverkehr sind damit noch nicht bestätigt. tools/rib-result input5 prüft den gesicherten Stand. Beim Start wurden 100 Prozent, 4148 mV und erst 32, dann 33 °C sowohl am A6 als auch im BatteryService gemessen. Die Firmware- und Kalibrierdateien verbleiben lokal.

Im Hardwaretest input5 traf der bestätigte einzelne Tipp auf OK beim Drücken das Rechteck, beim Loslassen lag der zuletzt gemeldete Punkt außerhalb. Der Filter in rib-motion.h verlangt drei unterschiedliche Bewegungen außerhalb einer kleinen Ruhezone, bevor Android einen Wischvorgang sieht. Der lokale Test prüft ruhende Finger, einen wiederholten Sprung, eine Wischbewegung und einen Ausreißer am Ende.

```sh
cc -Wall -Werror tools/test-rib-motion.c -o out/test-rib-motion
out/test-rib-motion
```

Der Befehl tone ist nach dem Neustartversuch deaktiviert. Stattdessen fragt mixer ausschließlich die ALSA-Metadaten der beiden erwarteten Bedienelemente über einen schreibgeschützt geöffneten Control-Deskriptor ab. PRE3_NETWORK meldet nur, ob Scanergebnisse vorhanden sind und ob der Supplicant nach der Verbindung eine IP-Adresse meldet. Der Test übermittelt keine Netzwerknamen und keine Adressen.

### Bedienung und WLAN-Suche im Lauf input6

Mit `0d61b446464b034f14aa977af41920ee1fffbbb8fbd3e7c55ffb8ed313b86caf` bestätigte der Benutzer den Zugang zum Launcher und die sichtbare WLAN-Liste. Die drei ersten erfassten Kontakte lagen laut Diagnose außerhalb von OK. Der genaue Weg aus der Einführung ist damit offen. 16 Kontakte wurden mit 16 Freigaben ohne SYN_DROPPED erfasst. Der WLAN-Dienst antwortete und PRE3_NETWORK meldete Scanergebnisse. Der erste gespeicherte Stand belegt noch keine Assoziation. Der schreibgeschützte Vergleich der Steuerelemente für Stream und den hinteren Lautsprecher war erfolgreich. Beide Namen und die Anzahl der Stream-Parameter stimmen. Die Wiedergabe ist weiterhin gesperrt.

Der gespeicherte Zwischenstand input6 enthält 24 Bestätigungen vom Gerät und 59 vollständige Kontaktpaare ohne gemeldeten Synchronisationsverlust. WLAN-Suche und Supplicant blieben aktiv. Keine Netzverbindung zu diesem Zeitpunkt.

### Audioregler prüfen

Im Folgebuild mix2 löst mixer außerdem einen Android-Dienst unter der System-ID mit Audiogruppe aus. Die JNI-Funktion vergleicht die zwölf Einstellungen in playback mit den angebotenen tinyalsa-Reglern, einschließlich der Wertebereiche. Sie führt keine Schreibzugriffe am Mixer aus und öffnet keinen PCM-Stream. PRE3_AUDIO_CHECK invalid_mask=0 bedeutet passende Regler. Positive Werte sind eine Bitmaske entsprechend dem Index in playback. Der Wert -1 steht für einen fehlenden Mixer und -9999 für eine fehlende Dienstantwort. Der direkte Dalvik-Aufruf in mix1 scheiterte im Emulator mit Signal 11. Der separate Dienst in mix2 lieferte im Emulator den erwarteten Wert -1. tools/system-emulate prüft diese Meldung zusätzlich zum Launcher. Diese Prüfung belegt keine Wiedergabe.

Die optionale zweite Prüfung PRE3_IPV4 fragt nach der WLAN-Assoziation die Schnittstelle wlan0 mit SIOCGIFADDR ab. Der Wert 1 zeigt eine zugewiesene IPv4-Adresse außerhalb der geprüften Sonderbereiche. Der Wert 0 bedeutet keine verwertbare Adresse, -1 einen fehlgeschlagenen Socket-Aufruf. Die Diagnose erzeugt keinen Netzverkehr. Sie belegt weder einen Internetzugang noch die Herkunft der Adresse. tools/test-rib-link.c simuliert die Rückgaben des Kernelaufrufs im isolierten Linux-Container.

Im anschließenden Praxistest unter input6 ließen sich sichtbare Einträge antippen, aber die Einstellungen nicht durch Wischen scrollen. Enter wurde erkannt, der linke Modifier löste die zugeordnete Funktion Zurück aus. Eine funktionierende Texteingabe war damit noch nicht bestätigt.

### Eingabetest

tools/rib-app-build baut eine kleine lokale Android-Anwendung ohne Berechtigungen. Der APK-Schlüssel existiert nur im kurzlebigen Build-Container. Das Textfeld deaktiviert das Speichern des Feldzustands und wird bei onPause geleert. Der Bildschirm setzt FLAG_SECURE. Die Anwendung zeigt Tastendrücke der eingebauten Tastatur und Scrollbewegungen ausschließlich lokal an. Die USB-Auswertung zählt nur Kontakte und Bewegungsschritte des Touchscreens, ohne Koordinaten oder eingegebenen Text. Der Befehl input im überwachten Terminal startet den Test nach dem Launcher. Alternativ ist er als Pre 3 Test im App-Menü sichtbar. tools/system-emulate verlangt zusätzlich den Fensterfokus der Anwendung. Die ersten beiden Firmware-Tasten 100 und 246 sind in dieser Variante ALT_RIGHT und SYM. qemu.hw.mainkeys=0 fordert Bildschirmnavigation an.

Im Lauf drag1 mit SHA-256 `3f8e35beb24b5e42cf09ac00063666d6295dacb3c59603edfb8ba00c9ca11c6a` erschien die NavigationBar auch auf dem Telefon im WindowManager. Das sichtbare OK-Feld liegt im Emulator nun höher. Der separate QEMU-Test bei (394,666) entfernte die Einführung. Der Benutzer sah die neue Test-App und berichtete eine bessere Touchreaktion. Die ersten acht Kontakte wurden ohne Bewegung innerhalb eines Kontakts erfasst. Der schreibgeschützte Hardwaretest meldete PRE3_MIXER stream=1 speaker=1 und PRE3_AUDIO_CHECK invalid_mask=0. Alle zwölf Einstellungen fanden passende Steuerelemente und Wertebereiche. WLAN-Scanergebnisse erschienen erneut. Die Tonwiedergabe bleibt aus.

Der Benutzer bestätigte unter drag1 reguläre Texteingabe, gelegentlich fehlende Buchstaben beim schnellen Tippen und fehlerhafte Alt-Zeichen. Die generische Android-Zeichentabelle enthält kombinierende Akzente auf N und I. Trotz 22 vollständiger Kontakte wurden keine Bewegungsschritte erfasst und die Liste ließ sich laut Benutzer nicht scrollen.

### Direkte Palm-Ereignisse und deutsche Tastatur

tools/rib-keys prüft die lokale libLunaKeymaps.so aus dem Mantaray Doctor und liest die deutsche QWERTZ-Belegung aus der Tabelle bei 0x9210. KL und KCM werden lokal erzeugt. Die Ziffern liegen mit Alt auf @, E, R, T, D, F, G, X, C und V. Alt+A, O, U und S ergeben ä, ö, ü und ß. Alt+N ist das Fragezeichen, Alt+I die schließende Klammer. Im RAM-Build wird die zusätzliche Sperrzeit für benachbarte Tasten von 50 auf 0 ms gesetzt. Der Abfragetakt beträgt 8 statt 32 ms. Die separate Matrixprüfung und Entprellung bleiben unverändert.

Der neue Adapter nimmt im registrierten Ereignisrückruf die vollständigen 16-Byte-Ereignisse der lokalen Palm-Bibliothek entgegen. Zusammengehörige Achsen und der Tastzustand werden als ein Eingabeframe weitergereicht. Beim Loslassen werden die Koordinaten ignoriert. Vor dem Gerätelauf kann der Decoder mit cc -Wall -Werror tools/test-rib-native.c -o out/test-rib-native und out/test-rib-native getestet werden. Die frühere Abtastung interner Felder und ihr Bewegungsfilter sind in dieser Variante inaktiv.

Der optionale Befehl path ist erst nach einem erfolgreichen mixer-Test vorgesehen. Er prüft die stummgeschaltete Audiostrecke bis zum Öffnen und Schließen des PCM-Geräts. Die Schritte 1 bis 7 stehen für Stummschalten, Gerätestart, Streamzuordnung, PCM öffnen, PCM schließen, Stream lösen und Gerät deaktivieren. Kein Schreiben von PCM-Daten. Ein Neustart bleibt möglich.

### Eingabezeit und Bildausgabe

Im Test native1 mit SHA-256 `a8c3795e79932fc7ea53b9bfe95966c124681c327cf949890703e2f2b61529fa` lud Android die deutsche KCM. Der Benutzer bestätigte die Belegung und die grundsätzliche Wischfunktion. Bei zehn abgeschlossenen Kontakten kamen 1211 Bewegungsschritte ohne gemeldeten Synchronisationsverlust an. Die Liste sprang erst beim Loslassen und beim Schreiben gab es sporadische Verzögerungen. Die stumme Audioprüfung erreichte Schritt 4, dann startete das Gerät erneut. Die letzte bestätigte Aktion war der Beginn von pcm_open. Der genaue Systemaufruf innerhalb dieser Bibliotheksfunktion ist offen. Danach bestätigte tools/pre3-return alle 44 App-Manifeste.

Der Palm-Treiber in drivers/input/evdev.c überschreibt bei einem neuen Client den ursprünglich monotonen Zeitstempel mit der Echtzeituhr. Das Palm-spezifische EVIOCSMONO unterscheidet sich vom Android-Aufruf EVIOCSCLOCKID. Android 4.1.2 übernimmt die Zeit in [EventHub.cpp](https://android.googlesource.com/platform/frameworks/base/+/android-4.1.2_r1/services/input/EventHub.cpp) und prüft beim Zusammenfassen von Bewegungen in [InputTransport.cpp](https://android.googlesource.com/platform/frameworks/base/+/android-4.1.2_r1/libs/androidfw/InputTransport.cpp), welche Werte zum aktuellen Bild gehören.

Der Testkernel setzt die monotone Uhr als Standard und unterstützt beide Schnittstellen. PRE3_CLOCK zählt erfolgreiche monotone Uhranfragen und erfolgreiche fb_pan_display-Aufrufe während eines Kontakts. Letztere sind ein Hinweis auf die Übergabe an den Bildschirm, kein optischer Nachweis. Die Test-App erfasst nur aggregierte Verzögerungen, Ereignis- und Zeichenzähler in ihrer RAM-Datei. Der Diagnoseprozess aktualisiert den Bewegungszähler während einer Berührung seltener und veröffentlicht den vollständigen Stand beim Loslassen.

Der RAM-Lauf clock2 mit SHA-256 `30787951ff0fbd65bb76c09d5df401357759673d532bcb5c3c5fc2d1eb7db246` erreichte beim ersten Fokuscheck bereits die Test-App. Der Host hatte nur Launcher als gültiges Fenster erwartet und den USB-Beobachter beendet. Die laufende Android-Sitzung wurde am selben seriellen Anschluss wieder aufgenommen. Für das physische Gerät akzeptiert tools/system-result nun auch das exakte Testfenster. Im Emulator bleibt der Launcher obligatorisch. Der erste Messstand nach Wiederaufnahme hatte vier erfolgreiche Uhranfragen, 71 Framebuffer-Wechsel während Berührungen, acht Testgesten, 72 App-Bewegungen, 67 Zeichenvorgänge bei aufliegendem Finger, keine Ereignisse aus der Zukunft und maximal 32 bzw. 84 ms Verzögerung für Bewegung bzw. Taste. Die beiden Bildzähler haben unterschiedliche Messbereiche. Der Kernel zählt auch außerhalb der App. Die Maxima enthalten keine Hardware-Abtastzeit. WLAN-Suche und USB-Überwachung liefen weiter.

### Scrollen und Eingabetest

Der Nutzer bestätigte mit clock2 direktes Folgen des Fingers und flüssiges Scrollen. In der Test-App wurden 93 Bewegungen, 85 Zeichenvorgänge bei gehaltenem Finger und maximal 32 ms bis zur Zustellung gemessen. Die größte gemessene Tastaturverzögerung bis zur App lag bei 84 ms. Schnelle Wiederholungen derselben Taste gelangen, beim normalen Schreiben gab es noch Aussetzer. Der WLAN-Scan funktionierte, nach „Connect“ war in den Stichproben keine Assoziation nachweisbar.

Der nächste RAM-Kernel übernimmt abgewiesene Tastaturmatrizen nicht mehr als gemeldeten Zustand. PRE3_KEYPAD zählt mehrdeutige Scans, Überläufe und Lesefehler. PRE3_KEY_TIMING misst im Testfeld bis zum Ende von onDraw, nicht bis zur tatsächlichen Displayausgabe. Mehrere Anschläge in einem Bild zählen als ein Bild ab dem ältesten Ereignis. Die Anzeige des Zählers wartet auf eine kurze Eingabepause.

PRE3_WPA liefert eine feste Zustandsbezeichnung und Zähler aus einem zweiten ATTACH-Socket. saved und disabled gelten für die gesamte Liste im flüchtigen Testsystem. joined zählt Assoziationsmeldungen, secured zählt CTRL-EVENT-CONNECTED. Den aktuellen Zustand mit PRE3_LINK und PRE3_IPV4 abgleichen. Nur ein isoliertes Testnetz verwenden. Keine Zugangsdaten protokollieren.

Der stumme Audiotest trennt das Öffnen des PCM-Geräts (4) von INFO (8) und dessen erfolgreicher Rückkehr (9). Danach folgen Schließen (5) und Rückbau der Route (6, 7). Keine Parameter setzen und keine Samples senden.

### kbd1 auf dem Pre 3

Image `cc3514c3191446206bb46626345315ebd75a69a0aca7b1f2f67d00d5708c519b` aus Commit 51691ea. QEMU und physischer Launcher erfolgreich. Der Wechsel aus clock2 in bootie gelang per USB. Im ersten Messabschnitt brauchten 13 von 92 Zeichenzyklen im Eingabefeld über 50 ms, der langsamste 85 ms. Die längste gemessene Zeit bis zur App betrug 29 ms. Alle drei Treiberzähler blieben bei null. Diese Stichprobe erlaubt keine Aussage über physisch nie erkannte Anschläge. Der synthetische Test `tools/test-rib-keypad` prüft den Übergang von einer mehrdeutigen Matrix zu einer eindeutigen Taste. WLAN-Scan, ATTACH und Mixer-Metadaten erfolgreich.

### Automatischer Tastaturtest und Home

Im Systemtest läuft nach dem ersten Launcher-Bild ein einmaliger Test. Bis zum Ende des Tests das Gerät liegen lassen. Die Test-App setzt nur bei aktivem Fenster eine Freigabedatei. Der RAM-Beobachter speist über ein nur für root beschreibbares Geräteattribut 56 synthetische Matrixzustände ein. Dafür gibt es eine getrennte simulierte Tastenhistorie, aber denselben Matrixfilter, dieselben Linux-Ereignisse und dieselbe Android-Tastaturbelegung wie bei manueller Eingabe. PMIC, Kontaktprellen, Interrupts und Matrixauslesen bleiben ungetestet. Der Test verwendet acht M-Anschläge, vier Folgen überlappender A/S/D/F-Tasten, Shift+A und Alt+E. Erwartet werden 28 Drück- und 28 Loslassereignisse und eine exakte Übereinstimmung der 26 Zeichen. Weder der Feldinhalt noch einzelne Tastencodes werden übertragen. Bei Fokusverlust wird der Test beendet. Der Test läuft vor dem normalen interaktiven Betrieb.

PRE3_HOME prüft KEYCODE_HOME über Androids input-Kommando. 1 steht für die Test-App, 2 für den Launcher, 0 für unbekannt. Bleibt die App im Vordergrund, setzt der Test device_provisioned im flüchtigen SettingsProvider und prüft erneut. Der Test umfasst die Behandlung des Home-Ereignisses, die Touchfläche der Navigationsleiste muss separat geprüft werden.

Image `4481ead6f2d3164a73b9dd72c184f080d8a7461764962aa3471fafb7837940bb` erreichte auf dem Pre 3 56 Matrixzustände, 28 Down, 28 Up und exakte Textübereinstimmung. 3 von 28 Bildern brauchten über 50 ms, der langsamste Durchlauf bis zum Ende von onDraw 160 ms. Das bestätigt eine Verzögerung auch ohne mechanische Eingabe. In QEMU und auf dem Gerät blieb die Test-App beim ersten KEYCODE_HOME aktiv. Nach device_provisioned=1 wechselte der Fokus zum Launcher.

Mit dem Folgeimage startet der Befehl `keys` im aktiven --stay-Terminal eine weitere Test-App-Instanz. Nur vom unbenutzten Launcher aus ausführen. Nach dem festen Test tippt Android die Mitte der Home-Schaltfläche (240,764) in der Navigationsleiste (y=728 bis 799) an. PRE3_HOME_TAP soll 1,2,2 liefern. PRE3_PHASE trennt das erste Bild von späteren und misst die Dauer von EditText.onDraw separat. Der Test berührt keine Speicherpartition. System- und Eingabedaten bleiben im RAM.

Image `fde95480be9fe074b192971ea8034b791e12ce661bf2ef296a350d5836b68fcb` hat den Emulator und vier reale Durchläufe bestanden. Alle 112 Drück- und 112 Freigabeereignisse sowie vier vollständige Textvergleiche waren korrekt. Alle drei Tipps auf Home brachten den Launcher zurück. Die Angaben sind Millisekunden ab dem Zeitstempel im Treiber bis zum Ende von EditText.onDraw. Die letzte Spalte misst nur die Laufzeit des Zeichnens im Feld.

| Durchlauf | Erstes Bild | Weitere Bilder maximal | Weitere über 50 ms | Zeichnen maximal |
| --- | ---: | ---: | ---: | ---: |
| Direkt nach Start | 170 | 116 | 2 | 6 |
| Wiederholung | 42 | 42 | 0 | 3 |
| WLAN-Scan aktiv | 52 | 28 | 0 | 3 |
| WLAN-Scan aktiv | 62 | 43 | 0 | 13 |

Für die ursprünglichen Aussetzer bleibt der Vergleich mit echten Eingaben wichtig. Die künstlichen Zustände haben feste Abstände und überspringen das elektrische Scannen. Das aktive WLAN war bei den beiden letzten Durchläufen nicht mit einem Zugangspunkt verbunden.

### PCM öffnen

keys3 erreichte bei stummem Lautsprecher die Stufen 1 bis 4, aber keine Rückkehr aus open vor dem USB-Abbruch. Das Originalsystem meldet AIF1 als PCM 0 und verwendet device=hw:0 im PulseAudio-Sink. Nach der automatischen Rückkehr waren alle 44 App-Manifeste unverändert. Die Zeit bis zum Abbruch ist mit dem 15-Sekunden-Paniktimeout vereinbar. Sie beweist die Ursache nicht.

Der RAM-Patch rib-pcm fügt im Schlafkontext des Öffnens eine optional aktivierte Diagnose ein. Ohne Aktivierung keine Wartezeit. Nur nach erfolgreichem mixer erlaubt path einmal pro Start die stumme Prüfung. Phase 1 bis 4 stehen für den ALSA-Einstieg und das Binden des Substreams, 5 für die Vorbereitung der Beschränkungen, 6 bis 9 für den Übergang in ASoC, 10 bis 13 für den MSM-Treiber, 14 bis 17 für Codec und Formatabgleich, 18 und 19 für die abschließende ALSA-Prüfung und Rückkehr. Pro Phase werden 120 ms zum Auslesen eingeräumt. tools/rib-path-result prüft Stufen, Phasen, Rückgabewert und nachfolgendes Lebenszeichen. Der Test sendet keine Samples.

pcm1 (41015622a97dd9691b926ae613282810886c76fedad8dd3f636777cb373a5091) meldete die Phasen 1 bis 5. Der nächste Aufruf ist snd_pcm_hw_constraints_init. In der ARM-Ausgabe von GCC 12 folgt auf den Aufruf von memset ein add r3,r0,#32 und ein Vergleich mit dem Ende der drei Masken. Die Routine in arch/arm/lib/memset.S schreibt acht Bytes mit stmneia r0! und liefert dadurch einen um acht erhöhten Zeiger. Die Schleife erhöht den Zeiger effektiv um 40 statt 32 Bytes und verfehlt das Ende bei 96. Mit -fno-builtin-memset wird der Zeiger im geprüften Objekt in r6 unabhängig vom Rückgabewert um 32 erhöht. Die Änderung gilt nur für den Kernel des RAM-Systemtests. Die Rückkehr nach webOS wurde mit 44 passenden Manifesten bestätigt.

### Installation im internen Speicher

Seit dem Abend des 19.12.2026 startet Android 4.4, siehe „Android 4.4 fest installiert“. Android 4.1.2 liegt weiter daneben. Dieser Abschnitt beschreibt 4.1.2.

Seit dem 19.12.2026 startet Android 4.1.2 aus dem internen Speicher. Der Nutzer hat das Löschen des webOS-Medienbereichs freigegeben. Der Kernel lässt Schreibzugriffe nur auf /boot und diesen Bereich zu. `tools/test-rib-storage` probt die Installation an einer Kopie und vergleicht die übrigen Bereiche Byte für Byte.

Eine neue Version zuerst mit `--allow-install` aus dem RAM starten und testen. `install` behält die Daten. Danach `recover`, ein Start mit `--internal --allow-install`, `boot-android` und `webos` für den Neustart. `storage` nicht direkt vor `install` aufrufen. Der dabei absichtlich abgelehnte Schreibzugriff lässt das nächste fsync fehlschlagen. Ohne Neustart verbindet `tools/pre3-cycle system SHA256 --attach --stay`.

### Uhr

Die Uhr des Modems beginnt nach jedem Neustart im Januar 2010. Dieser Kernel kann sie nicht stellen. Der Sekundenzähler im PM8058 läuft dagegen über Neustarts weiter. Der Kernel bietet ihn nur lesend unter /sys/module/pmic8058/parameters/counter an. /data/rib-clock enthält den Abstand zur richtigen Zeit, der vor dem Start von Android angewendet wird. Ohne nutzbaren Zähler gilt die zuletzt gespeicherte Zeit.

Installiert ist Image `7a33f170f6e612f9964888177959e61eb7050bfde9208c9999f2547392ce87c1`. Nach einem Neustart aus dem internen Speicher meldete PRE3_CLOCK_SET eine Abweichung von 0 Sekunden zum Mac (`off`). Der Mac sendet die Zeit erst nach dem ersten Lebenszeichen, weil das startende Telefon sie sonst verspätet liest und dadurch falsch stellt. Zeitabgleich über WLAN und ein Start nach Akkuentnahme sind nicht geprüft.

### Schlafmodus

Eine USB-Verbindung zum Computer hält das Telefon wach. `sleep` trennt sie, schaltet das Display ab, lässt das Modem nach 20 Sekunden wecken und verbindet sich wieder. `sleeplog` liest den letzten Bericht erneut. Diese Fehler verhinderten den Schlaf oder das Aufwachen:

- Näherungssensor (GPIO 18) und Akkuchip (GPIO 51) weckten das Telefon nach wenigen Sekunden.
- Die Aufwachroutine lag im zweiten Megabyte des Kernels. Palm bildet nur das erste ab. Das Telefon startete deshalb neu, statt aufzuwachen.
- Die Displayverbindung galt beim Aufwachen bereits als eingeschaltet. Das Display erhielt keinen Einschaltbefehl und blieb bei leuchtendem Hintergrund schwarz.

Touchscreen und Beleuchtung teilen sich den Spannungswandler LM3528. Palms Treiber schaltet das Licht nicht aus, solange der Touchscreen Strom braucht. Das Lichtmodul bittet deshalb vorher das Touch-Programm, HidSuspend aus Palms Plugin aufzurufen und die Versorgung freizugeben. Nach dem Einschalten startet HidResume den Touch-Chip neu. Ohne diesen Neustart reagierte er nicht mehr.

`dark` schaltet das Display zehnmal aus und ein. Image `7a33f170f6e612f9964888177959e61eb7050bfde9208c9999f2547392ce87c1` wurde dabei zehnmal dunkel, ohne verweigertes Ausschalten und ohne Phantom-Berührung. Der Nutzer bestätigte ein ganz dunkles Display und einen danach reagierenden Touchscreen.

Image `ed450881284d35517563fa6b6a82c37d42541a6b788aa2b6044b55a379e72b2e` schlief 20 Sekunden, wachte durch den Timer auf und schaltete Beleuchtung und Display ein. Vom simulierten Tastendruck bis zur Beleuchtung vergingen 455 ms. Der Nutzer bestätigte danach ein farbiges Bild. Das Einschalten per Taste empfand er im installierten System als verzögerungsfrei. Das Wecken über die Tastatur, Android-Wecker und der Verbrauch über Nacht sind nicht gemessen.

### Linux 3.4

Ziel ist Android 4.4. Grundlage ist der 3.4.82-Kernel der Xperia-Telefone von 2011 (`pre3-kernel34.lock`), die denselben Chip MSM7x30 haben. `tools/rib-kernel34` baut daraus ein Testimage, `tools/rib34/` enthält die Platinendatei, die Konfiguration und das erste Programm. `tools/rib-try34 SHA256` startet es einmal aus dem RAM, wenn das Telefon in bootie ist.

`tools/rib34/mmc-lock.h` lässt nur eine feste Liste von Befehlen an den Chip des internen Speichers. Schreiben ist nach dem Start gesperrt. Freigeschaltet erreicht es nur `/boot`, den Platz von Android 4.4 und den Datenbereich. `cc -o /tmp/t tools/test-rib-mmc-lock.c && /tmp/t` prüft die Grenzen auf dem Mac. `rib-try34` startet kein Image ohne diese Sperre. Nach 90 Sekunden startet es selbst neu, danach kommt das installierte Android.

Erster Start am 19.12.2026 mit Image `392b6d0a5958a36cfa36fe9a9c717b953e4f29e46beb32127c162d1a125564f8`: Linux 3.4.82 meldete sich über USB. 458 MB Arbeitsspeicher, Modemverbindung, Takt- und Spannungssteuerung, Modemuhr und USB mit 480 Mbit/s arbeiten. Das Telefon kehrte selbst ins installierte Android zurück.

Unterschiede zur Xperia-Platine: Der gemeinsame Speicher mit dem Modem liegt bei 0x0FF00000 statt 0x00100000. Die Speicherliste kommt von bootie. Palms Modem kennt den festen Speichertakt (Uhr 111) nicht, daran scheiterte zuerst die DMA-Einheit; der Kernel übergeht diese Anforderung jetzt.

Interner Speicher am 19.12.2026 mit Image `b54b3d074345de79adea4b0f8c5819982dec01a41ae4c0f534406e719c19c76f`: Alle 84525056 Bytes des installierten Systems stimmen mit der Prüfsumme überein, gelesen mit 36 MB/s. Öffnen zum Schreiben und ein unbenutzter Befehl wurden abgelehnt.

Display am 19.12.2026 mit Image `9f657b7f14b3a7f03abe8bd80dce6b72c1ab7ffb2eb3c1cd981d6d7bd16c6196`: Der Displaychip antwortet (Kennung 0x6), 120 Testbilder liefen mit 59,6 pro Sekunde, Aus- und Einschalten meldete keinen Fehler. Das Testbild zeigt einen weißen Rahmen, Streifen in Rot, Grün und Blau, Graustufen und einen wandernden weißen Block.

Zwei Fallen: Sonys Kernel vergrößert die Befehlspakete zum Display, den Speicher dafür aber nur mit `CONFIG_SEMC_PLATFORM`; sonst passt ein einziger Befehl hinein und das Einschalten hängt. Der Bildspeicher darf erst in `init_early` angefordert werden. Bleibt ein Testimage vor dem USB-Start hängen, zeigt der Mac weiter „bootie“ an, aber `novacom -l` bleibt leer; dann hilft nur der Akku. Hängt ein Treiber später, startet ein Zeitgeber das Telefon nach 130 Sekunden neu.

#### Selbsttest ohne Finger

Das Testimage prüft Tasten und Touch selbst, niemand muss das Telefon anfassen. Das Ergebnis steht als `RIB34_SELF result … PASSED` oder `FAILED` in `out/pre3/k34/serial.log`. Die Prüfschnittstellen gibt es nur mit `CONFIG_RIB_TEST`:

- `/sys/kernel/debug/rib_test` drückt Tasten. `pin 43 1` oder `column 2 1` macht aus dem Pull-up der Leitung einen Pull-down, sie liegt dann wirklich auf Masse. `0` lässt los. Geprüft wird damit alles ab der Leitung. Eine Tastaturspalte betrifft immer fünf Tasten zugleich. Schalter, die in der aktuellen Stellung schon geschlossen sind (Lautlos, Schieber zu), lassen sich so nicht betätigen; der Test vergleicht dann nur ihren gemeldeten Zustand.
- `/sys/kernel/debug/ctp_replay` schickt Bytes durch den Sender der seriellen Schnittstelle und im Chip zurück in den Empfänger. Wer `/dev/ctp_uart` offen hat, bekommt sie wie vom Touch-Chip. Der Test baut daraus Bilder mit einem Finger. Palms Programm macht daraus Berührungen, deren Ort geprüft wird. Nicht geprüft sind der Touch-Chip selbst und das Glas.

Lauf am 19.12.2026 mit Image `1eccc69f749a0997bf3947feedc07c42654a90f5cb75689caf0cd41ad60e090d`: 22 von 22 Prüfungen bestanden, darunter fünf Berührungen und einmal Wischen.

Format der Touch-Daten: `FF` trennt Pakete, `FE 00` und `FE 01` stehen für `FE` und `FF`. Ein Bild besteht aus 16 Paketen `43`, Nummer (Bit 7 beim ersten), 8 Werte, einem Paket `45` mit 16 Werten und einem Paket `47`, Länge, Zeit in 5 ms. Die Werte sind schon das Signal, in Ruhe also 0. Palms Programm verwirft ein Paket, das in zwei Teilen ankommt. Der Empfänger gibt Daten deshalb erst frei, wenn die Leitung still ist.

Images über 4,1 MB lehnt `rib-try34` ab: Eines mit 6,7 MB hängte bootie auf, bis der Akku entnommen wurde.

#### Android 4.4 aus dem RAM

`tools/rib-pack44` baut aus dem Android-4.4.2-Image des SDK ein Paket für den Pre 3 (`out/pre3/k44/payload`). Vorher nötig: `tools/rib-gfx 19`, `tools/rib-adapter` und `tools/rib-kernel34`. `tools/rib-try34 SHA256 --android DATEI` startet den Kernel und schickt das Paket über USB, 122 MB in 26 Sekunden. Android ist weitere 42 Sekunden später bereit. Auf dem Telefon wird nichts gespeichert.

In DATEI steht ein Schritt pro Zeile: `ready`, `sleep N` (warten), `nap N` (Telefon schläft N Sekunden), `run BEFEHL`, `tap X Y` (künstlicher Finger) und `screen NAME` (Bild aus dem Bildspeicher). Nach `follow` bleibt Android an und führt Zeilen aus, die später dazukommen, bis `end`. Protokolle und Bilder liegen in `out/pre3/k44`. Sie können Namen und Adressen von WLAN-Netzen enthalten und bleiben lokal. Android 4.4 kennt weder `wc`, `tail`, `head` noch `sed`.

Lauf am 19.12.2026 mit Image `af6d7e5b4072b9090f163520e65d9ecf6a7c45eda62e066244f928e1b3d5d512`: Launcher, Einstellungen, Rechner, App-Wechsel und Browser laufen. Der Browser startet in 2,8 Sekunden, die WLAN-Einstellungen zeigen nach einer Sekunde elf gesicherte Netze. Keine Abstürze, keine abgelehnten Grafikpuffer. Eine WLAN-Verbindung ist noch nicht geprüft, weil auf dem Telefon kein Netz gespeichert ist. Ein im installierten Android gespeichertes Netz wird beim Start übernommen.

Fallen:

- Ohne `device_provisioned=1` gilt das Telefon als gesperrt und der Browser beendet sich wortlos. `rib-wifi44.sh` setzt den Wert.
- Ab Android 4.4 bekommt SurfaceFlinger eigene Puffer über einen anderen Prozess zurück. Das Grafikspeichermodul muss sie dann neu einblenden, sonst fehlen die Vorschaubilder.
- Palms wpa_supplicant 0.6.10 kennt die Befehle von 4.4 nicht (`IFNAME=`, `BSS RANGE=`). `rib-signal.c` übersetzt sie, `tools/test-rib-signal` prüft das ohne Telefon.
- Der AR6003 hat keinen beschriebenen OTP-Speicher. ath6kl überspringt ihn und startet die Firmware an der festen Adresse `0x945d00`.

#### Android 4.4 fest installiert

Seit dem 19.12.2026 startet das Telefon Android 4.4.2 mit Linux 3.4 aus dem internen Speicher. Android 4.1.2 wurde nicht überschrieben.

| Bereich (Sektoren) | Inhalt |
|---|---|
| 1067648 bis 1133183 | `/boot`: Kernel von webOS, 4.1.2 (`uImage-rib`) und 8.1 (`uImage-rib81`, vorher `uImage-rib44` für 4.4). Der Link `uImage` wählt aus. |
| 3099392 bis 3623679 | Android 4.1.2, für Linux 3.4 gesperrt |
| 3623680 bis 4147967 | Android 4.4: Kopf mit Prüfsumme, Zähler der Startversuche, System |
| 4147968 bis 14437119 | gemeinsames Dateisystem für Daten. 4.1.2 nutzt es direkt, 4.4 nur den Ordner `android44`. |

**Notausgang:** Jeder Start zählt, bis Android bereit ist. Nach drei unfertigen Starts, oder wenn das System fehlt, schaltet `tools/rib34/internal.h` auf 4.1.2 zurück. Hängt der Start, löst nach 300 Sekunden ein Zeitgeber den Neustart aus. Bleibt der Kernel hängen, bevor sein erstes Programm läuft, wird nicht gezählt.

`tools/rib-kernel34` baut zwei Images mit demselben Kernel: `Pre3-34.uImage` für Tests aus dem RAM und `Pre3-34-internal.uImage` für das installierte System. Neue Version aufspielen:

1. `tools/rib-try34 --attach DATEI` mit `recover` bringt das laufende 4.4 in den Bootloader.
2. `tools/rib-try34 SHA256 --android DATEI` mit `ready`, `install`, `boot44`, `restart`. Ändert sich nur der Kernel, reicht `boot44` im laufenden System.

`tools/rib-try34 SHA256 --internal DATEI` startet das installierte System mit einem Kernel vom Mac, ohne `/boot` zu ändern. `boot41` stellt auf 4.1.2 um. `compare` nennt Prüfsummen der Bereiche, die sich nicht ändern dürfen, und versucht drei verbotene Schreibzugriffe. `install` immer vor `compare`: Nach abgelehnten Schreibzugriffen meldete die nächste Installation einen Fehler, obwohl die Daten stimmten.

**Über USB hat der angeschlossene Computer volle Rechte auf dem Telefon**, ohne Rückfrage und auch bei gesperrtem Bildschirm (`run BEFEHL`). Das ist für die Entwicklung gedacht.

Geprüft am 19.12.2026 mit System `49bb4d63b3d787ba3a4b6675bfeceed6836f0035ea9714add794e845ff60f226` und Kernel `3813ac352cf2494aaf891153e9d59ce45ea542c90ecdae0633cc593fda3a3a64`:

- Vom Neustart bis zum USB-Signal 18 Sekunden, nach rund 30 Sekunden ist Android bereit. Daten überleben den Neustart, das Dateisystem wird beim Herunterfahren sauber abgemeldet.
- Das WLAN verbindet sich nach dem Start und nach zwei Schlafphasen innerhalb weniger Sekunden. Beim ersten Start wurde das in 4.1.2 gespeicherte Netz übernommen.
- Vorher schlief das Telefon knapp 29 Minuten. Der Nutzer weckte es mit der Einschalttaste.
- Drei vorgetäuschte Fehlstarts führten von selbst zu Android 4.1.2.
- Partitionstabelle, bootie, LVM-Angaben und Android 4.1.2 sind nach Installation und Betrieb unverändert.

Fallen:

- Android schaltet das WLAN schon beim Start ein. Wird der Chip erst danach geladen, bleibt es ohne Verbindung.
- In `/boot` ist kein Platz für zwei neue Kernel. `boot44` stellt deshalb zuerst auf 4.1.2 um und ersetzt dann die Datei.
- Android wartet beim Herunterfahren nur auf Laufwerke unter `/dev/block`.
- Das Dateisystem meldet, dass eine Prüfung mit e2fsck fällig ist. Sie ist noch nicht gelaufen.

Nicht geprüft: Start ohne USB-Kabel, Ausschalten und Wiedereinschalten, Verbrauch im Alltag.

#### Akku und Laden

`tools/rib34/rib_power.c` liest alle fünf Sekunden Stand, Spannung, Strom und Temperatur aus dem A6. Von Palms rund 7100 Zeilen ist der größte Teil zum Neubeschreiben der A6-Firmware da; das fehlt hier mit Absicht. Alle Werte zeigt `/sys/kernel/debug/rib_power`.

**Ohne Steuerung lädt das Telefon nicht.** Der SMB339 macht aus der USB-Spannung die Versorgung des Telefons. In den Akku fließt erst Strom, wenn ein Schalter im Leistungschip PM8058 geschlossen ist (Modembefehl `PCOM_CUSTOMER_CMD1`, bei Palm `battfet` in `board-rib-charging.c`). Unter webOS tat das nur das Programm `powerd`. Unter Android 4.1.2 tut es niemand: Der Akku fiel vom 18. zum 19.12.2026 trotz USB von 100 auf 95 Prozent, nach den Läufen mit Linux 3.4 auf 51 Prozent.

`tools/rib34/rib_charge.h` entscheidet nach den Grenzen aus `powerd` von webOS 2.2.4:

| Lage | Folge |
|---|---|
| 0 °C oder kälter, 57 °C oder wärmer | lädt nicht |
| ab 50 °C | nur bis 3,97 V |
| ab 45 °C | Ende ab 4,14 V bei unter 80 mA |
| sonst | voll ab 4,141 V bei unter 40 mA, jeweils 28 Sekunden lang |
| voll | lädt erst unter 95 Prozent wieder |
| über 120 Prozent der Kapazität gezählt | Fehler, aus bis das Kabel gezogen wird |
| drei Messungen fehlen | aus (nicht von Palm) |

Die Spannung begrenzt der Leistungschip auf 4,2 V, den USB-Strom der SMB339 auf 550 mA. Während des Ladens schläft das Telefon wie unter webOS nicht ein, weil sonst niemand misst.

Geprüft am 19.12.2026: `tools/test-rib-charge.c` spielt 382 Fälle auf dem Mac durch, auch eine ganze Ladung. Auf dem Telefon flossen nach der Freigabe rund 235 mA bei 32 °C, der gezählte Inhalt stieg in einer Minute von 600 auf 620 mAh. `echo 0 > /sys/module/rib_power/parameters/charging` schaltet das Laden ab. Nicht geprüft: eine Ladung bis voll, Netzteil (lädt ebenfalls nur mit 550 mA), Abziehen des Kabels, Kälte und Hitze am echten Akku.

#### Schlafmodus in 3.4

`nap N` trennt USB, schaltet das Laden ab, drückt die Einschalttaste und lässt das Modem nach N Sekunden wecken. Danach verbindet sich das Telefon wieder und schickt seinen Bericht (`/data/rib-nap`). `nap 0` probt nur: Alle Stufen laufen durch, aber der Prozessor bleibt an. `echo 1 > /sys/module/rib_pmtest/parameters/wake` durchläuft allein den Aufwachcode, USB bleibt dabei verbunden.

Was den Schlaf verhinderte (`tools/rib34/patch-sleep`):

- Nach dem Schlaf startet der Prozessor an der echten Adresse 0. Linux 3.4 legt Platzhalter an, die wie eine Einblendung dieser Adresse aussehen. Der Kernel schrieb das Sprungziel deshalb ins Leere und stürzte ab, während das Display schon aus war.
- Meldet sich der WLAN-Chip, bevor sein Treiber wieder wach ist, setzt der Treiber eine Schlafsperre. Die gibt es sonst nur bei Telefonen mit eigener Weckleitung für das WLAN. Ohne sie startete das Telefon beim Aufwachen neu, aber nicht jedes Mal.
- Der WLAN-Chip behält im Schlaf seinen Strom. Der Kernel suchte ihn danach trotzdem wie eine neue Karte und fand ihn nicht.
- Die Displayverbindung wurde wie in Palms Kernel doppelt eingeschaltet.

Der Kernel richtet den Prozessor nach dem Schlaf außerdem so ein wie Palms Kernel. Ob es ohne das ginge, ist nicht geprüft.

Geprüft am 19.12.2026 mit Image `91c2d78db9a7950727bf21efd717474b0b51b89d46e0b00cba08f9af4c1316ae`: 14 Läufe von 10 bis 30 Sekunden hintereinander, ohne Absturz. Die neue WLAN-Sperre wurde in den ersten acht neunmal gebraucht. Das Display geht 0,1 Sekunden nach dem Tastendruck an. In sechs gemessenen Läufen antwortete der Router nach höchstens rund sieben Sekunden wieder.

Offen: Nach drei der ersten acht Läufe kam auf die WLAN-Prüfung innerhalb einer Minute keine Antwort, danach ging es von selbst wieder. Der Grund ist unbekannt. Beim Aufwachen meldet der Kernel `rib: touch supply failed`; der Touchscreen reagiert nach dem Schlafen trotzdem, das bestätigte der Nutzer am 19.12.2026. Nicht geprüft sind Wecken durch Tastatur oder Wecker, lange Schlafzeiten und der Verbrauch.

#### Protokoll nach einem Absturz

Palms Startprogramm reserviert Speicher für vier Protokolle und nimmt bei jedem Start das nächste. `rib_klog.c` schreibt alle Kernelmeldungen hinein, auch während des Einschlafens. Nach einem selbst ausgelösten Neustart stehen sie in `/sys/kernel/debug/rib_klog`. Der Neustart mit Einschalttaste und Lautlosschalter löscht sie. Das Protokoll enthält die Gerätekennung `nduid`, sie darf nicht weitergegeben werden.

#### Ton

Der Ton läuft vom Android-Mischer über den Signalprozessor (DSP) zum Codec Wolfson WM8958. `tools/rib34/rib_sound.c` meldet die Geräte an, `rib_card.h` gibt dem Codec seinen Takt, `patch-sound` ändert die Treiber und `tools/rib-audio.c` ist das Tonmodul für Android.

**Der Lautsprecher bleibt in Tests stumm.** Solange `/data/rib-mute` existiert, läuft alles außer dem Ausgang. `rib-pack44` legt die Datei bei jedem Start an. Nach `run rm /data/rib-mute` ist die nächste Wiedergabe hörbar, sobald der Kanal einmal geschlossen war (drei Sekunden Ruhe).

Geprüft am 19.12.2026 mit Image `100262cbf66ae4bcd94790112d050266caa2d904a613f4f019260536eb26d785`, alles stumm:

- `/system/rib/sound-test` schickt zwei Sekunden Stille direkt an den Treiber: 1,98 Sekunden, keine Lücke.
- `RibTone play SEKUNDEN PEGEL` (`/system/rib/tone.jar`) spielt 440 Hz über AudioTrack. Wandler, Takte und Lautsprechertreiber des Codecs schalten sich dabei ein. Seine Signalerkennung (Register 0x732, Bit 9) schlug in drei Läufen mit Ton an und in zwei Läufen mit Stille nicht.

Am 19.12.2026 hörte der Nutzer den Testton aus dem Lautsprecher, mit den vorsichtigen ersten Werten (Lautstärke 40, ohne Verstärkung) aber sehr leise. Seitdem setzt das Tonmodul Palms Werte aus `msm_media_case`: Lautstärke 51, Verstärkung 5, dazu Entzerrer und Pegelbegrenzer. Das sind rechnerisch 18,5 dB mehr. Die Register bestätigen die Werte, und der Nutzer beurteilt die Lautstärke als normal.

Mikrofon, Kopfhörer, Hörmuschel und Telefonate sind nicht angebunden.

Fallen:

- Der Treiber fand „Stream“ über die Nummer 2. Mit den Reglern des Codecs ist es eine andere, er sucht jetzt den Namen.
- Dieser Kernel legt keine Anschlüsse für die Tonbusse an. Der Codectreiber erwartet sie, und nach dem ersten unbekannten Namen fehlten alle weiteren Verbindungen.
- Der DSP-Treiber ersetzte die Funktionen der Tonschicht durch eigene. Der DSP spielte dann pünktlich, aber der Codec blieb aus. Die Dauer der Wiedergabe beweist deshalb allein nichts.
- Der DSP muss wie bei Palm im Modus 6 starten, nicht im Sparmodus 0.
- Beim Schließen wartet der Treiber höchstens eine halbe Sekunde. Palms Treiber konnte dort hängen.

| Teil | Stand in 3.4 |
| --- | --- |
| Ton | Lautsprecherweg läuft bis in den Codec, stumm geprüft; Mikrofon und Kopfhörer fehlen |
| Interner Speicher | liest und schreibt, nur in den Bereichen von Android 4.4 |
| Grafikchip | läuft, Android 4.4 zeichnet mit dem Adreno 205 |
| WLAN | ath6kl läuft; am 19.12.2026 mit dem gespeicherten Netz verbunden, kein Paketverlust (4 Pings zum Router, 3 ins Internet), Browser lädt eine HTTPS-Seite |
| Tastatur, PM8058 | läuft, alle 35 Tasten ohne Finger geprüft |
| Display nt35560 | läuft mit 60 Bildern pro Sekunde, Testbild am Telefon bestätigt |
| Displaylicht LM3528 | Palms Treiber läuft, geht zum Schlafen aus und danach wieder an |
| Schlafmodus | läuft, das WLAN kommt danach zurück; Touch nach dem Aufwachen vom Nutzer bestätigt, Verbrauch nicht geprüft |
| Tastenlicht LM8502 | eigener kurzer Treiber `rib_keylight.c`: leuchtet beim Öffnen des Schiebers und beim Tippen, geht nach 10 Sekunden aus. Mit künstlichem Tastendruck am 19.12.2026 geprüft |
| Helligkeit | Android 4.4 regelt die Beleuchtung über `lights.rib.so`; fünf Stufen von 8 bis 100 Prozent geprüft |
| Touch | eigener kleiner Empfänger statt Palms serieller Treiber, mit nachgebildetem Finger geprüft |
| Tasten und Schieber | laufen, ohne Finger geprüft (siehe Selbsttest) |
| Akkuchip A6, Ladechip SMB339 | eigener Treiber: Akkustand und Laden am USB; Ladestation (Touchstone) fehlt |

Fehlende Treiber liegen im Palm-Kernel 2.6.32 als Quelltext vor.

### Android 8.1

Seit der Nacht zum 20.12.2026 ist LineageOS 15.1 fest installiert und startet ohne Rechner, erst mit Linux 3.4.113, seit dem Abend des 20.12.2026 mit 4.9.337. Es liegt im Datenbereich im Ordner `android81`, der Kernel als `uImage-rib81` in `/boot`. Dafür musste dort der Kernel von 4.4 weichen. Die Daten von 4.4 sind seit dem 20.12.2026 gelöscht. Sein Systembereich bleibt unverändert stehen, weil dort auch der Zähler der Startversuche liegt, den 8.1 braucht. Nach drei unvollständigen Starts schaltet das Telefon von selbst auf Android 4.1.2 zurück.

1. `tools/rib81/sync` lädt die Quellen in das Docker-Volume `rib-a81`.
2. `tools/rib81/build systemimage` überträgt Gerätebeschreibung und Änderungen (`prepare`) und baut.
3. `tools/rib81/pack` erzeugt das Paket. Haben sich seit dem letzten vollen Paket nur Inhalte geändert, entsteht stattdessen ein kleines Zusatzpaket. `pack full` erzwingt das volle Paket.
4. `tools/rib-kernel34 n` baut den Kernel.
5. `tools/rib-try34 SHA256 --android81 DATEI` startet vom Bootloader aus, zum Testen: stumm, immer wach und mit vollständigem Protokoll. Die Benutzerdaten bleiben erhalten, mit `RIB_FRESH=1` beginnt Android von vorn.
6. Der Schritt `boot81` in DATEI installiert den Kernel. Danach startet genau das System, das zuletzt übertragen wurde. Für den Alltag vorher `pack full` benutzen.
7. `tools/rib-try34 --attach DATEI` spricht mit dem laufenden, installierten Android.

Ein volles Paket ist rund 310 MB groß. Das Telefon packt es einmal in die 670 MB große Datei `system.img` aus, das dauert knapp fünf Minuten. Beim Start hängt `internal.h` die Blöcke dieser Datei direkt als eigenes Laufwerk ein (`RIB34_MAP`). Über ein Loop-Gerät läge alles doppelt im Speicher.

Überholte Messung, erster Start mit voller Übertragung und neuen Daten 328 Sekunden ab Übertragungsende, danach 55 Sekunden. Mit Zusatzpaket vergehen vom Bootloader bis zum fertigen Android 64 bis 66 Sekunden.

| Messung | Anfangs | Jetzt |
|---|---|---|
| Einstellungen, Kaltstart (Median aus 5) | 2,1 s* | 1,2 s |
| Rechner | 2,3 s* | 1,2 s |
| Uhr | 3,6 s* | 2,4 s |
| Browser | 6,9 s | 3,3 s |
| Erster Start mit leerem Programm-Cache | 172 s | 45 s |
| Nachgeladene Speicherseiten unter Last | rund 1.300 pro Sekunde | rund 450 im ganzen Testlauf |
| Scrollen in den Einstellungen | – | 16,7 ms Bildabstand im Median, 17,5 ms im Mittel |
| Prozessortakt im Leerlauf mit Bildschirm | – | 122 MHz in 92 % der Zeit |

\* einzelne Messung unter Speichernot.

Dauertest am 20.12.2026 auf dem installierten System, 60 Minuten mit 44 Runden (Einstellungen mit Scrollen, Uhr, Rechner, Browser mit einem neuen Link je Runde, App-Wechsel, alle vier Runden eine Minute Pause):

| | Vor der Browser-Korrektur | Danach |
|---|---|---|
| Browserstart aus dem Hintergrund | 0,9 bis 9,0 s | 0,3 bis 0,8 s |
| Offene Browserseiten am Ende | 35 | 4 |
| Nachgeladene Speicherseiten in der Stunde | rund 520.000 | rund 14.000 |
| Höchste Akkutemperatur | 36 °C | 35 °C |
| Abstürze | 0 (im Lauf davor 2) | 0 |

Danach schlief das Telefon 600 von 600 Sekunden am Stück, WLAN war nach dem Aufwachen wieder verbunden. Der freie Auslagerungsspeicher sank in der Stunde von 165 auf 108 MB. Ob er sich über viele Stunden fängt, ist nicht geprüft. Die Werte vor der Korrektur starteten den Browser etwas anders als das Symbol.

| Funktion | Ergebnis am 20.12.2026 |
|---|---|
| Bild | in Bildschirmfotos ohne Störungen, auch mit Browser und Tastatur; am Gerät noch nicht bestätigt |
| Touch | nachgestellter Finger und Wischgesten kommen an |
| Tastatur | alle sieben Spalten liefern Tasten |
| WLAN | verbindet mit dem gespeicherten Netz, Empfangsstärke wird angezeigt |
| Sensoren | Beschleunigung, Kompass, Helligkeit und Annäherung liefern Werte; Drehen von Hand und Kompass-Abgleich ungeprüft. Einen Gyrosensor gibt es nicht |
| Mikrofon | nimmt mit `rib-mic` und in der Aufnahme-App auf (WAV, 44,1 kHz, ohne Aussetzer) |
| Ton | Wiedergabe läuft bis zum Treiber, hörbar noch ungeprüft |
| Laden | wird erkannt |
| Frontkamera | Sucher mit 30 Bildern pro Sekunde, Foto als JPEG mit 640x480. Bild aufrecht (`persist.rib.camera.angle`, 270). Kein Video |
| Rückkamera | MT9P013, Foto mit 2592x1944 in gut zwei Sekunden, Autofokus meist unter zwei Sekunden, Belichtung und Weißabgleich rechnet `camera/raw.h`. An einem echten Motiv geprüft: scharf, aufrecht, nicht gespiegelt; Wechsel zur Frontkamera in beide Richtungen. Der Empfänger nimmt 8 Bit nur über eine MIPI-Leitung an. Belegt ständig 5 MB Speicher. Kein Video, kein Blitz |
| GPS | Empfänger im Modem sucht und meldet jede Sekunde, geht beim Verlassen der App aus. Im Haus keine Satelliten, eine Position im Freien ist ungeprüft |

Offen: Telefonie, Bluetooth und Kopfhörer. Der Kernel 3.4.113 hat die alte Weckerschnittstelle nicht mehr, deshalb läuft Android 4.4 nur mit 3.4.82. USB-Zugriff mit Root-Rechten ist noch an und muss vor dem Alltag abgeschaltet werden.

Fehler, die leicht wiederkommen:

- Android 8 schreibt beim Aufwachen kein `on` nach `/sys/power/state`. Ohne die Ergänzung in `libsuspend` bleibt der Bildschirm nach dem Schlaf dunkel.
- Eine `.kl`-Datei mit der Markierung `WAKE` wird als Ganzes abgelehnt, der Einschaltknopf wirkt dann als „Ende“-Taste.
- Das feine Rauschen in Farbverläufen kann die Adreno 205 nicht berechnen, es entstehen bunte Punkte.
- Merkmale mit `notLowRam` fehlen auf diesem Gerät. Ohne `app_widgets` stürzt der Startbildschirm ab.
- `lmkd` setzt auf kleinen Geräten (`ro.config.low_ram`) alle Grenzen des Speicherwächters im Kernel auf null. Dann beendet nichts mehr alte Apps, und das Telefon lagert nur noch aus.
- Ein Entwicklerbau übersetzt ohne `WITH_DEXPREOPT_BOOT_IMG_AND_SYSTEM_SERVER_ONLY := false` keine einzige App vor, auch nicht Statusleiste und Startbildschirm.
- Der Grafikspeicher braucht festgehaltene Seiten (`patch-pin`). Sonst verschiebt der Kernel sie bei Speichernot, und auf dem Bildschirm stehen Linien.
- Die Sicherheitsuhr `alive` nimmt höchstens 600 Sekunden an und verwirft größere Werte ohne Meldung.
- `am start -W` wartet hinter dem Sperrbildschirm endlos. Vorher `wm dismiss-keyguard`.
- Das Modem schickt GPS-Ereignisse als Aufrufe auf derselben Verbindung zurück, über die der Auftrag kam (`/dev/oncrpc/3000008c:00050000`). Ein eigens angemeldeter Rückrufdienst bleibt stumm, und der Kernel entfernt ihn nach dem Programmende nicht.
- Das neue Fotomodul der Kamera-App verlangt eine Rückkamera und zeigt sonst nur einen Fehler. `prepare` schaltet auf das alte um.
- Für die WLAN-Firmware braucht der Kernel keinen zusammenhängenden Speicherblock mehr (`vmalloc`). Vorher fehlte WLAN nach einem Start mit zerstückeltem Speicher.
- Android merkt sich die gelesenen Manifeste in `/data/system/package_cache` und vergleicht nur Zeitstempel. Im Systemabbild tragen alle Dateien das Jahr 1970, deshalb gilt der Cache immer als aktuell und Manifest-Änderungen bleiben wirkungslos. `android81.h` leert ihn bei jeder Übertragung.
- `android:maxRecents` kürzt nur die Liste der letzten Apps. Die herausgefallenen Seiten des Browsers leben weiter, deshalb schließt Jelly selbst die am längsten unbenutzte, sobald mehr als vier offen sind.
- `CONFIG_FB_EARLYSUSPEND` gehört aus. Es wartet beim Ausschalten des Bildschirms eine Sekunde auf ein Bild, das Android 8 nicht mehr liefert.

`rib-gps SEKUNDEN` sucht ohne Android nach Satelliten und zeigt nie den Ort. Es startet und beendet nur eine Suche, Einstellungen im Modem bleiben unverändert.

### Linux 4.9

Vorstufe zu neueren Android-Versionen, seit dem 20.12.2026 fest installiert. `tools/rib-kernel49` baut `out/pre3/k49/Pre3-49.uImage` aus Googles Android-Kernel 4.9.337, der Chip-Unterstützung aus Linux 3.16 (der letzten Version, die sie noch hatte) und `tools/rib49`.

`tools/rib49/emulate.py` startet das Image in QEMU mit Speicher an denselben Adressen wie im Pre 3 und einem Ersatz für das Modem. Das zeigt frühe Abstürze ohne Telefon, reicht aber nur bis zum ersten Warten, weil es keine Interrupts gibt. Immer zuerst laufen lassen.

`tools/rib-try49 IMAGE SCHRITTE` startet das Image einmal aus dem RAM und spricht danach über USB mit dem ersten Programm: Protokoll lesen, Programme schicken und ausführen.

Auf dem Telefon geprüft am 20.12.2026: Start, 452 MB Speicher (350 MB beschrieben und fehlerfrei gelesen), Zeitgeber, Takte und Spannungsregler über das Modem, USB zwei Sekunden nach dem Start, Neustart von selbst.

Der interne Speicher läuft über den Treiber aus 3.16 (`patch-mmc`) mit 8 Leitungen und 49 MHz: 31 MB/s lesend, 10 MB/s schreibend, Prüfsummen gleich wie unter 3.4. Die Schreibsperre `tools/rib34/mmc-lock.h` gilt auch hier. Geprüft: Ohne Freigabe und außerhalb der Android-Bereiche wird jeder Schreibbefehl abgelehnt.

CPU-Takt und Spannung regelt `rib_cpu.c` mit Palms Stufen von 122,88 bis 1401,6 MHz. Auf jeder Stufe nachgemessen, 2880 Wechsel zwischen allen Stufen ohne Fehler, Speicher danach fehlerfrei. Linux 3.4 hat für 184 MHz einen falschen Teiler und läuft dort nur mit 147 MHz.

Die Pins (`gpio-msm-v1` aus 3.16) melden Schieber und Klingelschalter. Am zweiten I2C-Bus (Treiber aus 3.4, `patch-io`) antworten alle sieben Chips.

Der Bildschirm läuft mit den Treibern der 3.4-Fassung (`patch-video` und `tools/rib49/video`), damit Android 8.1 und seine Grafikdateien später unverändert weiterlaufen. Das Panel antwortet mit seiner Kennung, ein Testprogramm zeigt 60 Bilder pro Sekunde (16,5 ms pro Bild, gemessen wie unter 3.4). Aus- und Wiedereinschalten klappt aus Android heraus. Das Modem braucht für den Takt der Bildschirmleitung auch eine Höchstrate, sonst bleibt es bei einem Viertel der Geschwindigkeit; `clk_set_max_rate` von 4.9 sagt sie ihm nicht.

Stromchip, Tastatur und Touch kommen aus `patch-input` und `tools/rib49/input`. Der Stromchip PM8058 hat einen eigenen kleinen Treiber, weil der von 4.9 einen Device Tree verlangt; den Bus teilt er sich über die Sperre im gemeinsamen Speicher mit dem Modem. Seine 40 Pin-Einstellungen sind gleich wie unter 3.4. Alle 35 Tasten der Tastatur, Lautstärke, Ein/Aus und Schieber melden beim nachgestellten Drücken den richtigen Code.

Der Touch-Chip sendet an Palms Touch-Programm wie unter 3.4: 11.572 Bytes ohne Fehler, als die Versorgung zum Test aus- und eingeschaltet wurde, und das Programm erkannte daraus eine Berührung. Mit dem Finger funktioniert es auch.

- Ohne laufendes Touch-Programm bleibt der Chip still, auch unter 3.4 und auch nach einem Reset. Null Bytes sind dann kein Fehler.
- Nicht alle Pin-Register über `/dev/mem` auslesen: Ein solcher Abzug hat das Telefon unter 3.4 und 4.9 sofort neu gestartet. `/sys/kernel/debug/gpio` zeigt dasselbe gefahrlos.

Die Verbindung zum Modem (`patch-modem`, `tools/rib49/modem`) ist die der 3.4-Fassung: gemeinsamer Speicher, Kanäle, Funktionsaufrufe. Das Modem meldet seine Dienste an, und seine Uhr lässt sich lesen. Nach jedem Start steht sie wie unter 3.4 auf dem 6. Januar 2010, bis Android sie stellt. Die Dateien müssen in derselben Reihenfolge starten wie in 3.4, sonst stürzt der Kernel beim ersten Modem-Interrupt ab.

Akkustand und Laden kommen aus `tools/rib34/rib_power.c`, gemeinsam mit 3.4. Werte und Laderegister sind gleich. Beim Test zog das Telefon noch mehr Strom, als das Kabel liefert; das tut es unter 3.4 in den ersten 20 Sekunden auch. Danach fließen rund 100 mA in den Akku, der Akkustand steigt.

Den Schlaf steuert `tools/rib49/modem/rib_sleep.c`. Das Modem schaltet den Prozessor ab und wieder ein, die Absprache ist die aus 3.4. Zustand sichern und zurückholen erledigt jetzt der allgemeine ARM-Code von Linux. `tools/rib49/sleep` ergänzt Interrupts, Pins und Zeitgeber. Zum Prüfen:

- `echo 5 > /sys/kernel/debug/rib_rehearse` durchläuft fünfmal den Aufwachcode, ohne zu schlafen. Der Emulator macht das bei jedem Start.
- `/sys/power/pm_test` probt die Stufen einzelner Treiber.
- `echo 8 > /sys/module/rib_sleep/parameters/wake_after`, dann `echo mem > /sys/power/state`: Das Telefon schläft höchstens acht Sekunden. Der Wert gilt nur für den nächsten Schlaf, ein Wecker kann ihn früher beenden.

Geprüft sind Schlafzeiten von 3 bis 40 Sekunden. Arbeitsspeicher und Uhr stimmen danach. Interner Speicher, Display-Ansteuerung, Tasten und die Rettung bei einem Hänger laufen weiter, die USB-Verbindung bleibt nutzbar. Die Einschalttaste weckt das Telefon. Nicht geprüft sind Stunden am Stück und der Verbrauch. Dem Modem muss der Kernel sagen, dass der Arbeitsspeicher seinen Inhalt behalten soll (`MEMORY_KEEPS_DATA`).

Damit Android 8.1 von selbst schläft, waren vier Änderungen nötig. Ob etwas das Einschlafen verhindert hat, zeigen `naps` und `refused` neben `wake_after`.

- 4.9 kennt den alten Schlafweg `earlysuspend` nicht mehr. Die Bibliothek `libsuspend` (`tools/rib81/prepare`) nimmt unter 3.4 weiter den alten und unter 4.9 den üblichen über `wakeup_count`. Beides ist geprüft.
- Ein laufender Befehl an den WLAN-Chip brachte den Kernel beim Einschlafen zum Absturz. `patch-mmc` wartet jetzt auf sein Ende oder verschiebt den Schlaf.
- Beim Trennen des WLANs fragte der Kernel Android nach Länderregeln und weckte es damit jedes Mal wieder. Die Anfrage (`CFG80211_CRDA_SUPPORT`) ist aus.
- Wecker stellt der Kernel über die Uhr des Modems (`patch-modem`). Ein Kurzzeitwecker der Uhr-App über 50 Sekunden klingelte pünktlich, nachdem das Telefon bis dahin dreimal geschlafen hatte.

Dauerversuch am 20.12.2026: gut 16 Minuten ohne Laden, 57 Schlafphasen, kein Kernelfehler, danach WLAN und Mikrofon in Ordnung. Der Akku fiel von 99 auf 97 %. Meist dauerte ein Schlaf höchstens 15 Sekunden, weil Android bei getrenntem WLAN etwa alle 30 Sekunden zur Netzsuche weckte. `tools/rib81/prepare` nimmt dieser Suche das Wecken. Danach waren es in 18 Minuten nur noch 21 Schlafphasen, meist 60 Sekunden lang. Nach dem Aufwachen verbindet sich das WLAN von selbst neu.

Vorsicht beim Testen: Mit vollem Akku schläft das Telefon auch am USB-Kabel, dann stocken die Befehle. `echo rib-host > /sys/power/wake_lock` hält es wach.

Der interne Speicher behält im Schlaf seinen Strom. Linux meldete ihn danach trotzdem wie einen neuen an, das dauerte eine halbe Sekunde. `patch-mmc` weckt ihn stattdessen in etwa 50 Millisekunden. Antwortet er nicht, folgt die volle Anmeldung; dieser Rückfallweg ist nicht geprüft.

Das Tastaturlicht ist der Treiber aus 3.4 (`tools/rib34/rib_keylight.c`). Beim Öffnen des Schiebers geht es an, nach der eingestellten Zeit wieder aus. Geprüft ist das mit einem künstlichen Tastendruck und dem Wert, den der Treiber dem Lichtchip geschickt hat.

Das WLAN benutzt den Treiber `ath6kl` aus 4.9, `tools/rib49/modem/rib_wifi.c` schaltet den Chip über `/sys/kernel/rib_wifi` ein. Vier Dinge waren anders als in 3.4:

- Nach jedem Schreibzugriff ist der Chip noch beschäftigt. Der Kartentreiber schickt deshalb wie in 3.4 einen leeren Befehl hinterher und wartet auf dessen Ende.
- Der neuere Treiber wartet vor dem Schlaf auf eine Bestätigung, die Palms Firmware nicht schickt. `patch-wifi` lässt sie weg.
- Er schaltet 802.11n ab, wenn die Firmware eine bestimmte Fähigkeit nicht meldet. 3.4 nutzte 802.11n ohne diese Prüfung, deshalb bleibt es an.
- Solange das WLAN an ist, laufen die Takte des Kartencontrollers durch. 3.4 schaltet sie in Pausen ab. Der Mehrverbrauch ist nicht gemessen.

Geprüft am 20.12.2026: zweimal ein- und ausgeschaltet, fünf Schlafphasen, danach jeweils eine Suche mit 8 bis 13 Netzen, das stärkste mit etwa −59 dBm. Android 8.1 verbindet sich unter 4.9 von selbst mit dem gespeicherten Netz. Der Durchsatz ist noch nicht geprüft.

Einmal meldete sich der Chip beim Start nicht innerhalb der erlaubten 100 Millisekunden, und das WLAN fehlte. Jetzt darf es eine Sekunde dauern. Das lief seitdem einmal, der Fehler selbst ließ sich nicht gezielt nachstellen.

Die Grafik benutzt den Treiber KGSL der 3.4-Fassung (`patch-gpu`, `tools/rib49/gpu`), weil die Adreno-Dateien von Android ihn erwarten. Vor dem ersten Befehl muss der Kernel das Modem bitten, die Busbrücke des Grafikchips auf „asynchron“ zu stellen (`set_grp3d_async`). Ohne das liest der Chip seine Befehle, aber sein erster Schreibzugriff endet nie. Die Takte und den Strom des Grafikchips verwaltet ebenfalls das Modem.

`tools/rib-kernel49` baut zwei Abbilder: `Pre3-49.uImage` für Tests und `Pre3-49-internal.uImage`. Das zweite ist das installierte. Vom Rechner aus startet es Android 8.1 einmal, ohne etwas zu installieren:

`RIB_K34=out/pre3/k49 tools/rib-try34 SHA256 --internal SCHRITTE`

Geprüft am 20.12.2026 mit Android 8.1: Sperrbildschirm mit der Adreno-Grafik, Einstellungen öffnen und blättern, WLAN, Display aus und an, Datenverbrauch je App, Neustart. Der Zeitvergleich mit 3.4 stammt aus je einem Lauf mit denselben Schritten:

| | 3.4.113 | 4.9.337 |
| --- | --- | --- |
| Android startklar nach | 34 s | 37 s |
| Bilder beim Blättern | 760 | 778 |
| Zeit pro Bild, Mitte | 17 ms | 19 ms |
| Zeit pro Bild, 95 % darunter | 23 ms | 23 ms |

- Den Datenverbrauch je App zählt `xt_qtaguid`. Es fehlt im Zweig android-4.9-q und kommt deshalb aus android-4.9-p. Ohne das Modul wartet Android bei jedem Start 30 Sekunden vergeblich.

Für den Ton kommen die DSP-Treiber aus 3.4 (`patch-sound`, `tools/rib49/sound`), der Treiber für den Codec WM8958 ist der aus 4.9. Das Tonmodul von Android 8.1 läuft unverändert. Zwei Dinge waren anders:

- In den Dateien aus Linux 3.16 sind die beiden Interrupts des DSP vertauscht. Er nahm Befehle an, aber keine seiner Antworten kam an.
- 4.9 kürzt die Namen der Takte auf 15 Zeichen. Die des Tonbusses sind länger und wurden nicht gefunden. `patch-sound` erlaubt 31.
- Nach einem Neustart von Android lieferte das Mikrofon manchmal nur noch einen festen Wert, bis zum nächsten Schlaf. Der Codec-Treiber hatte sich ein Ausschalten der Takte gemerkt und später nachgeholt, als sie schon wieder gebraucht wurden. Nach der Korrektur waren 15 Aufnahmen über sechs Android-Neustarts und zwei Schlafphasen in Ordnung.

`tools/rib-tone` prüft den Ton ohne Zuhörer: Das Telefon spielt 440 Hz und nimmt sich dabei mit dem eigenen Mikrofon auf. Je ein Lauf am 20.12.2026:

| Pegel bei 440 Hz | 3.4.113 | 4.9.337 |
| --- | --- | --- |
| Stille | 1 | 0 |
| Testton | 1135 | 1131 |

Mit dem Ton wurde das Abbild zu groß für bootie (4.194.104 Byte). Es ist jetzt mit XZ statt gzip gepackt und hat 3.060.984 Byte.

Beide Kameras benutzen den Treiber aus 3.4 (`tools/rib34/rib_camera.c`). `patch-camera` ändert nur, woher er Strom, Takte und die Geschwindigkeit des Arbeitsspeichers bekommt. Geprüft am 20.12.2026: Die Testbilder der Sensoren (`/sys/module/rib_camera/parameters/pattern`) kommen in allen drei Auflösungen bitgenau so an wie unter 3.4.113. Vorschau und Foto mit der Rückkamera gehen in der Kamera-App.

Damit sind alle Treiber der 3.4-Fassung nach 4.9 übertragen.

Am installierten System kam beim Testbild der Frontkamera kurz nach dem Start einmal ein anderer Prüfwert heraus, in drei Aufnahmen derselbe. Nach dem Schlafversuch war er wieder gleich wie unter 3.4. Die Ursache ist nicht geklärt.

Vergleich beider Kernel unter Android 8.1 am 20.12.2026: Sensoren, GPS-Suche (drinnen, ohne Satelliten), Mobilfunk-Schnittstellen, Laden, Uhr und Kameras verhalten sich gleich, auch nach mehreren Schlafphasen. Blättern nach sieben Schlafphasen: 715 Bilder, 19 ms in der Mitte. Die Lastanzeige liegt im Leerlauf bei 3 oder mehr, weil Threads der Modemverbindung ununterbrochen warten; unter 3.4 ist das ebenso. Nicht übertragen sind Teile, die Android 8.1 hier nicht benutzt: DSP-Decoder für einzelne Musikformate, UKW-Radio, `msm_mvs` und `rtc1`. Bild, Touch mit dem Finger und das Aufwachen mit der Einschalttaste hat der Besitzer am installierten System bestätigt.

Fest installieren: in `--attach` den Schritt `boot81` mit `RIB_K34=out/pre3/k49` ausführen. Vorher muss das Android-Paket mit der neuen `libsuspend` auf dem Telefon sein, sonst schläft es unter 4.9 nie. Zurück zu 3.4 geht es mit demselben Schritt ohne `RIB_K34`.

Bei der Installation gingen beim ersten Übertragen des Android-Pakets Bytes verloren (`RIB34_ANDROID error=13`). Weil das alte System da schon gelöscht war, startete das Telefon 4.1.2. Von dort führt `tools/pre3-cycle system HASH --attach --stay` mit der Eingabe `recover` in den Bootloader, der zweite Versuch gelang. Die Benutzerdaten blieben erhalten. Künftig bleibt das alte System, bis das neue Paket geprüft ist; auf dem Telefon ist das noch nicht erprobt.

- Der Watchdog im Chip startet das Telefon nicht neu, sein Biss erreicht nur das Modem. Seine Vorwarnung kommt als schneller Interrupt (FIQ) auch bei gesperrten Interrupts durch, `rib_fiq.S` lässt dann das Modem neu starten. Ein absichtlicher Hänger endete nach 31 Sekunden von selbst. Vor `rib_map_io` wirkt das noch nicht.
- Nach einem Hänger steht an `0x4fffffe0` „FIQ!“, dahinter die Stelle im Kernel.
- `CONFIG_AUTO_ZRELADDR` muss aus sein. Sonst entpackt sich der Kernel nach 0x8000 statt 0x208000 und hängt sofort.

### Freier Grafiktreiber

Mesa 26.3.2 mit freedreno (a2xx) und einem eigenen Teil für die KGSL-Schnittstelle des Kernels ersetzt die Adreno-Dateien. `tools/mesa/build-android` baut ihn gegen den Android-Baum, `tools/mesa/kgsl.patch` enthält alle Änderungen an Mesa (`tools/mesa/save-patch` schreibt sie). Seit dem Abend des 20.12.2026 ist er fest installiert, zusammen mit dem Kernel 4.9.337 #87, der die Fences dafür hat. `tools/rib81/pack` legt Mesa nach `/system/vendor/lib/egl`; dort sucht Android zuerst, die Adreno-Dateien bleiben in `/system/lib/egl`. Liegt die Datei `/data/rib-adreno` vor, deckt `init.rib.rc` beim Start den Mesa-Ordner leer ab, und Android nimmt wieder die Adreno-Dateien. Gemessen nach der Installation: 1078 Bilder in 17 s, 11 ms in der Mitte, kein verspätetes Bild. Beim ersten Start des neuen Pakets unter 3.4.113 aus dem RAM meldete Android einmal, die System-UI reagiere nicht; unter 4.9 kam das nicht vor.

Fehler im Bild, die behoben sind:

- Adreno 205 braucht eine feste Aufteilung der Shader-Register (`SQ_GPR_MANAGEMENT`), sonst überschreiben sich die Ecken großer Zeichnungen gegenseitig.
- Vor jeder Zeichnung läuft eine leere Zeichnung, die den Binning-Shader mitlaufen lässt. Sie überschrieb die Sichtbarkeitsdaten der vorigen Zeichnung, weil deren Versatz (C64) erst danach gesetzt wurde. Diese Daten beginnen außerdem immer an einem ganzen Wort.

`tools/mesa/gles-test` vergleicht Testbilder mit denen der Adreno-Dateien, `kgsl-trace.so` und `read-trace` zeichnen auf, was beide Treiber an den Chip schicken.

Tempo: Der Kernel erzeugt jetzt Fence-Dateien für den Grafikchip (`tools/rib49/gpu/kgsl_sync.c`). Damit wartet Mesa beim Abgeben eines Bilds nicht mehr. Fences anderer Programme, die vom Grafikchip stammen, braucht es nicht abzuwarten: Es gibt nur einen Ring, also läuft alles, was später kommt, auch später. Außerdem behält Mesa die importierten Bildpuffer, statt sie in jedem Bild neu einzubinden; das kostete die Hälfte der Zeit. Gemessen am 20.12.2026 mit `tools/mesa/swipe` (wischt direkt über den Touch-Eingang):

| | Adreno | Mesa |
| --- | --- | --- |
| Einstellungen blättern, Bilder in 17 s | 983 | 1039 |
| Mitte / 90 % / 95 % | 20 / 22 / 24 ms | 10 / 13 / 14 ms |
| App-Liste, Mitte | 22 ms | 18 ms |
| Browser, Mitte | 53 ms | 53 ms |
| Start Einstellungen / Rechner / Kontakte | 1,1 / 1,2 / 2,2 s | 1,1 / 1,2 / 2,1 s |

Im Browser rechnet fast nur Chromium selbst, der Grafiktreiber hat daran rund 10 %.

Beim Auslesen aller Einstellungen des Takt-Reglers stürzte der Kernel ab: `boostpulse` lässt sich nur schreiben, und 4.9 rief beim Lesen eine fehlende Funktion auf. `patch-android` fängt das ab.
