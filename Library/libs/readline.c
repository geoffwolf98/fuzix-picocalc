/*
 *	A smaller saner readline
 *
 *	TODO:
 *	History save and load
 *	Test history overflow
 */

#include <fcntl.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>
#include <errno.h>

#include <readline/readline.h>

#undef CTRL			/* glibc defines this ?? */
#define CTRL(x)	((x) & 31)

#define WITH_HISTORY
#ifdef __arm__
#define MAX_HIST	32
#else
#define MAX_HIST	8
#endif

#ifdef __arm__
#define WITH_TAB
#define WITH_SEARCH
#endif

#ifdef WITH_TAB
/* What Tab does, see readline.h */
int (*rl_tab)(const char *line, size_t before, int again, char *add, size_t len);
#endif

static char *rl_end;
static char *rl_bufend;
static int rl_fd;
static char *rl_base;
static char *rl_cursor;
static uint8_t rl_inhist;

#ifdef WITH_HISTORY
static char *rl_hbuffer;
static char *rl_hend;
static char *rl_hbufend;

static char *hptr[MAX_HIST];
static size_t hlen[MAX_HIST];
static uint8_t histp = 0;
static uint8_t histend = 0;

static void history_set(void)
{
    register size_t s = hlen[histp];
    if (s > rl_bufend - rl_base)
        s = rl_bufend - rl_base;
    memcpy(rl_base, hptr[histp], s);
    rl_end = rl_base + s;
    rl_cursor = rl_end;
}

static void history_add(void)
{
    register uint_fast8_t i;
    size_t l;
    size_t s = rl_end - rl_base;
    
    if (rl_hbuffer == NULL)
        return;

    /* Remove the oldest entry until we fit */
    while(histend == MAX_HIST ||  rl_hend + s >= rl_hbufend) {
//        printf("Looping to clear for %d\n", s);
        l = hlen[0];
        rl_hend -= l;
        /* Shuffle the buffer */
        memmove(rl_hbuffer, rl_hbuffer + l, rl_hend - rl_hbuffer);
        /* Adjust the pointer/length table */
        memmove(hlen, hlen + 1, (MAX_HIST - 1) * sizeof(size_t));
        /* FIXME : rework as pointers */
        for (i = 1; i < MAX_HIST; i++)
            hptr[i-1] = hptr[i] - l;
        histend--;
        if (histp)
            histp--;
    }
    /* Add the new entry */
    memcpy(rl_hend, rl_base, s);
    hptr[histend] = rl_hend;
    hlen[histend++] = s;
    rl_hend += s;
}

static void history_droplast(void)
{
    histend--;
    rl_hend -= hlen[histend];
}

static void history_replace(void)
{
    history_droplast();
    history_add();
}
    

void rl_hinit(char *buffer, size_t len)
{
    rl_hbuffer = buffer;
    rl_hend = buffer;
    rl_hbufend = buffer + len;
}
#endif

static char buf[2] = "^";

static void quoted_putchar(char c)
{
    /* TODO - sort char < 32, and buffer */
    if ((uint8_t)c < 32) {
        buf[1] = c+'@';
        write(rl_fd, buf, 2);
    } else write(rl_fd, &c, 1);
}

static char dbuf[2] = "\b\b";

static void backspace(char c)
{
    write(rl_fd, dbuf, (c < 32) ? 2 : 1);
}

static void reprint_end(char c)
{
    /* Reprint cursor to len and then cursor back to the right place */
    register char *p = rl_cursor;

    /* Reprint from cursor to end */
    while(p < rl_end)
        quoted_putchar(*p++);
    if (c < 32)
        write(rl_fd, "  \b\b", 4);
    else
        write(rl_fd, " \b", 2);
    /* Go backwards to put the cursor back */
    while(p > rl_cursor)
        backspace(*--p);
}

static void reprint_start(void)
{
    register char *p = rl_base;
    /* Reprint up to cursor, leave cursor there */
    while(p < rl_cursor)
        quoted_putchar(*p++);
}

