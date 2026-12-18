/*
 * Embedded copy of standalone/gamecontrollerdb.txt, used when no external
 * database file is found next to the executable or in the data directory.
 *
 * GNU assembler .incbin keeps the release a single executable without a
 * generated C array. The file is read at compile time.
 */

#if defined(__GNUC__) && !defined(_WIN32)
/* .incbin is supported by GNU as on the Unix targets too. */
#endif

#if defined(__APPLE__)
/* Mach-O assembler syntax (Apple clang integrated assembler). */
__asm__(
    ".section __TEXT,__const\n"
    ".p2align 4\n"
    ".globl _ob_gc_db\n"
    "_ob_gc_db:\n"
    ".incbin \"standalone/gamecontrollerdb.txt\"\n"
    ".globl _ob_gc_db_end\n"
    "_ob_gc_db_end:\n"
    ".byte 0\n"
    ".text\n");
#elif defined(__GNUC__)
__asm__(
    ".section .rodata\n"
    ".balign 16\n"
    ".globl ob_gc_db\n"
    "ob_gc_db:\n"
    ".incbin \"standalone/gamecontrollerdb.txt\"\n"
    ".globl ob_gc_db_end\n"
    "ob_gc_db_end:\n"
    ".byte 0\n"
    ".text\n");
#else
const unsigned char ob_gc_db[] = { 0 };
const unsigned char ob_gc_db_end[] = { 0 };
#endif
