/*
 *	SYS5 style killall: a signal for everything. With a name, only for the
 *	programs of that name.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <proc.h>
#include <fcntl.h>

static pid_t pid, ppid;
static struct p_tab_buffer buf;

static void writes(int fd, const char *p)
{
    write(fd, p, strlen(p));
}

/* The kernel keeps the first 8 letters of how it was started: sshd, /bin/ssh, -fsh */
static int is_called(const char *name)
{
    char is[sizeof(buf.p_tab.p_name) + 1];
    char *p = is, *q;
    size_t room;

    memcpy(is, buf.p_tab.p_name, sizeof(is) - 1);
    is[sizeof(is) - 1] = 0;
    if (*p == '-')
        p++;
    while ((q = strchr(p, '/')) != NULL)
        p = q + 1;
    room = is + sizeof(is) - 1 - p;
    /* What did not fit can not be compared, but too little says nothing */
    return *p && (strcmp(p, name) == 0 ||
        (strlen(p) == room && room >= 4 && strncmp(p, name, room) == 0));
}

static int kill_pids(int sig, const char *name)
{
    int fd = open("/dev/proc", O_RDONLY);
    int nodesize;
    int procs;
    int ct = 0;
    int i;

    if (fd == -1) {
        perror("/dev/proc");
        return 255;
    }
    if (ioctl(fd, 2, (char *)&nodesize) != 0) {
        perror("ioctl");
        return 255;
    }
    if (nodesize > sizeof(buf)) {
        writes(2, "killall: mismatch with kernel.\n");
        exit(1);
    }
    if (ioctl(fd, 1, (char *)&procs) != 0) {
        perror("ioctl");
        return 255;
    }
    for (i = 0; i < procs; i++) {
        if (read(fd, (char *)&buf, nodesize) != nodesize) {
            perror("read");
            return 255;
        }
        if (buf.p_tab.p_status != P_EMPTY && buf.p_tab.p_pid != ppid && buf.p_tab.p_pid != pid && buf.p_tab.p_pid != 1 && (!name || is_called(name))) {
            if (kill(buf.p_tab.p_pid, sig) == 0)
                ct++;
            else if (name)
                perror(name);
        }
    }
    close(fd);
    return ct;
}

int main(int argc, char *argv[])
{
    int sig = SIGTERM;
    const char *name = NULL;
    char *p;
    int i, n;

    for (i = 1; i < argc; i++) {
        p = argv[i];
        if (i == 1 && *p == '-')
            p++;
        n = strtol(p, &p, 10);
        if (i == 1 && p != argv[i] && !*p && n > 0)
            sig = n;
        else if (!name && *argv[i] && *argv[i] != '-')
            name = argv[i];
        else {
            writes(2, "killall [-signal] [name]\n");
            return 1;
        }
    }
    pid = getpid();
    ppid = getppid();
    n = kill_pids(sig, name);
    if (!name)
        return n;
    if (n == 0) {
        writes(2, name);
        writes(2, ": not running\n");
    }
    return n == 0 || n == 255;
}
