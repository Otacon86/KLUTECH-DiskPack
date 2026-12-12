# KLUTECH-DiskPack

Kostenloses Open-Source-Programm (MIT-Lizenz) in C zum Verpacken von Ordnern, Splitten auf Disketten (`NAME.000` bis `NAME.00x`, Standard `1.474.560` Bytes = `1440 * 1024`) und Wiederherstellen inklusive CRC32-Pruefsummen-Kontrolle und Fortschrittsbalken fuer Systeme ohne CD-ROM-Laufwerk – speziell fuer **MS-DOS 6.00** sowie klassische Windows-Versionen (**Windows 95, 98, 2000, XP, 7** und neuer).

**Autor:** Otacon86[cite: 9]  
**Lizenz:** Kostenloses Open Source (MIT)[cite: 9]

---

## Funktionen

* **Multi-Chunk-Splitting (`.000`, `.001`, ...):** Zerlegt Archive in passgenaue Teile fuer Diskettenprofile (z. B. 720 KB, 1,2 MB und 1,44 MB) inklusive interaktiver Diskettenwechsel-Aufforderung unter MS-DOS.
* **8.3-Kompatibilitaet:** Ausgelegt auf DOS-konforme Pfade und Dateinamen.
* **Modi:** Unterstuetzt unkomprimierten **RAW**-Modus sowie Block-Kompression (**KDP-LZSS**).
* **Integritaetspruefung (CRC32):** Berechnet Datei- und Gesamt-CRC32 (IEEE 802.3, `0xEDB88320UL`) ueber die unkomprimierten Nutzdaten und prueft nach dem Entpacken alle Dateien sowie die Gesamtsumme[cite: 9].
* **Striktes Binaer-I/O:** Alle Lese-, Schreib- und Pruefzugriffe laufen im Binaermodus (`rb` / `wb` / `r+b`).

---

## Projektstruktur

* `src/common/` – Gemeinsame Formatdefinitionen, Kompression/Dekompression und CRC32
* `src/pack_win/` – Windows-Packer (`KDPACKWIN.EXE`)
* `src/unpack_dos/` – MS-DOS-6.00-Entpacker (`KDPACK.EXE`)
* `build.bat` – Build-Skript fuer Windows- und Open-Watcom-DOS-Target[cite: 9]
* `bin/` – Erzeugte Binaries (`KDPACKWIN.EXE`, `KDPACK.EXE`)
* `obj/` – Zwischenobjekte fuer Windows und DOS

---

## Bauen (Build)

Mit `build.bat` werden Windows-Tool und MS-DOS-6.00-Tool (`KDPACK.EXE` ueber Open Watcom) gebaut[cite: 9]:

```bat
build.bat
build.bat win
build.bat dos
build.bat clean
```[cite: 9]

---

## Nutzung

### Windows (Packen)

Erstellt aus einem Quellordner die Archiv-Teile `<NAME>.000`, `<NAME>.001` usw. ueber `bin\KDPACKWIN.EXE`.

### MS-DOS 6.00 (Entpacken)

```bat
KDPACK.EXE A:\PAKET1.000 C:\PAKET1