/* python [-i] [-c command | -m module | file | -] [argument...] */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include "py/builtin.h"
#include "py/compile.h"
#include "py/cstack.h"
#include "py/gc.h"
#include "py/mphal.h"
#include "py/mperrno.h"
#include "py/runtime.h"
#include "extmod/vfs.h"
#include "extmod/vfs_posix.h"
#include "shared/runtime/pyexec.h"
#include "port/fuzix.h"

#define FIRST_HEAP	24576

static int uncaught(mp_obj_t e)
{
	mp_int_t code = 1;

	mp_hal_set_interrupt_char(-1);
	fuzix_flush();
	if (mp_obj_is_subclass_fast(MP_OBJ_FROM_PTR(mp_obj_get_type(e)), MP_OBJ_FROM_PTR(&mp_type_SystemExit))) {
		mp_obj_t v = mp_obj_exception_get_value(e);

		if (v == mp_const_none)
			return 0;
		if (mp_obj_get_int_maybe(v, &code))
			return code & 255;
		mp_obj_print_helper(&mp_stderr_print, v, PRINT_STR);
		mp_print_str(&mp_stderr_print, "\n");
		return 1;
	}
	mp_obj_print_exception(&mp_stderr_print, e);
	return 1;
}

/* A text, or a file ("-" is the standard input), or a module */
static int run(const char *text, const char *file, const char *module)
{
	nlr_buf_t nlr;
	mp_lexer_t *lex;
	mp_parse_tree_t tree;
	mp_obj_t f;
	qstr name;

	mp_hal_set_interrupt_char(3);
	if (nlr_push(&nlr))
		return uncaught(MP_OBJ_FROM_PTR(nlr.ret_val));
	if (module) {
		mp_obj_t a[4] = { mp_obj_new_str_from_cstr(module), mp_const_none, mp_const_none, mp_const_false };
		mp_builtin___import__(4, a);
	} else {
		if (text)
			lex = mp_lexer_new_from_str_len(MP_QSTR__lt_stdin_gt_, text, strlen(text), 0);
		else if (strcmp(file, "-") == 0) {
			vstr_t v;
			char b[128];
			int n;

			vstr_init(&v, 256);
			while ((n = read(0, b, sizeof(b))) > 0)
				vstr_add_strn(&v, b, n);
			lex = mp_lexer_new_from_str_len(MP_QSTR__lt_stdin_gt_, v.buf, v.len, 0);
		} else
			lex = mp_lexer_new_from_file(qstr_from_str(file));
		name = lex->source_name;
		if (!text)
			mp_store_global(MP_QSTR___file__, MP_OBJ_NEW_QSTR(name));
		tree = mp_parse(lex, MP_PARSE_FILE_INPUT);
		f = mp_compile(&tree, name, false);
		mp_call_function_0(f);
	}
	mp_handle_pending(MP_HANDLE_PENDING_CALLBACKS_AND_EXCEPTIONS);
	nlr_pop();
	mp_hal_set_interrupt_char(-1);
	return 0;
}

static void arguments(char **argv, int from, int to)
{
	for (; from < to; from++)
		mp_obj_list_append(mp_sys_argv, mp_obj_new_str_from_cstr(argv[from]));
}

static int usage(void)
{
	fputs("usage: python [-i] [-c command | -m module | file | -] [argument...]\n", stderr);
	return 2;
}

static int __attribute__((noinline)) go(int argc, char **argv)
{
	static mp_obj_t path[2];
	const char *text = NULL, *file = NULL, *module = NULL, *p;
	char *heap;
	struct stat st;
	int a, inspect = 0, r = 0;

	for (a = 1; a < argc && argv[a][0] == '-' && argv[a][1]; a++) {
		if (strcmp(argv[a], "-i") == 0)
			inspect = 1;
		else if (strcmp(argv[a], "-c") == 0 && a + 1 < argc) {
			text = argv[a + 1];
			break;
		} else if (strcmp(argv[a], "-m") == 0 && a + 1 < argc) {
			module = argv[++a];
			break;
		} else
			return usage();
	}
	if (!text && !module && a < argc)
		file = argv[a];

	heap = malloc(FIRST_HEAP);
	if (heap == NULL) {
		fputs("python: not enough memory\n", stderr);
		return 1;
	}
	gc_init(heap, heap + FIRST_HEAP);
	mp_init();
	fuzix_start();
	{
		mp_obj_t args[2] = { MP_OBJ_TYPE_GET_SLOT(&mp_type_vfs_posix, make_new)(&mp_type_vfs_posix, 0, 0, NULL), MP_OBJ_NEW_QSTR(MP_QSTR__slash_) };
		mp_vfs_mount(2, args, (mp_map_t *)&mp_const_empty_map);
		MP_STATE_VM(vfs_cur) = MP_STATE_VM(vfs_mount_table);
	}
	mp_sys_path = mp_obj_new_list(0, NULL);
	/* Modules next to the program, then those of the system */
	p = file ? strrchr(file, '/') : NULL;
	mp_obj_list_append(mp_sys_path, p ? mp_obj_new_str_via_qstr(file, p == file ? 1 : p - file) : MP_OBJ_NEW_QSTR(MP_QSTR_));
	mp_obj_list_append(mp_sys_path, MP_OBJ_NEW_QSTR(MP_QSTR__slash_usr_slash_lib_slash_python));
	mp_obj_list_init(MP_OBJ_TO_PTR(mp_sys_argv), 0);
	if (text) {
		arguments(argv, a, a + 1);
		arguments(argv, a + 2, argc);
	} else if (a < argc)
		arguments(argv, a, argc);
	else
		mp_obj_list_append(mp_sys_argv, MP_OBJ_NEW_QSTR(MP_QSTR_));

	if (file && strcmp(file, "-") && stat(file, &st)) {
		fprintf(stderr, "python: %s: %s\n", file, strerror(errno));
		return 2;
	}
	if (text || file || module)
		r = run(text, file, module);
	else if (!isatty(0))
		r = run(NULL, "-", NULL);
	else
		inspect = 1;
	if (inspect) {
		pyexec_friendly_repl();
		r = 0;
	}
	fuzix_end();
	return r;
}

int main(int argc, char **argv)
{
	int r;

	/* 2 kB of it are for what does not look */
	mp_cstack_init_with_sp_here(PYTHON_STACK + 4096 - 2048 - 1024);
	r = go(argc, argv);
	return r;
}

void nlr_jump_fail(void *val)
{
	fuzix_end();
	fputs("python: error outside of a program\n", stderr);
	_exit(1);
}
