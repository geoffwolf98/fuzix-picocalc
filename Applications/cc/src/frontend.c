/*
 *	Tokenizer
 *
 *	It might be nicer to switch to an algorithm with less meta-data
 *	but we have to balance code size/data size/speed
 */


#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <ctype.h>

#include "symtab.h"
#include "token.h"
#include "target.h"

static char *symtab;

/* itoa10 : always use our own inbuilt one. We don't want to suck in all
   of sscanf */
static char buf[11];	/* Int could be 32bit */

char *utoa10(unsigned int i)
{
	char *p = buf + sizeof(buf);
	int c;

	*--p = '\0';
	do {
		c = i % 10;
		i /= 10;
		*--p = '0' + c;
	} while (i);
	return p;
}

char *itoa10(int i)
{
	char *p;
	if (i >= 0)
		return utoa10(i);
	p = utoa10(-i);
	*--p = '-';
	return p;
}

static unsigned char filename[33] = { "<stdin>" };

static unsigned filechange = 1;

static int isoctal(unsigned char c)
{
	if (c >= '0' && c <= '7')
		return 1;
	return 0;
}

static int iscsymbol(unsigned char c)
{
	if (c == '_' || isalnum(c) || c >= 0x80)
		return 1;
	return 0;
}

static int iscsymstart(unsigned char c)
{
	if (c == '_' || isalpha(c) || c >= 0x80)
		return 1;
	return 0;
}

/*
 *	Glue for now
 */

static unsigned err;
static unsigned line = 1;
static unsigned oldline = 0;

static void colonspace(void)
{
	write(2, ": ", 2);
}

static void writes(const char *p)
{
	unsigned len = strlen(p);
	write(2, p, len);
}

static void report(const char *kind, const char *p)
{
	writes((const char *) filename);
	write(2, ":", 1);
	writes(itoa10(line));
	colonspace();
	writes(kind);
	colonspace();
	writes(p);
	write(2, "\n", 1);
}

void error(const char *p)
{
	report("error", p);
	err++;
}

void warning(const char *p)
{
	report("warning", p);
}

void fatal(const char *p)
{
	error(p);
	exit(1);
}

#define BLOCK 512

static uint8_t buffer[BLOCK];	/* 128 for CPM */
static uint8_t *bufptr = buffer + BLOCK;
static uint16_t bufleft = 0;

/* Pull the input stream in blocks and optimize for our case as this
   is of course a very hot path. This design allows for future running
   on things like CP/M and with the right block size is also optimal for
   Fuzix */

static unsigned bgetc(void)
{
	if (bufleft == 0) {
		bufleft = read(0, buffer, BLOCK);
		if (bufleft == 0)
			return EOF;
		bufptr = buffer;
	}
	bufleft--;
	return *bufptr++;
}

static unsigned pushback;
static unsigned pbstack[2];
static unsigned isnl = 1;
static unsigned lastbslash;

static void directive(void);

unsigned get(void)
{
	int c;
	if (pushback) {
		c = pbstack[--pushback];
		if (c == '\n') {
			isnl = 1;
			line++;
		}
		return c;
	}
	c = bgetc();
	while (c == '#' && isnl) {
		directive();
		c = bgetc();
	}
	isnl = 0;
	if (c == '\n') {
		line++;
		isnl = 1;
	}
	/* backslash newline continuation */
	if (lastbslash && c == '\n')
		c = bgetc();

	if (c == '\\')
		lastbslash = 1;
	else
		lastbslash = 0;

	if (c == EOF)
		return 0;
	return c;
}

unsigned get_nb(void)
{
	unsigned c;
	do {
		c = get();
	} while (c && isspace(c));
	return c;
}

void unget(unsigned c)
{
	if (pushback >= 2)
		fatal("double pushback");
	pbstack[pushback++] = c;
	if (c == '\n')
		line--;
}

void required(unsigned cr)
{
	unsigned c = get();
	if (c != cr) {
		error("expected quote");
		unget(c);
	}
}

