![Credit: 朧月](mascot.jpg)

# Tugas Besar IF2130 Sistem Operasi - 2025/2026 | MyOSKisah
> Pada tugas besar ini, kami ditugaskan untuk membuat sistem operasi bebasis Linux.

## Daftar Anggota
- 13524058 / Muhamamad Naufal Romi Annafi
- 13524072 / I Gusti Ngurah Alit Dharma Yuda
- 13524088 / Syaqina Octavia Rizha
- 13524095 / Jingglang Galih Rinenggan

## Daftar Isi
```
root
├───bin
├───other
├───src
│   ├───boot          # Entrypoint, linker script, dan konfigurasi GRUB
│   ├───common        # Kode yang dipakai kernel dan user program
│   ├───header        # Header publik
│   ├───kernel        # CPU, driver, filesystem, memory, process, dan video
│   ├───tools         # Host-side tools, termasuk inserter filesystem
│   └───user
│       ├───apps      # User program yang otomatis dibuild dan diinsert
│       ├───runtime   # crt0 dan syscall wrapper
│       └───shell     # Implementasi shell dan command
├───.gitignore
├───Makefile
└───README.md
```

## Setup
- WSL
- XServer
- Netwide Assembler (https://www.nasm.us/) 
Compiler assembly x86 untuk kode yang membutuhkan instruksi asm langsung 
- GNU C Compiler (https://man7.org/linux/man-pages/man1/gcc.1.html) 
Compiler C untuk sistem operasi
- GNU Linker (https://linux.die.net/man/1/ld)
Linker object code hasil kompilasi
- QEMU - System i386 (https://www.qemu.org/docs/master/system/target-i386.html) 
Emulator-VM utama untuk menjalankan sistem operasi
- GNU Make (https://www.gnu.org/software/make/) 
Build tools untuk sistem operasi
- genisoimage (https://linux.die.net/man/1/genisoimage) 
Tool untuk pembuatan image sistem operasi

Pastikan semua hal diatas telah terpasang dengan baik.

## Cara Run
```
make clean
make all
make user
```

Jalankan OS tanpa debugger:

```
make run
```

Untuk mode debugger, gunakan:

```
make run DEBUG=1
```

Menambahkan file C baru pada `src/user/apps/` akan membuat program tersebut otomatis dibuild dan diinsert oleh `make user`.

## Fitur yang Dibuat
- Shell
- Command Shell
- Keyboard
- Filesystem EXT2
- Kernel dan User Mode
- Scheduler
- Multitasking
