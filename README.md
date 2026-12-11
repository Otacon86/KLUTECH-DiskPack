# KLUTECH-DiskPack

Kostenloses Open-Source-Programm (MIT-Lizenz) in C zum Verpacken von Ordnern, Splitten auf 1,44-MB-Disketten (`NAME.000` bis `NAME.00x`, Standard `1.474.560` Bytes = `1440 * 1024`) und Wiederherstellen inklusive CRC32-Pruefsummen-Kontrolle und Fortschrittsbalken fuer Systeme ohne CD-ROM-Laufwerk – speziell fuer **MS-DOS 6.00** sowie klassische Windows-Versionen (**Windows 95, 98, 2000, XP, 7** und neuer).

**Autor:** Otacon86  
**Lizenz:** Kostenloses Open Source (MIT)

---

## Bauen (Build)

Mit `build.bat` werden Windows-Tool und MS-DOS-6.00-Tool (`KDPACK.EXE` ueber Open Watcom) gebaut:

```bat
build.bat
build.bat win
build.bat dos
build.bat clean