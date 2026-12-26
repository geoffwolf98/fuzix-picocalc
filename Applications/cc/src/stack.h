/* There is no memory protection, so what calls itself has to look whether there
   is stack left. This is 1 if not. */
#ifdef CC_DEVICE
extern unsigned stack_low(void);
#else
#define stack_low()	0
#endif
