/* lwIP for the Wi-Fi kernel. All of its memory is fixed: the kernel has no heap. */
#ifndef LWIPOPTS_H
#define LWIPOPTS_H

#include <stdint.h>

#define NO_SYS 1
#define LWIP_SOCKET 0
#define LWIP_NETCONN 0
#define SYS_LIGHTWEIGHT_PROT 0	/* only the second core uses it */

#define MEM_LIBC_MALLOC 0
#define MEMP_MEM_MALLOC 0
#define MEM_ALIGNMENT 4
#define MEM_SIZE 12000		/* all that is to be sent */
#define PBUF_POOL_SIZE 12	/* all that came in and was not read yet */
#define MEMP_NUM_SYS_TIMEOUT (LWIP_NUM_SYS_TIMEOUT_INTERNAL + 2)

#define TCP_MSS 1460
#define TCP_WND (3 * TCP_MSS)
#define TCP_SND_BUF (4 * TCP_MSS)
#define TCP_SND_QUEUELEN 16
/* How often it looks if something has to be sent again: at each second one. The usual
   250 is a long time for who is typing over a bad link */
#define TCP_TMR_INTERVAL 100
#define MEMP_NUM_TCP_SEG 32
#define MEMP_NUM_TCP_PCB 12
#define MEMP_NUM_TCP_PCB_LISTEN 4
#define MEMP_NUM_UDP_PCB 11	/* 3 are for DHCP, DNS and the time */
#define MEMP_NUM_RAW_PCB 4
#define SO_REUSE 1
#define LWIP_TCP_KEEPALIVE 1
#define TCP_KEEPIDLE_DEFAULT 60000	/* so that a lost link does not last for ever */
#define TCP_KEEPINTVL_DEFAULT 10000
#define TCP_KEEPCNT_DEFAULT 6

#define LWIP_ARP 1
#define LWIP_ETHERNET 1
#define LWIP_ICMP 1
#define LWIP_RAW 1
#define LWIP_IPV4 1
#define LWIP_TCP 1
#define LWIP_UDP 1
#define LWIP_DNS 1
#define LWIP_DHCP 1
#define DHCP_DOES_ARP_CHECK 0
#define LWIP_DHCP_DOES_ACD_CHECK 0
#define LWIP_NETIF_HOSTNAME 1
#define LWIP_NETIF_STATUS_CALLBACK 0
#define LWIP_NETIF_LINK_CALLBACK 0
#define LWIP_NETIF_TX_SINGLE_PBUF 1
#define LWIP_STATS 0
#define LWIP_CHKSUM_ALGORITHM 3

/* The time */
#define SNTP_SERVER_DNS 1
#define SNTP_SERVER_ADDRESS "pool.ntp.org"
/* Ask at once, and again after 3, 6, 12 and 24 s: the usual 15 and 30 are too long
   to wait for when an answer gets lost */
#define SNTP_STARTUP_DELAY 0
#define SNTP_RECV_TIMEOUT 3000
#define SNTP_RETRY_TIMEOUT_MAX 24000
extern void wifi_set_time(uint32_t seconds);
#define SNTP_SET_SYSTEM_TIME(s) wifi_set_time(s)

#endif
