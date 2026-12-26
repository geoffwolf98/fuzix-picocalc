#include <stdio.h>
#include <string.h>
struct passwd { char *pw_name, *pw_passwd; int pw_uid; };
static struct passwd list[8];
static struct passwd *getpwnam(const char *n) { struct passwd *p; for (p = list; p->pw_name; p++) if (!strcmp(p->pw_name, n)) return p; return NULL; }
#include "crypt.c"
#include "accounts.c"
static int bad, checks;
/* As svr_auth_password() does it. The uid of who gets in, or -1 */
static int in(const char *name, char *password)
{
	struct passwd *p = fuzix_account(name);
	char *c;
	if (!p) return -1;
	c = fcrypt(password, p->pw_passwd);
	if (!c || !p->pw_passwd[0]) return -1;
	return strcmp(c, p->pw_passwd) ? -1 : p->pw_uid;
}
static void ok(int good, const char *w) { checks++; if (!good) { bad++; printf("FAIL  %s\n", w); } }
int main(void)
{
	static char h1[20], h2[20];
	static char *odd[] = { "", "x", "*", "!", "!!", "ab", "abcdefghijkl", "abcdefghijklmn" };
	unsigned i;
	strcpy(h1, fcrypt("Open sesame", "aB")); strcpy(h2, fcrypt("other", "Zz"));
	list[0] = (struct passwd){ "root", h1, 0 }; list[1] = (struct passwd){ "guest", h2, 101 }; list[2] = (struct passwd){ "top", "", 100 };
	ok(in("root", "Open sesame") == 0, "root"); ok(in("guest", "other") == 101, "another one, as himself");
	ok(in("root", "other") == -1 && in("guest", "Open sesame") == -1, "the other's password");
	ok(in("root", "") == -1 && in("root", "open sesame") == -1 && in("root", h1) == -1, "wrong passwords");
	ok(in("top", "") == -1 && in("top", "x") == -1, "no password"); ok(in("nobody", "") == -1 && in("", "") == -1 && !fuzix_account("nobody"), "nobody");
	for (i = 0; i < sizeof(odd) / sizeof(*odd); i++) { list[0].pw_passwd = odd[i]; ok(in("root", "") == -1 && in("root", odd[i]) == -1 && in("root", "x") == -1, "not a password"); }
	printf("%d checks, %d bad\n", checks, bad);
	return bad != 0;
}
