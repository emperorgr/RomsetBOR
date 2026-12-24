#ifndef TRANSLATION_H
#define TRANSLATION_H
char *ob_gettrans(char *id);
void ob_inittrans();
void ob_termtrans();
int ob_reloadtrans(const char *path);
const char *ob_lookuptrans(const char *id);
void ob_addtrans(char *id, char *str);
#define Tr(x) ob_gettrans(x)
#endif

