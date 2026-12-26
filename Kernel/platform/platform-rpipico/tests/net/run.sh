#!/bin/sh
# Test sockets on this computer: the kernel's socket calls and devnet.c in one
# thread, netcore.c and the real lwIP in another, as on the two processors.
# They talk to each other through lwIP's loopback. Needs gcc -m32, and a build
# (for lwIP, in build/_deps).
cd "$(dirname "$0")" || exit 2
P=$PWD/../..; K=$P/../..; L=$P/build/_deps/pico_sdk-src/lib/lwip/src
W=$(mktemp -d) || exit 2
trap 'rm -rf "$W"' EXIT
sed "/PRIMASK\|cpsi/d; s/uint32_t ps;/uint32_t ps = 0;/" "$K/cpu-armm0/cpu.h" > "$W/cpu.h"
C="${CC:-gcc} -m32 -funsigned-char -g -O1 -fno-stack-protector -no-pie -fno-pic -DNET_TEST ${SAN--fsanitize=address,undefined -fno-sanitize=alignment}"
mkdir "$W/arch" "$W/lw" "$W/k"
cp cc.h "$W/arch/cc.h"
# lwIP and our half with it
( cd "$W/lw" && $C -Wall -Wextra -Wno-unused-parameter -Wno-address -Wno-type-limits -Wno-format \
	-I"$P/tests/net" -I"$W" -I"$P" -I"$L/include" -c "$P/netcore.c" "$P/tests/net/core1.c" \
	$L/core/init.c $L/core/def.c $L/core/inet_chksum.c $L/core/ip.c $L/core/mem.c $L/core/memp.c \
	$L/core/netif.c $L/core/pbuf.c $L/core/raw.c $L/core/tcp.c $L/core/tcp_in.c $L/core/tcp_out.c \
	$L/core/timeouts.c $L/core/udp.c $L/core/dns.c $L/core/ipv4/dhcp.c $L/core/ipv4/etharp.c \
	$L/core/ipv4/icmp.c $L/core/ipv4/ip4.c $L/core/ipv4/ip4_addr.c $L/core/ipv4/ip4_frag.c $L/core/ipv4/acd.c \
	$L/netif/ethernet.c ) || exit 2
( cd "$W/k" && $C -w -fno-builtin -DTOTALMEM=340 -DPICO_RP2350=1 -DCONFIG_WIFI -include "$P/tests/net/sdk.h" \
	-I"$W" -I"$P" -I"$K/include" -I"$K/cpu-armm0" -I"$K/platform" -c "$P/devnet.c" "$P/tests/net/net.c" \
	"$K/network.c" "$K/syscall_net.c" "$K/usermem.c" ) || exit 2
$C -o "$W/net" "$W"/lw/*.o "$W"/k/*.o -lpthread || exit 2
[ -n "$KEEP" ] && cp "$W/net" "$KEEP"
# A few seeds at once
for seed in $(seq 1 ${SEEDS:-6}); do
	timeout "${TIME:-50}" "$W/net" "${STEPS:-4000}" $seed > "$W/out$seed" 2>&1 || { echo "seed $seed:"; tail -n 20 "$W/out$seed"; touch "$W/bad"; } &
done
wait
[ -e "$W/bad" ] && exit 1
tail -n 1 "$W/out1"