/* # directive from cpp # line file - # line "file" */
/* TODO file name saving */
static void directive(void)
{
	unsigned char *p = filename;
	unsigned c;

	line = 0;

	do {
		c = bgetc();
	} while (isspace(c));

	while (isdigit(c)) {
		line = 10 * line + c - '0';
		c = bgetc();
	}
	if (c == '\n')
		return;

	/* Should be a quote next */
	c = bgetc();
	if (c == '"') {
		while ((c = bgetc()) != EOF && c != '"') {
			/* Skip magic names */
			if (p == filename && c == '<')
				p = filename + 32;
			if (c == '/')
				p = filename;
			else if (p < filename + 32)
				*p++ = c;
		}
		filechange = 1;
	}
	*p = 0;
	while ((c = bgetc()) != EOF) {
		if (c == '\n')
			return;
	}
	fatal("bad cpp");
}


#define NHASH	64

/* We could infer the symbol number from the table position in theory */

static struct name symbols[MAXNAME];
static struct name *nextsym = symbols;
static struct name *symbase;	/* Base of post keyword symbols */
static struct name *symhash[NHASH];
/* Start of symbol range */
static unsigned symnum = T_SYMBOL;

/*
 *	Add a symbol to our symbol tables as we discover it. Log the
 *	fact if tracing.
 */
static struct name *new_symbol(const char *name, unsigned hash, unsigned id)
{
	struct name *s;
	if (nextsym == symbols + MAXNAME)
		fatal("too many symbols");
	s = nextsym++;
	strncpy(s->name, name, NAMELEN);
	s->next = symhash[hash];
	s->id = id;
	symhash[hash] = s;
	return s;
}

/*
 *	Find a symbol in a given has table	
 */
static struct name *find_symbol(const char *name, unsigned hash)
{
	struct name *s = symhash[hash];
	while (s) {
		if (strncmp(s->name, name, NAMELEN) == 0)
			return s;
		s = s->next;
	}
	return NULL;
}

/*
 *	A simple but adequate hashing algorithm. A better one would
 *	be worth it for performance.
 */
static unsigned hash_symbol(const char *name)
{
	int hash = 0;
	uint8_t n = 0;

	while (*name && n++ < NAMELEN)
		hash += *name++;
	return (hash & (NHASH - 1));
}

static void write_symbol_table(void)
{
	unsigned len = (uint8_t *) nextsym - (uint8_t *) symbase, part;
	uint8_t n[2], *p = (uint8_t *) symbase;

	/* FIXME: proper temporary file! */
	int fd = open(symtab, O_WRONLY | O_CREAT | O_TRUNC, 0600);
	if (fd == -1) {
		perror(symtab);
		exit(1);
	}
	n[0] = len;
	n[1] = len >> 8;
	if (write(fd, n, 2) != 2)
		error("symbol I/O");
	/* A write can be of less than 32 kB at once here */
	while (len) {
		part = len > 16384 ? 16384 : len;
		if (write(fd, p, part) != part) {
			error("symbol I/O");
			break;
		}
		p += part;
		len -= part;
	}
	close(fd);
}

/*
 *	Token stream writing. We have a single special case to handle
 *	which is strings.
 */

static uint8_t outbuf[BLOCK];
static uint8_t *outptr = outbuf;

static void outbyte(unsigned char c)
{
	*outptr++ = c;
	if (outptr == outbuf + BLOCK) {
		outptr = outbuf;
		if (write(1, outbuf, BLOCK) != BLOCK)
			error("I/O");
	}
}

static void outflush(void)
{
	unsigned len = outptr - outbuf;
	if (len && write(1, outbuf, len) != len)
		error("I/O");
}

static void outbyte_quoted(unsigned char c)
{
	if (c == 0 || c == 0xFF)
		outbyte(0xFF);
	if (c == 0)
		outbyte(0xFE);
	else
		outbyte(c);
}

static unsigned char tokdata[16];
static unsigned char *tokptr = tokdata;

static void encode_byte(unsigned c)
{
	*tokptr++ = c;
}

static void write_token(unsigned c)
{
	unsigned char *tp;
	unsigned n = 0;
	if (oldline != line || filechange) {
		oldline = line;
		outbyte(T_LINE & 0xFF);
		outbyte(T_LINE >> 8);
		outbyte(line);
		if (filechange) {
			outbyte(0x80 | (line >> 8));
			tp = filename;
			while (*tp && n++ < 32)
				outbyte(*tp++);
			outbyte(0);
		} else
			outbyte(line >> 8);
		filechange = 0;
	}
	/* Write the token, then any data for it */
	outbyte(c);
	outbyte(c >> 8);
	tp = tokdata;
	while (tp < tokptr)
		outbyte(*tp++);
	/* Reset the data pointer */
	tokptr = tokdata;
}