static void insert(char c)
{
    if (rl_end < rl_bufend) {
        if (rl_cursor != rl_end) {
            memmove(rl_cursor + 1, rl_cursor, rl_end - rl_cursor);
            *rl_cursor++ = c;
            rl_end++;
            quoted_putchar(c);
            reprint_end(' ');
        } else {
            *rl_cursor++ = c;
            rl_end++;
            quoted_putchar(c);
        }
    }
}

static struct termios saved_term, term;
static uint8_t do_cleanup = 0;

static void exit_cleanup(void)
{
    if (do_cleanup == 1) {
        tcsetattr(0, TCSADRAIN, &saved_term);
        do_cleanup = 2;
    }
}

static void bspace(void)
{
    char c = *--rl_cursor;
    backspace(c);
    memmove(rl_cursor, rl_cursor + 1, rl_end - rl_cursor);
    --rl_end;
    reprint_end(c);
}

#ifdef WITH_HISTORY
static void history(int8_t dir)
{
    register char *p = rl_cursor;

    if (rl_hbuffer == NULL)
        return;
    if (!rl_inhist)
        histp = histend;
    if (histp + dir < 0 || histp + dir >= histend)
        return;
    while(p < rl_end)
        quoted_putchar(*p++);
    while (p != rl_base) {
        if (*--p < 32)
            write(rl_fd, "  \b\b", 4);
        else
            write(rl_fd, " \b", 2);
        backspace(*p);
    }
    write(rl_fd, "  \b\b", 4);
    if (histp + rl_inhist == histend) {
        if (rl_inhist)
            history_replace();
        else
            history_add();
    }
    rl_inhist = 1;
    histp += dir;
    history_set();
    rl_cursor = rl_base;
    while(rl_cursor < rl_end)
        quoted_putchar(*rl_cursor++);
}
#endif

#ifdef WITH_SEARCH
/*
 *	^R: type a part of an earlier line. The place of the line shows what was
 *	typed and the newest line that has it. ^R again looks for an older one.
 */
static char sbuf[64];
static uint_fast8_t slen;

static void sflush(void)
{
    write(rl_fd, sbuf, slen);
    slen = 0;
}

static void sput(char c)
{
    if (slen == sizeof(sbuf))
        sflush();
    sbuf[slen++] = c;
}

/* Returns how many columns it took */
static size_t sputs(register const char *p, size_t n)
{
    size_t w = n;

    while (n--) {
        if ((uint8_t)*p < 32) {
            sput('^');
            sput(*p++ + '@');
            w++;
        } else
            sput(*p++);
    }
    return w;
}

static void swipe(size_t w)
{
    while (w--) {
        sput('\b');
        sput(' ');
        sput('\b');
    }
}

/* Has line h the text? */
static int shas(int h, const char *text, size_t n)
{
    register const char *p = hptr[h];
    const char *e = p + hlen[h];

    for (; p + n <= e; p++)
        if (memcmp(p, text, n) == 0)
            return 1;
    return 0;
}

/* Returns the key that ended it, for the line editor, or 0 if that was all */
static uint8_t search(int fd)
{
    static char text[32];
    size_t n = 0, w;
    /* While in the history, the last one is the line that was being typed */
    int top = histend - rl_inhist, at = top, h;
    uint8_t c;
    int r;

    w = sputs(rl_cursor, rl_end - rl_cursor);
    for (h = 0; h < rl_cursor - rl_base; h++)
        w += (uint8_t)rl_base[h] < 32 ? 2 : 1;
    while (1) {
        swipe(w);
        w = sputs("(search: ", 9) + sputs(text, n) + sputs(") ", 2);
        if (at < top)
            /* Not all of a long one, to stay on one row */
            w += sputs(hptr[at], hlen[at] < 40 ? hlen[at] : 40);
        sflush();
        do
            r = read(fd, &c, 1);
        while (r != 1 && (errno == EAGAIN || errno == EWOULDBLOCK));
        if (r != 1)
            c = CTRL('G');
        if (c == CTRL('R')) {
            /* Older, and not the same again */
            for (h = at - 1; h >= 0; h--)
                if (n && shas(h, text, n) && (at == top || hlen[h] != hlen[at] || memcmp(hptr[h], hptr[at], hlen[h])))
                    break;
        } else if (c == '\b' || c == 127) {
            if (n)
                n--;
            for (h = top - 1; h >= 0 && n && !shas(h, text, n); h--);
            at = top;
            if (n == 0)
                continue;
        } else if (c > 31 && n < sizeof(text)) {
            text[n++] = c;
            for (h = at < top ? at : top - 1; h >= 0 && !shas(h, text, n); h--);
            if (h < 0)
                n--;
        } else if (c > 31)
            h = -1;
        else
            break;
        if (h < 0)
            sput('\a');
        else
            at = h;
    }
    swipe(w);
    if (c == CTRL('C') || c == CTRL('G'))
        c = 0;
    else if (at < top) {
        n = hlen[at];
        if (n > rl_bufend - rl_base)
            n = rl_bufend - rl_base;
        memcpy(rl_base, hptr[at], n);
        rl_end = rl_base + n;
    }
    sputs(rl_base, rl_end - rl_base);
    sflush();
    rl_cursor = rl_end;
    return c;
}
#endif

