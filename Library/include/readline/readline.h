#ifndef __READLINE_H
#define __READLINE_H

/* Standard readline API */
extern char *readline(const char *__prompt);

/* Fuzix API's */
extern int rl_edit (int __fd, int __ofd, const char *__prompt, char *__input,
                    size_t __len);
extern void rl_hinit(char *__buffer, size_t __len);

/* If set, called for the Tab key, on ARM only. The cursor is __before characters
   into the line, which has no 0 at its end. __again is set if the last key was
   also Tab. It can put a string to insert in __add, or write something below the
   line, after a newline of its own and ending with one. */
#define RL_TAB_NONE	0
#define RL_TAB_ADD	1
#define RL_TAB_SHOWN	2
extern int (*rl_tab)(const char *__line, size_t __before, int __again,
                     char *__add, size_t __len);

#endif