/* C keywords, ignoring all the modern crap */

static const char *keytab[] = {
	/* Types */
	"char",
	"double",
	"enum",
	"float",
	"int",
	"long",
	"short",
	"signed",
	"struct",
	"union",
	"unsigned",
	"void",
	/* Storage classes */
	"auto",
	"extern",
	"register",
	"static",
	/* Modifiers */
	"const",
	"volatile",
	/* Then the rest */
	"break",
	"case",
	"continue",
	"default",
	"do",
	"else",
	"for",
	"goto",
	"if",
	"return",
	"sizeof",
	"switch",
	"typedef",
	"while",
	/* Nonsense */
	"restrict",
	NULL
};

/* Add keywords. These get added first so they head the hash lists */
static void keywords(void)
{
	const char **p = keytab;
	int i = T_KEYWORD;
	while (*p) {
		new_symbol(*p, hash_symbol(*p), i++);
		p++;
	}
	symbase = nextsym;
}

/* Read the rest of the symbol name, plus a terminator */
static void get_symbol_tail(char *p)
{
	unsigned n = NAMELEN - 2;
	unsigned c;
	while ((c = get()) != 0) {
		if (!iscsymbol(c))
			break;
		if (n) {
			n--;
			*p++ = c;
		}
	}
	*p = 0;
	unget(c);
}

/* Also does keywords */
static void skip_brackets(void)
{
	unsigned c, depth = 0;

	do {
		c = get_nb();
		if (c == '(')
			depth++;
		else if (c == ')')
			depth--;
	} while (c && depth);
}

/* Returns 0 if there is nothing to see */
static unsigned tokenize_symbol(unsigned c)
{
	char symstr[NAMELEN];
	unsigned h;
	struct name *s;
	*symstr = c;
	get_symbol_tail(symstr + 1);
	/* We can't do cunning tricks to spot labels in this pass because
	   foo: is ambiguous between a label and a ?: */
	/* What other compilers have, and what makes no difference here */
	if (strcmp(symstr, "__attribute__") == 0) {
		skip_brackets();
		return 0;
	}
	if (strcmp(symstr, "inline") == 0 || strcmp(symstr, "__inline__") == 0
	    || strcmp(symstr, "__inline") == 0 || strcmp(symstr, "__extension__") == 0)
		return 0;
	h = hash_symbol(symstr);
	s = find_symbol(symstr, h);
	if (s)
		return s->id;
	return new_symbol(symstr, h, symnum++)->id;
}

static uint16_t rtype;
static uint64_t result;

static void overflow(void)
{
	error("overflow");
}

/*
 *	Decimal numbers, and what is left of an octal one that has a point.
 *	The library makes the value of one with a fraction or an exponent.
 */
static double fvalue;

static void dec_format(unsigned c)
{
	static char digits[64];
	unsigned n = 0, is_float = 0, big = 0;
	uint64_t sum = 0;

	while (1) {
		if (isdigit(c)) {
			if (sum > UINT64_MAX / 10 || (sum == UINT64_MAX / 10 && c > '5'))
				big = 1;
			sum = sum * 10 + c - '0';
		} else if (c == '.' || c == 'e' || c == 'E')
			is_float = 1;
		else if ((c != '-' && c != '+') || n == 0 || toupper(digits[n - 1]) != 'E')
			break;
		if (n < sizeof(digits) - 1)
			digits[n++] = c;
		else if (c == 'e' || c == 'E' || !is_float)
			error("number too long");
		c = get();
	}
	unget(c);
	if (is_float) {
		digits[n] = 0;
		fvalue = strtod(digits, NULL);
		rtype = T_FLOATVAL;
		return;
	}
	if (big)
		overflow();
	result = sum;
	rtype = T_INTVAL;
}

/*
 *	Hex format
 *	- parse a hex number
 *	- if we find a P or a . then it's a float
 */

static unsigned unhex(unsigned c)
{
	c = toupper(c);
	c -= '0';
	if (c > 9)
		c -= 7;
	return c;
}

