/* Parts of the kernel that the test does not get to */
#define NONE(f) int f() { return 0; }
NONE(chksigs)
NONE(pagemap_mem_used)
NONE(plt_canswapon)
NONE(plt_monitor)
NONE(plt_reboot)
NONE(ssig)
NONE(swapmap_init)
NONE(tty_post)
void no_file(int inodes) { (void)inodes; }
