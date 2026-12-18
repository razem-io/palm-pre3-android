# HP TouchPad (tenderloin) mit Android

Erster Entwicklungsstand für das HP TouchPad. Ein Linux-Kernel 3.4.113 lässt sich für ARM bauen. Ein vollständiges Android-System, eine passende Ramdisk und der Start auf Hardware stehen noch aus. Das zImage allein eignet sich nicht zum Flashen.

## Auf dem Mac starten

Getestet auf Apple Silicon mit Xcode Command Line Tools, Git, Python 3, Homebrew mit libusb und Docker Desktop im Linux-Modus. Im Projektverzeichnis ausführen.

```sh
tools/fetch
tools/usb-build
tools/usb
tools/probe
tools/kernel
tools/check-kernel
```

- `sources.lock` hält die geprüften Git-Stände fest. Die vier Evervolv-Repositories für Gerät, gemeinsame Konfiguration, Atheros und Kernel hatten auf p-9.0 und q-10.0 identische Spitzen. Als Ausgangspunkt dient p-9.0 einschließlich android_vendor_hp. Die 43 proprietären Dateien unter tenderloin/proprietary bleiben lokal. Vor einer Weitergabe sind die jeweiligen Rechte zu prüfen.
- `tools/usb` liest nur das macOS-USB-Verzeichnis. Die Produktnummern stammen aus novacomd/src/host/device_list.c (Topaz). `tools/probe` startet kurz einen lokalen Novacom-Dienst und zählt Geräte ohne Seriennummern auszugeben. Für den macOS-Build entfällt die pauschale Root-Prüfung in einer temporären Kopie. Die Zugriffsrechte des Betriebssystems gelten weiterhin. Keine Installation als Systemdienst.
- `tools/kernel` liest den vollständigen Git-Commit per git archive, damit unter Linux auch gleichnamige Dateien mit unterschiedlicher Großschreibung erhalten bleiben. Änderungen im ausgecheckten Quellbaum fließen dabei nicht ein. Der Build verwendet die Konfiguration tenderloin_android_defconfig.
- Die Anpassungen für GCC 12 erfolgen im temporären Container. Der direkte Compileraufruf ersetzt den historischen Python-Warnungsfilter. Der Build nutzt den GCC-5-Kompatibilitätsheader, GNU89 und ein veränderbares r2-Register in put_user. Die Registerprüfungen im Assembler bleiben aktiv. Compiler- und Linkerwarnungen sind noch offen, darunter ein RWX-Segment im Dekompressor.
- `tools/check-kernel` prüft ARM-Kennung, Länge und die Konfiguration für Gerät und Binder. Die Prüfung sagt nichts über die Laufzeitstabilität aus.

## Nächster Hardwaretest

Tablet normal starten und per USB-Datenkabel anschließen. Bei einer Auswahl in webOS zunächst „Nur laden“ wählen. USB-Kennung, Modellvariante, vorhandenes Startmenü und Systemversion prüfen. Vor Schreibzugriffen die Daten sichern und den Wiederherstellungsweg für genau dieses Modell prüfen. Erst danach eine passende Test-Ramdisk und das U-Boot-Multi-Image vorbereiten. Für einen vollständigen Android-Build wird zusätzlicher freier Speicher benötigt.

Quellen liegen unter `sources/`, lokale Ergebnisse und Protokolle unter `out/`. Beide Verzeichnisse und `backups/` sind von Git ausgeschlossen.

## HP Pre 3

[Gerätesicherung, Wiederherstellung und Android-Experimente](PRE3.md)