static void hex_format(void)
{
	uint64_t sum = 0, n;
	unsigned c;
	unsigned ex = 0;

	/* Parse digits before . : could be integer or float */
	while (1) {
		c = get();
		if (c == '.' || c == 'P' || c == 'p')
			break;
		if (!isxdigit(c)) {
			/* Done */
			unget(c);
			if (ex == 0) {
				result = sum;
				rtype = T_INTVAL;
				return;
			}
			/* Oversized integer */
			error("range");
			return;
		}
		c = unhex(c);
		n = sum << 4;

		if (n >= sum)
			sum = n + c;
		else
			/* Digits we are parsing are not relevant, but remember
			   the shift */
			ex += 4;
	}
	unget(c);
	error("no floating point in hexadecimal");
}

/*
 *	We parsed a 0, check for 0x or octal
 */
static void oct_format(void)
{
	uint64_t sum = 0, n;
	unsigned c;

	c = get();
	if (c == 'x' || c == 'X') {
		hex_format();
		return;
	}
	if (c == '.' || c == 'e' || c == 'E') {
		dec_format(c);
		return;
	}

	while (c >= '0' && c <= '7') {
		n = (sum << 3) + c - '0';
		if (n < sum)
			overflow();
		sum = n;
		c = get();
	}
	/* Done */
	unget(c);
	result = sum;
	rtype = T_INTVAL;
}

/*
 *	Leading digit
 *	0	octal or hex
 *	other	decimal
 *
 *	Parse a C number. The statics result and rtype
 *	are set up as the bits and the float/int status
 */
static void parse_digits(unsigned c)
{
	if (c == '0')
		oct_format();
	else
		dec_format(c);
}


static void encode_number(uint64_t v)
{
	unsigned i;

	for (i = 0; i < 64; i += 8)
		encode_byte(v >> i);
}

static unsigned tokenize_numeric(unsigned c)
{
	unsigned force_unsigned = 0;
	unsigned force_long = 0;
	unsigned force_float = 0;
	unsigned decimal = c != '0';
	unsigned cup;

	parse_digits(c);

	/* Look for trailing type information */
	while (1) {
		c = get();
		cup = toupper(c);
		if (cup == 'F' && !force_float)
			force_float = 1;
		else if (cup == 'U' && !force_unsigned)
			force_unsigned = 1;
		else if (cup == 'L' && force_long < 2)
			force_long++;
		else {
			unget(c);
			break;
		}
	}
	if (rtype == T_FLOATVAL) {
		uint64_t v = 0;
		float f = fvalue;

		if (force_unsigned)
			error("invalid type specifiers");
		if (force_float) {
			memcpy(&v, &f, 4);
			rtype = T_FLTVAL;
		} else
			memcpy(&v, &fvalue, 8);
		encode_number(v);
		return rtype;
	}
	if (force_float)
		error("invalid type specifiers");
	encode_number(result);
	/* The first type that it fits in. An int and a long are the same. A
	   decimal number is only unsigned if it says so. */
	if (force_long < 2) {
		if (!force_unsigned && result <= TARGET_MAX_INT)
			return T_INTVAL;
		if (result <= TARGET_MAX_UINT && (force_unsigned || !decimal))
			return T_UINTVAL;
	}
	if (force_unsigned || result > INT64_MAX)
		return T_ULLVAL;
	return T_LLVAL;
}

static unsigned tokenize_number(unsigned c)
{
	return tokenize_numeric(c);
}

static unsigned hexpair(void)
{
	unsigned c, c2;
	c = get();
	if (!isxdigit(c)) {
		warning("invalid hexadecimal escape");
		return T_INVALID;
	}
	c2 = get();
	if (!isxdigit(c2)) {
		warning("invalid hexadecimal escape");
		return T_INVALID;
	}
	return (unhex(c) << 4) | unhex(c2);
}

static unsigned octalset(unsigned c)
{
	unsigned int n = c - '0';
	int ct = 1;
	while (ct++ < 3) {
		c = get();
		if (!isoctal(c)) {
			unget(c);
			return n;
		}
		n <<= 3;
		n |= c - '0';
	}
	return n;
}

