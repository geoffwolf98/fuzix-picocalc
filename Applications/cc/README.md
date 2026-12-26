# The C compiler that runs on the device

`cc` runs these one after the other, each with all of the memory a program can
have:

| Program | What it does | From |
|---|---|---|
| `cpp` | preprocessor | `cpp/`, dev86's, as it is in the Fuzix Compiler Kit |
| `cc0` | text to tokens | `src/frontend.c`, the kit |
| `cc1` | tokens to expression trees | `src/`, the kit |
| `cc2` | trees to an ELF object | `src/backend.c`, the kit; `src/backend-armm33.c`, new |
| `ld` | objects and libraries to a program | `src/ld.c`, new |

`include/` has the headers that belong to a compiler and not to a library.
`pack.py` collects the headers and the libraries for the image. `build.sh FOLDER`
makes it all.

## Origin

[Fuzix Compiler Kit](https://github.com/EtchedPixels/Fuzix-Compiler-Kit),
7b2a72e, by Alan Cox and contributors. Its README, in `src/`, says that the
compiler is under the GPL version 3 (`src/COPYING`); what is new in `src/` is
too. The preprocessor is by Bruce Evans, Robert de Bath, Alan Cox and others,
under the GPL version 2 (`cpp/COPYING`).

The programs that it makes contain parts of FUZIX's library (LGPL) and of
libgcc (GPL with the runtime exception), not of the compiler.

## Changes to the kit

For the processor: Thumb-2 code for the Cortex-M33 with the ABI of GCC, so that
objects of both can go in one program; 32-bit int and pointers, 64-bit long long
and double.

In the language: long long, assignment of structs, starting values for arrays and
structs in functions, declarations between statements, names in an inner block,
functions with old style arguments, `static` before or after a declaration without it,
casts to void, `__VA_ARGS__`, 31 significant characters in names. Alignment
in structs as in GCC.

In both: messages with the file, line and name; higher limits; a check of the
stack in all that calls itself, as there is no memory protection; faults that
damaged source files showed, such as endless loops at the end of a file.

## Tests

`Kernel/platform/platform-rpipico/tests/cc/run.py` runs the compiler itself on
an emulated processor, and then the programs that it made.
