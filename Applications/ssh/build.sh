# build.sh client|server|scp FOLDER: compiles into FOLDER, a new one, and makes FOLDER/ssh, sshd or scp
cd "$(dirname "$0")" || exit 1
R=$(cd ../.. && pwd); P=$R/Kernel/platform/platform-rpipico
O=$2; mkdir -p "$O" || exit 1
case $1 in client) EXTRA="-DDROPBEAR_CLIENT=1 -I$P"; NOT="src_svr-\|sshpty\|loginrec"; N=ssh;; server) EXTRA="-DDROPBEAR_SERVER=1 -I$P"; NOT=src_cli-; N=sshd;; scp) EXTRA="-DDROPBEAR_CLIENT=1 -D_BSD_SOURCE -I$P"; NOT=none; N=scp;; *) exit 1;; esac
export N O CF="-mcpu=cortex-m33 -mthumb -mfloat-abi=soft -mword-relocations -Os -g -ffunction-sections -fdata-sections -fno-strict-aliasing -fomit-frame-pointer -fno-builtin -w -isystem port -isystem $R/Library/include -include port/port.h -I. -Isrc -Ilibtomcrypt/src/headers -Ilibtommath -DLOCALOPTIONS_H_EXISTS=1 $EXTRA"
( if [ $N = scp ]; then echo src/scp.c src/scpmisc.c src/atomicio.c src/compat.c port/scp.c | tr " " "\n"; else for f in dbutil buffer dbhelpers bignum signkey dbrandom queue atomicio compat fake-rfc2553 ltc_prng crypto_desc curve25519 ed25519 dbmalloc gensignkey gened25519 dss rsa ecc ecdsa common-session packet common-algo common-kex common-channel common-chansession termcodes listener process-packet common-runopts circbuffer list netio chachapoly gcm kex-x25519 kex-dh kex-ecdh dh_groups tcp-accept loginrec sshpty; do echo src/$f.c; done; ls src/cli-*.c src/svr-*.c | tr / _ | grep -v "$NOT" | sed 's/src_/src\//'; echo port/port.c; [ $N = sshd ] && echo port/server.c; find libtomcrypt/src -name '*.c' | grep -v "_tab.c\|ccm\|ocb\|eax\|/dsa/\|/rsa/\|/dh/\|pkcs\|katja\|yarrow\|rc4\|sober\|sprng\|test"; ls libtommath/*.c; fi ) | xargs -P 10 -I{} sh -c 'o=$(echo {} | tr / _ | sed s/.c$/.o/); case {} in libtomcrypt*) X=-DLTC_SOURCE;; *) X=;; esac; arm-none-eabi-gcc $CF $X -c {} -o $O/$o 2>> $O/err.$$'
[ $N = scp ] || arm-none-eabi-gcc $CF -Wno-error -c $R/Applications/netd/gethostbyname.c -o $O/gethostbyname.o 2>> $O/err.dns
cat "$O"/err.* 2>/dev/null | grep -A3 "error" && exit 1
CPU="-mcpu=cortex-m33 -mthumb -mfloat-abi=soft"
sh $R/Target/ld-relocs.sh $R/Library/libs/crt0_armm0.o $(ls "$O"/*.o | grep -v "$NOT") -o "$O/$N" \
	--gc-sections -u ssh_more_stack -L$R/Library/libs -lcarmm0 -pie -static -no-dynamic-linker -z max-page-size=4 \
	-L$(dirname $(arm-none-eabi-gcc $CPU -print-libgcc-file-name)) -lgcc -T $R/Library/elfexe32.ld --no-export-dynamic || exit 1
# The stack grows down into it, so nothing may come after it
arm-none-eabi-nm -n "$O/$N" | awk '/ ssh_more_stack$/ {f = 1; next} f && !/ (__bss_end|_DYNAMIC)$/ {print "after the stack: " $0; e = 1} END {exit e || !f}' || exit 1
arm-none-eabi-strip "$O/$N"; ls -l "$O/$N"
