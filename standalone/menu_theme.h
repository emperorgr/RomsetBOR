/*
 * Colour themes for the standalone F1 menu. Every colour the menu draws comes
 * from the active row of this table, so adding a theme only means adding one
 * entry here. Text colours are chosen for at least 4.5:1 contrast against the
 * surfaces they are drawn on (including selected rows on `accent`).
 */

#ifndef OB_MENU_THEME_H
#define OB_MENU_THEME_H

#include <stdint.h>

typedef struct
{
    const char *name;          /* shown in the System tab */
    const char *key;           /* value stored in romsetbor.ini */
    uint32_t panel;            /* menu, dialog and page background */
    uint32_t border;           /* panel and dialog outline */
    uint32_t bar;              /* tab bar and hint bar background */
    uint32_t accent;           /* selected row, active tab, underline, pager */
    uint32_t text;             /* normal text on panel/bar */
    uint32_t selected_text;    /* text on accent */
    uint32_t tab_text;         /* inactive tab text on bar */
    uint32_t note_text;        /* note line on panel */
    uint32_t hint_text;        /* key hints on bar */
    uint32_t info;             /* headers and secondary highlights on panel */
    uint32_t warning;          /* warnings and status lines on panel */
    uint32_t success;          /* help/confirmation lines on panel */
    uint32_t notice_bg;        /* on-screen notice box */
    uint32_t notice_text;      /* on-screen notice text */
    uint32_t inputs_bg;        /* F2 input strip background */
    uint32_t inputs_title;     /* F2 input strip title */
    uint32_t inputs_text;      /* F2 input strip lines */
} menu_theme_t;

int menu_theme_count(void);
const menu_theme_t *menu_theme_at(int index);
const menu_theme_t *menu_theme_current(void);
int menu_theme_current_index(void);
void menu_theme_set_index(int index);
/* Case/space/_/- insensitive name lookup; returns -1 when unknown. */
int menu_theme_parse(const char *text);

#endif
