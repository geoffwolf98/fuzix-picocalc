/*
 * xargs.c
 *
 * Copyright 2000 Alistair Riddoch
 * ajr@ecs.soton.ac.uk
 *
 * This file may be distributed under the terms of the GNU General Public
 * License v2, or at your option any later version.
 */

/*
 * This is a small version of xargs for use in the ELKS project.
 * It is not fully functional, and may not be the most efficient
 * implementation for larger systems. It minimises memory usage and
 * code size.
 */

#include <stdio.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#define MAX_ARGS 500
#define MAX_IARGS 50
/* The kernel takes 4096, see args_read() in syscall_execelf32.c */
#define MAX_CHARS 4000

#define DEFAULT_CMD "/bin/echo"

int max_args = MAX_ARGS;
int max_chars = MAX_CHARS;
int status = 0;		/* 123 when a command failed */
int zeros;		/* -0: what we read ends with a 0, not with a space */
int not_empty;		/* -r: without arguments do not run it at all */
int trace;		/* -t: say what is run */

char * progname;

/* Command to run if none specified */
char * default_cmd = DEFAULT_CMD;

/* New arguments for programs */
int nargc;
char * nargv[MAX_ARGS + MAX_IARGS + 2];

/*
 *
 * usage()
 *
 * Display usage information.
 *
 */

void usage(char ** argv)
{
	fprintf(stderr, "usage: %s [-0rt] [-n max-args] [-s max-chars] [command [initial-arguments]]\n", argv[0]);
	exit(1);
}

/*
 *
 * do_args()
 *
 * Interpret command switches from the command line.
 *
 * int argc;		As passed to main().
 * char ** argv;	As passed to main().
 *
 * RETURN		Num of arguments interpreted.
 *
 */


int do_args(int argc, char ** argv)
{
	int c;

	/* The options end where the command begins, it can have its own */
	while (optind < argc && argv[optind][0] == '-' &&
	       (c = getopt(argc, argv, "0n:rs:t")) != -1) {
		switch (c) {
		case '0':
			zeros = 1;
			break;
		case 'n':
			max_args = atoi(optarg);
			if (max_args < 1)
				usage(argv);
			break;
		case 'r':
			not_empty = 1;
			break;
		case 's':
			max_chars = atoi(optarg);
			if (max_chars < 1)
				usage(argv);
			break;
		case 't':
			trace = 1;
			break;
		default:
			usage(argv);
		}
	}
	if (max_args > MAX_ARGS)
		max_args = MAX_ARGS;
	if (max_chars > MAX_CHARS)
		max_chars = MAX_CHARS;
	return optind;
}

/*
 *
 * build_cmd()
 *
 * Build the initial portion of the argv array to be used to run
 * commands from the command line arguments given for xargs.
 *
 * int argc;		Number of arguments left.
 * char ** argv;	Pointer to the first item in main()'s argv for us.
 *
 */

void build_cmd(int argc, char ** argv)
{
	int i;

	if (argc > (MAX_IARGS + MAX_ARGS - max_args)) {
		fprintf(stderr, "%s: Too many initial arguments.\n", progname);
		exit(1);
	}
	for(i = 0; i < argc; i++) {
		nargv[i] = argv[i];
	}
	nargc += argc;
}

#define BSIZE 64
#define out_of_mem() { perror("malloc"); exit(1); }

/*
 * next_token()
 *
 * Read standard in and get the next argument.
 * Returns NULL on end of file.
 *
 */

char * next_token(void)
{
	int size = BSIZE;
	int tail = 0;
	char * buf = malloc(BSIZE);

	if (buf == NULL) {
		out_of_mem();
	}
	for(;;) {
		int inp = fgetc(stdin);
		if (zeros && inp != EOF) {
			buf[tail] = inp;
			if (inp == 0)
				return buf;
			tail++;
		} else
		switch (inp) {
			case EOF:
				if (tail != 0) {
					buf[tail] = '\0';
				} else {
					free(buf);
					buf = NULL;
				}
				return buf;
				break;
			case ' ':
			case '\t':
			case '\n':
				if (tail != 0) {
					buf[tail] = '\0';
					return buf;
				}
				break;
			default:
				buf[tail++] = inp;
				break;
		}
		/* Leave room for the 0 at the end */
		if (tail >= size) {
			size += BSIZE;
			buf = realloc(buf, size);
			if (buf == NULL) {
				out_of_mem();
			}
		}
			
	}
}

/*
 *
 * run()
 *
 * Fork, exec and wait for the commant to complete.
 *
 * Parameters are as for execvp.
 *
 * We use vfork as this is a good saving under elks.
 *
 */

void run(char * argv0, char ** argv)
{
	int pid, st;

	if (trace) {
		for (st = 0; argv[st]; st++)
			fprintf(stderr, "%s ", argv[st]);
		fputc('\n', stderr);
	}
	pid = fork();
	switch (pid) {
		case -1:
			perror("fork");
			exit(1);
			break;
		case 0:
			break;
		default:
			if (waitpid(pid, &st, 0) != pid)
				status = 123;
			else if (!WIFEXITED(st)) {
				fprintf(stderr, "%s: %s: ended by signal %d\n", progname, argv0, WTERMSIG(st));
				exit(125);
			} else if (WEXITSTATUS(st) == 126 || WEXITSTATUS(st) == 127)
				exit(WEXITSTATUS(st));
			else if (WEXITSTATUS(st) == 255) {
				fprintf(stderr, "%s: %s: exited with status 255; aborting\n", progname, argv0);
				exit(124);
			} else if (st)
				status = 123;
			return;
	}
	execvp(argv0, argv);
	pid = errno;
	perror(argv0);
	_exit(pid == ENOENT ? 127 : 126);
}

int main(int argc, char ** argv)
{
	int num_args;
	int new_argc;
	int fixed, chars, len;
	char * tok;

	progname = argv[0];
	num_args = do_args(argc, argv);

	if (num_args >= argc) {
		build_cmd(1, &default_cmd);
	} else {
		build_cmd(argc - num_args, &argv[num_args]);
	}

	fixed = 0;
	for (len = 0; len < nargc; len++) {
		fixed += strlen(nargv[len]) + 1;
	}

	/* tok is one ahead: what no longer fits goes to the next command */
	tok = next_token();
	if (tok == NULL && !not_empty) {
		nargv[nargc] = NULL;
		run(nargv[0], nargv);
	}
	while (tok != NULL) {
		int i;

		new_argc = nargc;
		chars = fixed;
		do {
			len = strlen(tok) + 1;
			if (chars + len > max_chars) {
				break;
			}
			chars += len;
			nargv[new_argc++] = tok;
			tok = next_token();
		} while (tok != NULL && new_argc < nargc + max_args);
		if (new_argc == nargc) {
			fprintf(stderr, "%s: too long: %s\n", progname, tok);
			exit(1);
		}
		nargv[new_argc] = NULL;
		run(nargv[0], nargv);
		for(i = nargc; i < new_argc; i++) {
			free(nargv[i]);
		}
	}

	exit(status);
}
