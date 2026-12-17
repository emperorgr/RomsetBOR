/*
 * engines/8025/sab - compatibility with the old name of the FAB extensions.
 *
 * The native script extensions of the 8025_webm engine were called SAB
 * (functions sab_*); they are now FAB (engines/8025/fab, functions fab_*).
 * While this header exists and is included by fab/fab.c, every fab_*
 * function is also registered under its old sab_* name, so paks written for
 * SAB keep working unchanged. Removing this folder (and its #include in
 * fab/fab.c) drops the old names.
 */
#ifndef SAB_COMPAT_H
#define SAB_COMPAT_H

#define FAB_SAB_COMPAT 1

#endif