int rl_edit_timeout(int fd, int ofd, const char *prompt,
                char *input, size_t len, uint8_t timeout, int (*timeout_fn)(void))
{
    uint8_t c;
    uint_fast8_t quote = 0;
    uint_fast8_t esc = 0;
    register uint_fast8_t r;
#ifdef WITH_TAB
    uint_fast8_t tabs = 0;
#endif

    rl_base = input;
    rl_end = input;
    rl_cursor = input;
    rl_bufend = input + len - 1;
    rl_fd = ofd;
    rl_inhist = 0;

    write(ofd, prompt, strlen(prompt));

    if (tcgetattr(0, &term) == 0) {
	memcpy(&saved_term, &term, sizeof(saved_term));
	if (!do_cleanup)
            atexit(exit_cleanup);
        do_cleanup = 1;
	term.c_lflag &= ~(ICANON|ECHO);
	/* We want 0, timeout or 1, 0 */
	term.c_cc[VMIN] = !timeout;
	term.c_cc[VTIME] = timeout;
	term.c_cc[VINTR] = 0;
	term.c_cc[VSUSP] = 0;
	term.c_cc[VSTOP] = 0;
	tcsetattr(0, TCSADRAIN, &term);
    }
    /* timeout support ?? */
    while(1) {
        r = read(fd, &c, 1);
        if (r != 1) {
            if (errno != EAGAIN && errno != EWOULDBLOCK)
                break;
            else {
                if (!timeout_fn())
                    continue;
                /* Timer asked for a redraw */
#ifdef WITH_SEARCH
                write(ofd, "\n", 1);
                goto redraw;
#else
                c = CTRL('R');
#endif
            }
        } else {
            if (quote) {
                quote = 0;
                insert(c);
                continue;
            } else if (esc) {
                /* A PC sends ESC [ A or ESC O A, and ESC [ 3 ~ with the number of a key */
                if (esc == 1 && (c == '[' || c == 'O')) {
                    esc = 2;
                    continue;
                }
                if (esc > 1 && ((c >= '0' && c <= '9') || c == ';')) {
                    esc = esc == 2 && c != ';' ? c : 255;
                    continue;
                }
                if (c == '~' && esc > 1) {
                    if (esc == '3')
                        c = 'M';
                    else if (esc == '1' || esc == '7')
                        c = 'H';
                    else if (esc == '4' || esc == '8')
                        c = 'N';
                }
                esc = 0;
                if (c == '~')		/* page up and others: nothing */
                    continue;
                if (c == 'M') {		/* Delete key, never EOF */
                    if (rl_cursor == rl_end)
                        continue;
                    c = CTRL('D');
                } else if (c >= 'A' && c <= 'N')
                    c = CTRL("PNFB E A     E"[c - 'A']);
            }
            else if (c == '\n')
                break;
        }
#ifdef WITH_SEARCH
    again:
#endif
#ifdef WITH_TAB
        if (c != '\t')
            tabs = 0;
#endif
        switch(c) {
#ifdef WITH_TAB
            case '\t':
                if (rl_tab) {
                    static char add[64];
                    register char *p = add;
                    int did = rl_tab(rl_base, rl_cursor - rl_base, tabs, add, sizeof(add));
                    tabs = 1;
                    if (did == RL_TAB_SHOWN)
                        goto redraw;
                    if (did == RL_TAB_NONE)
                        write(ofd, "\a", 1);
                    else {
                        tabs = 0;
                        while (*p) {
                            /* Do not double the space that is already there */
                            if (*p == ' ' && !p[1] && rl_cursor < rl_end && *rl_cursor == ' ')
                                break;
                            insert(*p++);
                        }
                    }
                }
                break;
#endif
            case '\033':
                esc = 1;
                break;
            case '\r':
                break;
            case CTRL('C'):
                write(2, "^C\n", 3);
                exit_cleanup();
                return -2;
            case CTRL('D'):
                /* Delete forwards, unless the line is empty */
                if (rl_end != rl_base) {
                    if (rl_cursor != rl_end) {
                        quoted_putchar(*rl_cursor++);
                        bspace();
                    }
                    break;
                }
                /* Fake EOF check */
                r = 0;
                goto out;
            case '\b':
            case 127:
                if (rl_cursor != rl_base)
                    bspace();
                break;
            case CTRL('U'):
            case CTRL('X'):
                while (rl_cursor != rl_base)
                    bspace();
                break;
            case CTRL('W'):
                while (rl_cursor != rl_base && rl_cursor[-1] == ' ')
                    bspace();
                while (rl_cursor != rl_base && rl_cursor[-1] != ' ')
                    bspace();
                break;
            case CTRL('K'):
                while (rl_cursor != rl_end) {
                    quoted_putchar(*rl_cursor++);
                    bspace();
                }
                break;
            case CTRL('V'):
                quote = 1;
                /* Quote */
                break;
            case CTRL('F'):
                if (rl_cursor < rl_end)
                    quoted_putchar(*rl_cursor++);
                break;
            case CTRL('B'):
                if (rl_cursor > rl_base) {
                    backspace(*--rl_cursor);
                }
                break;
            case CTRL('E'):
                while(rl_cursor < rl_end)
                    quoted_putchar(*rl_cursor++);
                break;
            case CTRL('A'):
                while(rl_cursor != rl_base ) {
                    backspace(*--rl_cursor);
                }
                break;
#ifdef WITH_HISTORY                
            case CTRL('P'):
                history(-1);
                break;
            case CTRL('N'):
                history(1);
                break;
#endif                
#ifdef __arm__
            case CTRL('L'):
                /* Clear the screen, then as for ^R */
                write(ofd, "\033[H\033[J", 6);
                goto redraw;
#endif
            case CTRL('R'):
#ifdef WITH_SEARCH
                if (rl_hbuffer) {
                    c = search(fd);
                    if (c == '\n')
                        goto out;
                    if (c)
                        goto again;
                    break;
                }
#endif
                write(ofd, "\n", 1);
#ifdef __arm__
            redraw:
#endif
                write(ofd, prompt, strlen(prompt));
                reprint_start();
                reprint_end(' ');
                break;
            default:
                if (c > 31)
                    insert(c);
                break;
        }
    }
out:
#ifdef WITH_HISTORY
    if (rl_inhist) {
        if (rl_end != rl_base)
            history_replace();
        else
            history_droplast();
    }
    else if (rl_end != rl_base)
        history_add();
#endif
    write(ofd, "\n", 1);
    exit_cleanup();
    if (rl_end == rl_base && r == 0)
        return -1;		/* EOF */
    return rl_end - rl_base;
}

int rl_edit(int fd, int ofd, const char *prompt, char *input, size_t len)
{
    return rl_edit_timeout(fd, ofd, prompt, input, len, 0, NULL);
}

#ifdef TEST
#include <stdio.h>
char historybuf[384];

int main(int argc, char *argv[])
{
    char buf[256];
    int l;
//    rl_hinit(historybuf, 384);
    while(1) {
        l = rl_edit(0, 1, "> ", buf, 256);
        if (l > 0) {
            buf[l] = 0;
            printf("\"%s\"\n", buf);
        }
        if (l == -1)
            break;
    }
}
#endif
