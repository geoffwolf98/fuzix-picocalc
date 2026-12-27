/* FUZIX gives a program 4 kB of stack, above everything else. This is the last of
   what is below it, so the stack can grow into it. build.sh looks if it is. */
char frotz_more_stack[12288] __attribute__((common, aligned(8)));
