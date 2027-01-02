#ifndef SPLASH_H
#define SPLASH_H
#include <stdbool.h>

extern bool splash_no_rc;	/* F2 at the start: init leaves out /etc/rc */
void splash_show(void);		/* the picture with the name */
void splash_wait(void);		/* until it was there long enough. Looks for F2 */

#endif