static unsigned escaped(unsigned c)
{
	/* Simple cases first */
	switch (c) {
	case 'a':
		return 0x07;
	case 'b':
		return 0x08;
	case 'e':
		return 0x1B;	/* Non standard but common */
	case 'f':
		return 0x0C;
	case 'n':
		return 0x0A;
	case 'r':
		return 0x0D;
	case 't':
		return 0x09;
	case 'v':
		return 0x0B;
	case '\\':
		return '\\';
	case '\'':
		return '\'';
	case '"':
		return '"';
	case '?':
		return '?';	/* Not that we suport the trigraph nonsense */
	}
	/* Now the numerics */
	if (c == 'x')
		return hexpair();
	if (isdigit(c))
		return octalset(c);
	warning("invalid escape code");
	return T_INVALID;
}

static unsigned tokenize_char(void)
{
	unsigned c = get();
	unsigned c2;
	if (c != '\\') {
		/* Encode as a value */
		encode_number(c);
		c = get();
		if (c != '`') {
			unget(c);
			required('\'');
		}
		return T_INTVAL;
	}
	c2 = get();
	c = escaped(c2);
	required('\'');
	if (c == T_INVALID)
		/* Not a valid escape */
		encode_number(c2);
	else
		encode_number(c);
	return T_INTVAL;
}

static unsigned tokenize_string(void)
{
	/* We escape any internal \0 or \FF so we can parse this without
	   buffers, and likewise write it to data the other end the same way */
	unsigned c, c2;
	write_token(T_STRING);

	/* This is slightly odd because we do the string catenation here too */
	do {
		while ((c = get()) != '"') {
			if (c == 0 || c == '\n') {
				error("no end of string");
				break;
			}
			if (c != '\\') {
				outbyte_quoted(c);
			} else {
				c2 = get();
				c = escaped(c2);
				if (c == T_INVALID)
					outbyte_quoted(c2);
				else
					outbyte_quoted(c);
			}
		}
		c = get_nb();
	} while (c == '"');
	unget(c);
	outbyte_quoted(0);
	outbyte(0);
	return T_STRING_END;
}

static char *doublesym = "+-=<>|&";
static char *symeq = "+-/*^!|&%<>";
static char *unibyte = "()[]{}&*/%+-?:^<>|~!=;.,";

static unsigned tokenize(void)
{
	unsigned c, c2, c3;
	char *p;

	while (1) {
		c = get_nb();
		if (c == 0)
			return T_EOF;
		if (!iscsymstart(c))
			break;
		c = tokenize_symbol(c);
		if (c)
			return c;
	}
	if (isdigit(c))
		return tokenize_number(c);
	if (c == '\'')
		return tokenize_char();
	if (c == '"')
		return tokenize_string();
	/* Look for things like ++ */
	c2 = get();
	/* Funny case - whilst . is a token . followed by a digit is part
	   of a number */
	if (c == '.' && isdigit(c2)) {
		unget(c2);
		return tokenize_number(c);
	}
	if (c2 == c) {
		p = strchr(doublesym, c);
		if (p) {
			if (c == '<' || c == '>') {
				c3 = get();
				if (c3 == '=') {
					if (c == '<')
						return T_SHLEQ;
					return T_SHREQ;
				}
				unget(c3);
			}
			/* Double sym */
			return T_DOUBLESYM + p - doublesym;
		}
	}
	/* Now deal with the other double symbol cases */
	if (c == '-' && c2 == '>')
		return T_POINTSTO;
	if (c == '.' && c2 == '.') {
		c3 = get();
		if (c3 == '.')
			return T_ELLIPSIS;
		unget(c3);
	}
	/* The '=' cases */
	if (c2 == '=') {
		p = strchr(symeq, c);
		if (p)
			return T_SYMEQ + p - symeq;
	}
	unget(c2);
	/* Symbols that only have a 1 byte form */
	p = strchr(unibyte, c);
	if (p)
		return c;	/* Map to self */
	/* Not valid C */
	error("nonsense in C");
	/* I'm a teapot */
	return T_POT;
}

/* Tokenizer as a standalone pass */
int main(int argc, char *argv[])
{
	unsigned t;
	symtab = argv[1];
	if (symtab == NULL)
		symtab = ".symtab";
	keywords();
	do {
		t = tokenize();
		write_token(t);
	} while (t != T_EOF);
	/* Write the remaining decode */
	outflush();
	write_symbol_table();
	return err != 0;
}
