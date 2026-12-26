#ifndef DEVNET_H
#define DEVNET_H
#ifdef CONFIG_WIFI
/* From the timer interrupt: wake what waits for the network */
extern void devnet_tick(void);
/* One line of netstat: fills a struct net_line. ENOENT after the last */
extern int devnet_line(char *data);
/* Wait for files, terminals and sockets: a struct wait_for */
extern int devnet_wait(char *data);
#endif
#endif
