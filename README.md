# Build Instructions

## Windows (Pack Program)
1. Install MSVC or MinGW
2. Compile with:
   cl /EHsc /O2 kdp_pack.c common/crc32.c common/kdp_format.h

## MS-DOS 6.00 (Unpack Program)
1. Install Open Watcom
2. Compile with:
   wcl -32 -mt -c kdp_unpack.c common/crc32.c common/kdp_format.h
3. Link with DOS linker

## Test Scenario
1. Create 6 MB test data (e.g., 1000 6 KB files)
2. Run pack: kdp_pack.exe "C:\Test" "D:\Backup"
3. Verify chunks: D:\Backup\TEST.000 - TEST.00x
4. Unpack: kdp_unpack.exe "D:\Backup" "A:\"
5. Verify CRC32 matches original data
