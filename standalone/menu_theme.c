/*
 * Colour themes for the standalone F1 menu (see menu_theme.h).
 */

#include <ctype.h>
#include <string.h>

#include "menu_theme.h"

static const menu_theme_t themes[] = {
    {
        "Amber", "amber",
        0xFF10131C, 0xFF3B4560, 0xFF181D2A, 0xFFFFC857, 0xFFEEF1F7, 0xFF10131C,
        0xFFC3CBE0, 0xFF9AA5BD, 0xFFC3CBE0, 0xFF9FDFFF, 0xFFFFD070, 0xFF90FF90,
        0xFF181D2A, 0xFFFFC857, 0xFF181D2A, 0xFFFFC857, 0xFF9FDFFF
    },
    {
        "Blue", "blue",
        0xFF0B1526, 0xFF2B4C73, 0xFF12233B, 0xFF4FC3F7, 0xFFE8F1FF, 0xFF06101F,
        0xFFC4D8F0, 0xFFA8BEDB, 0xFFC4D8F0, 0xFF8FE3FF, 0xFFFFD166, 0xFF8CFFB0,
        0xFF12233B, 0xFF4FC3F7, 0xFF12233B, 0xFF4FC3F7, 0xFF8FE3FF
    },
    {
        "Green", "green",
        0xFF0D1A12, 0xFF2E5A3A, 0xFF14281C, 0xFF6EE7A0, 0xFFE9F5EC, 0xFF07130C,
        0xFFC4E0CB, 0xFFA6C4AD, 0xFFC4E0CB, 0xFF8FE3FF, 0xFFFFD166, 0xFFA8FFB8,
        0xFF14281C, 0xFF6EE7A0, 0xFF14281C, 0xFF6EE7A0, 0xFF8FE3FF
    },
    {
        "Red", "red",
        0xFF1B0E10, 0xFF6A2C34, 0xFF2A1418, 0xFFFF7A7A, 0xFFFBEDED, 0xFF1B0B0D,
        0xFFE8C7CA, 0xFFD3B0B3, 0xFFE8C7CA, 0xFF9FD8FF, 0xFFFFD166, 0xFF9BEFB0,
        0xFF2A1418, 0xFFFF7A7A, 0xFF2A1418, 0xFFFF7A7A, 0xFF9FD8FF
    },
    {
        "Purple", "purple",
        0xFF150F24, 0xFF4B3675, 0xFF211736, 0xFFC79BFF, 0xFFF1EBFF, 0xFF120A1F,
        0xFFD6C8EC, 0xFFC0AFD9, 0xFFD6C8EC, 0xFF9FD8FF, 0xFFFFD166, 0xFF9BEFB0,
        0xFF211736, 0xFFC79BFF, 0xFF211736, 0xFFC79BFF, 0xFF9FD8FF
    },
    {
        "Light", "light",
        0xFFF7F5EF, 0xFF8B8373, 0xFFE3DFD2, 0xFF0B57D0, 0xFF1A1A1A, 0xFFFFFFFF,
        0xFF33312C, 0xFF4A4740, 0xFF2E2C27, 0xFF0B4F8A, 0xFF8A4B00, 0xFF1B6B2A,
        0xFF0B57D0, 0xFFFFFFFF, 0xFFE3DFD2, 0xFF0B4F8A, 0xFF1A1A1A
    },
    {
        "High contrast", "high_contrast",
        0xFF000000, 0xFFFFFFFF, 0xFF000000, 0xFFFFFF00, 0xFFFFFFFF, 0xFF000000,
        0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFF00FFFF, 0xFFFFFF00, 0xFF00FF00,
        0xFFFFFF00, 0xFF000000, 0xFF000000, 0xFFFFFF00, 0xFFFFFFFF
    }
};

static int current_theme;

int menu_theme_count(void)
{
    return (int)(sizeof(themes) / sizeof(themes[0]));
}

const menu_theme_t *menu_theme_at(int index)
{
    if (index < 0 || index >= menu_theme_count())
        index = 0;
    return &themes[index];
}

const menu_theme_t *menu_theme_current(void)
{
    return menu_theme_at(current_theme);
}

int menu_theme_current_index(void)
{
    if (current_theme < 0 || current_theme >= menu_theme_count())
        current_theme = 0;
    return current_theme;
}

void menu_theme_set_index(int index)
{
    if (index < 0 || index >= menu_theme_count())
        index = 0;
    current_theme = index;
}

static int name_key_equal(const char *a, const char *b)
{
    while (*a && *b)
    {
        if (isalnum((unsigned char)*a) && isalnum((unsigned char)*b))
        {
            if (tolower((unsigned char)*a) != tolower((unsigned char)*b))
                return 0;
        }
        else if (!((*a == ' ' || *a == '_' || *a == '-' || *a == '\t') &&
                   (*b == ' ' || *b == '_' || *b == '-' || *b == '\t')))
            return 0;
        a++;
        b++;
    }
    return *a == 0 && *b == 0;
}

int menu_theme_parse(const char *text)
{
    int i;

    if (!text)
        return -1;
    for (i = 0; i < menu_theme_count(); i++)
    {
        if (name_key_equal(text, themes[i].key) ||
            name_key_equal(text, themes[i].name))
            return i;
    }
    return -1;
}
