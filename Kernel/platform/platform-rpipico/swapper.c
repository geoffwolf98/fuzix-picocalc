#include <kernel.h>
#include <kdata.h>
#include <printf.h>
#include <exec.h>
#include "config.h"
#include "globals.h"
#include "psram.h"
#include "ramdisk.h"
#include "trace.h"
#include "pcm.h"

#undef DEBUG

/* A special swap and pagemap implementation for the Raspberry Pi Pico. Available
 * memory is divided into 4kB chunks; processes can occupy any number of these (up
 * to 64kB). When a process is switched in, memory is rearranged by swapping chunks
 * until the running process is at the bottom of memory in the right order.
 *
 * p->p_page is 0 if swapped out, 1 is swapped in.
 */

#define BLOCKSIZE 4096
/* What the network has can be added, if Wi-Fi stays off: see pagemap_more() */
#define MORE_BLOCKS 12
#define MOST_BLOCKS (USERMEM / BLOCKSIZE + MORE_BLOCKS)
static uint8_t num_blocks = USERMEM / BLOCKSIZE;

/* Block 0 starts with udata, which has 64 bit members. The memory protection counts
 * in 32 bytes. */
uint8_t progbase[USERMEM] __attribute__((aligned(32)));

struct mapentry
{
    uint8_t slot;
    uint8_t block;
};
static struct mapentry allocation_map[MOST_BLOCKS];

/* Swap in the PSRAM, if there is one: 4800kB, shared by all. A program can grow to
 * all of the memory there, past the 64kB that it starts in. The rest of the PSRAM is the RAM
 * disk. The sum tells if a block comes back changed.
 *
 * All that the programs have, in memory or not, must fit in there (see room_for).
 * Then what is in the way can always go out, or a program could not come back. */
#define SWAP_PSRAM 0xfffe
#define POOL_BLOCKS 1200
static struct
{
    uint8_t slot;       /* whose it is, 0xff if free */
    uint8_t block;
    uint16_t sum;
} pool[POOL_BLOCKS];
static uint16_t pool_used;

/* On a disk there is only room for 64kB */
#define DISK_BLOCKS (65536 / BLOCKSIZE)

static int most_blocks(void)
{
    if (swap_dev == 0xffff)
        return num_blocks;
    return swap_dev == SWAP_PSRAM ? num_blocks : DISK_BLOCKS;
}

static uint16_t short_sum(uint32_t sum)
{
    return sum ^ (sum >> 16);
}

static void pool_free(int i)
{
    pool[i].slot = 0xff;
    pool_used--;
    sysinfo.swapusedk -= BLOCKSIZE / 1024;
}

void psram_swap_init(void)
{
    /* No program is there yet */
    uint32_t* buf = (uint32_t*)(progbase + USERMEM - 2*BLOCKSIZE);
    uint32_t size = psram_init(buf) * 1024;
    if (!size)
        return;
    memset(pool, 0xff, sizeof(pool));
    sysinfo.swapk += POOL_BLOCKS * (BLOCKSIZE / 1024);
    swap_dev = SWAP_PSRAM;
    /* The rest is a disk */
    ramdisk_init(POOL_BLOCKS * BLOCKSIZE, size - POOL_BLOCKS * BLOCKSIZE, buf);
}

static void block_out(uint16_t map, int i, void* p)
{
    swapwrite(SWAPDEV, map*SWAP_SIZE + (i*(BLOCKSIZE>>BLKSHIFT)),
        BLOCKSIZE, (uaddr_t)p, 1);
}

static void block_in(uint16_t map, int i, void* p)
{
    swapread(SWAPDEV, map*SWAP_SIZE + (i*(BLOCKSIZE>>BLKSHIFT)),
        BLOCKSIZE, (uaddr_t)p, 1);
}

static void pool_in(int i, void* p)
{
    for (int tries=0; tries<8; tries++)
    {
        if (short_sum(psram_read(i * BLOCKSIZE, p, BLOCKSIZE)) == pool[i].sum)
            return;
        kprintf("PSRAM: bad block %d, again\n", i);
    }
    panic("PSRAM");
}

static uint8_t get_slot(ptptr p)
{
	uint8_t slot = p - ptab;
    if (slot >= PTABSIZE)
        panic("bad ptab");
    return slot;
}

static uaddr_t get_proc_size(ptptr p)
{
    if (!p)
        return 0;
    /* init is initially created with a p_top of 0, but it actually needs 512 bytes. */
    if (!p->p_top)
        udata.u_top = p->p_top = PROGLOAD + 512;
    return p->p_top - PROGBASE;
}

static int get_proc_size_blocks(ptptr p)
{
    return (uaddr_t)alignup(get_proc_size(p), BLOCKSIZE) / BLOCKSIZE;
}

static struct mapentry* find_block(uint8_t slot, uint8_t block)
{
    for (int i=0; i<num_blocks; i++)
    {
        struct mapentry* b = &allocation_map[i];
        if ((b->slot == slot) && (b->block == block))
            return b;
    }

    return NULL;
}

/* Would all of it still fit in the swap space with this many blocks more? */
static bool room_for(int more)
{
    if (swap_dev != SWAP_PSRAM)
        return true;
    for (int i=0; i<num_blocks; i++)
        if (allocation_map[i].slot != 0xff)
            more++;
    /* 128kB are for root, who may have to stop the others */
    if (udata.u_euid)
        more += 32;
    return pool_used + more <= POOL_BLOCKS;
}

/* On a disk each program has a place of its own. There must be one for all of them, with
 * the new one: then what is in the way can always go out, as above. */
static bool place_for_one(void)
{
    extern uint_fast8_t swapptr;    /* the free ones, in swap.c */
    int in = 0;

    if (swap_dev == SWAP_PSRAM || swap_dev == 0xffff)
        return true;
    for (int i=0; i<num_blocks; i++)
        if (allocation_map[i].block == 0)
            in++;
    return in < swapptr;
}

static struct mapentry* find_free_block(ptptr p)
{
    for (;;)
    {
        struct mapentry* b = find_block(0xff, 0xff); /* find a free block */
        if (b)
            return b;

        #ifdef DEBUG
            kprintf("alloc failed, finding a process to swap out");
        #endif
        if (!swapneeded(p, true))
        {
            kprintf("warning: out of memory\n");
            return NULL;
        }
    }
}

#ifdef DEBUG
    static void debug_blocks(void)
    {
        kprintf("current process size %p bytes %d blocks; isp %d rel\n",
            get_proc_size(udata.u_ptab), get_proc_size_blocks(udata.u_ptab),
            udata.u_isp - PROGBASE);
        for (int i=0; i<num_blocks; i++)
        {
            const struct mapentry* b = &allocation_map[i];
            void* p = (void*)PROGBASE + i*BLOCKSIZE;
            if (b->block != 0xff)
                kprintf("#%d: slot %d block %d/%d %p\n",
                        i, b->slot,
                        b->block,
                        get_proc_size_blocks(&ptab[b->slot]),
                        p);
        }
    }
#endif

void pagemap_free(ptptr p)
{
    #ifdef DEBUG
        kprintf("free %d\n", get_slot(p));
    #endif
    int slot = get_slot(p);
    for (int i=0; i<num_blocks; i++)
    {
        struct mapentry* b = &allocation_map[i];
        if (b->slot == slot)
        {
            #ifdef DEBUG
                kprintf("free slot #%d\n", i);
            #endif
            b->slot = b->block = 0xff;
        }
    }

	p->p_page = 0;
}

int pagemap_alloc(ptptr p)
{
	if (p == udata.u_ptab)
		return 0;

    int blocks = get_proc_size_blocks(p);
    int slot = get_slot(p);
    #ifdef DEBUG
        kprintf("alloc %d, %d blocks\n", get_slot(p), blocks);
        debug_blocks();
    #endif

    if (!room_for(blocks) || !place_for_one())
        return ENOMEM;
    for (int i=0; i<blocks; i++)
    {
        struct mapentry* b = find_free_block(p);
        if (!b)
        {
            /* Give back what it has, or the next process with this slot gets it twice */
            pagemap_free(p);
            return ENOMEM;
        }
        b->slot = slot;
        b->block = i;
    }

	p->p_page = 1;
    p->p_size = blocks*BLOCKSIZE / 1024;
    #ifdef DEBUG
        kprintf("done alloc\n");
        debug_blocks();
    #endif
	return 0;
}

/* size does *not* include udata */
int pagemap_realloc(struct exec *hdr, usize_t size)
{
    struct p_tab* p = udata.u_ptab;

    uaddr_t oldblocks = get_proc_size_blocks(p);
    int blocks = (int)alignup(size + UDATA_SIZE, BLOCKSIZE) / BLOCKSIZE;
    int slot = get_slot(p);
    if (blocks > most_blocks())
        return ENOMEM;
    if (blocks > oldblocks && !room_for(blocks - oldblocks))
        return ENOMEM;
    #ifdef DEBUG
        kprintf("realloc %d from %d to %d blocks\n", get_slot(udata.u_ptab), oldblocks, blocks);
    #endif
    if (blocks < oldblocks)
    {
        #ifdef DEBUG
            kprintf("shrinking process\n");
        #endif
        for (int i=blocks; i<oldblocks; i++)
        {
            struct mapentry* b = find_block(slot, i);
            b->slot = b->block = 0xff;
        }
    }
    else if (blocks > oldblocks)
    {
        #ifdef DEBUG
            kprintf("growing process\n");
        #endif
        for (int i=oldblocks; i<blocks; i++)
        {
            struct mapentry* b = find_free_block(p);
            if (!b)
            {
                while (--i >= (int)oldblocks)
                {
                    b = find_block(slot, i);
                    b->slot = b->block = 0xff;
                }
                return ENOMEM;
            }
            b->slot = slot;
            b->block = i;
        }
    }

    udata.u_top = p->p_top = PROGBASE + blocks*BLOCKSIZE;
    p->p_size = blocks*BLOCKSIZE / 1024;
    #ifdef DEBUG
        debug_blocks();
    #endif
    contextswitch(p);
	return 0;
}

usize_t pagemap_mem_used(void)
{
    usize_t count = 0;
    for (int i=0; i<num_blocks; i++)
    {
        struct mapentry* b = &allocation_map[i];
        if (b->slot != 0xff)
            count++;
    }
    return count * (BLOCKSIZE/1024);
}

void pagemap_init(void)
{
    #ifdef DEBUG
        kprintf("%d blocks of memory\n", num_blocks);
    #endif
    memset(allocation_map, 0xff, sizeof(allocation_map));
	udata.u_ptab = NULL;
}

/* The memory behind that of the programs, which the network would use (see
 * ld/section_copy_to_ram_data.incl), is theirs from now on */
void pagemap_more(void)
{
    extern uint8_t __net_memory_end[];
    int blocks = (__net_memory_end - progbase) / BLOCKSIZE;

    if (blocks > MOST_BLOCKS)
        blocks = MOST_BLOCKS;
    num_blocks = blocks;
    ramtop = PROGBASE + blocks*BLOCKSIZE;
    procmem = blocks * (BLOCKSIZE / 1024);
}

/* The last blocks of the memory, for the kernel. NULL if a program needs them, or if
 * nothing can go out. The rest of the system then sees less memory. */
uint8_t *pagemap_borrow(int blocks)
{
    int limit = num_blocks - blocks;

    for (ptptr p=ptab; p<ptab_end; p++)
        if (p->p_status != P_EMPTY && p->p_status != P_ZOMBIE && get_proc_size_blocks(p) > limit)
            return NULL;
    for (int i=limit; i<num_blocks; i++)
    {
        while (allocation_map[i].slot != 0xff)
        {
            int to = 0;
            while (to < limit && allocation_map[to].slot != 0xff)
                to++;
            if (to < limit)
            {
                memcpy((void*)PROGBASE + to*BLOCKSIZE, (void*)PROGBASE + i*BLOCKSIZE, BLOCKSIZE);
                allocation_map[to] = allocation_map[i];
                allocation_map[i].slot = allocation_map[i].block = 0xff;
            }
            else if (!swapneeded(udata.u_ptab, true))
                return NULL;
        }
    }
    num_blocks = limit;
    ramtop = PROGBASE + limit*BLOCKSIZE;
    procmem = limit * (BLOCKSIZE / 1024);
    return (uint8_t*)PROGBASE + limit*BLOCKSIZE;
}

void pagemap_return(int blocks)
{
    for (int i=num_blocks; i<num_blocks + blocks; i++)
        allocation_map[i].slot = allocation_map[i].block = 0xff;
    num_blocks += blocks;
    ramtop = PROGBASE + num_blocks*BLOCKSIZE;
    procmem = num_blocks * (BLOCKSIZE / 1024);
}

void contextswitch(ptptr p)
{
    #ifdef DEBUG
        kprintf("context switch from %d to %d\n", get_slot(udata.u_ptab), get_slot(p));
    #endif

    if (!p->p_page)
        swapin(p, p->p_page2);

    int slot = get_slot(p);
    int blocks = get_proc_size_blocks(p);
    for (int i=0; i<blocks; i++)
    {
        struct mapentry* b1 = &allocation_map[i];
        int i1 = b1 - allocation_map;
        void* p1 = (void*)PROGBASE + i1*BLOCKSIZE;
        if ((b1->slot != slot) || (b1->block != i))
        {
            struct mapentry* b2 = find_block(slot, i);
            if (!b2)
                panic("missing block");
            int i2 = b2 - allocation_map;
            void* p2 = (void*)PROGBASE + i2*BLOCKSIZE;
            if (b1->slot == 0xff)
            {
                #ifdef DEBUG
                    kprintf("copy #%d to #%d\n", i2, i1);
                #endif
                memcpy(p1, p2, BLOCKSIZE);
            }
            else
            {
                #ifdef DEBUG
                    kprintf("swap #%d and #%d\n", i1, i2);
                #endif
                swap_blocks(p1, p2, BLOCKSIZE);
            }

            struct mapentry t = *b1;
            *b1 = *b2;
            *b2 = t;
        }
    }

    #ifdef DEBUG
        debug_blocks();
    #endif
}

/* Copy the current process into a new child slot, and context switch so it's live. */
void clonecurrentprocess(ptptr p)
{
    #ifdef DEBUG
        kprintf("clone %d to slot %d\n", get_slot(udata.u_ptab), get_slot(p));
        if (p->p_top != udata.u_ptab->p_top)
            panic("mismatched sizes");
    #endif
    int srcslot = get_slot(udata.u_ptab);
    int destslot = get_slot(p);
    int blocks = get_proc_size_blocks(p);
    for (int i=0; i<blocks; i++)
    {
        struct mapentry* b1 = find_block(srcslot, i);
        struct mapentry* b2 = find_block(destslot, i);
        if (!b1 || !b2)
            panic("missing block");
        int i1 = b1 - allocation_map;
        int i2 = b2 - allocation_map;
        void* p1 = (void*)PROGBASE + i1*BLOCKSIZE;
        void* p2 = (void*)PROGBASE + i2*BLOCKSIZE;
        #ifdef DEBUG
            kprintf("copy #%d to #%d (%p to %p)\n", i1, i2, p1, p2);
        #endif
        memcpy(p2, p1, BLOCKSIZE);

        struct mapentry t = *b1;
        *b1 = *b2;
        *b2 = t;
    }
    #ifdef DEBUG
        kprintf("end clone\n");
    #endif
}

/* Its first block starts with it, and the program's own memory follows. All of what is
 * asked for has to be in one block. Of who is on a disk we do not know */
int peek_udata(ptptr p, uint32_t at, uint32_t *to, uint32_t bytes)
{
    int slot = get_slot(p);
    int block = at / BLOCKSIZE;
    struct mapentry* b = find_block(slot, block);

    at %= BLOCKSIZE;

    if (b)
    {
        memcpy(to, (void*)PROGBASE + (b - allocation_map)*BLOCKSIZE + at, bytes);
        return 0;
    }
    if (swap_dev == SWAP_PSRAM)
        for (int i=0; i<POOL_BLOCKS; i++)
            if (pool[i].slot == slot && pool[i].block == block)
            {
                psram_read(i * BLOCKSIZE + at, to, bytes);
                return 0;
            }
    return -1;
}

uint_fast8_t plt_canswapon(uint16_t devno)
{
    /* Only allow swapping to hd devices. */
    return (devno >> 8) == 0;
}

static int pool_out(int slot, int blocks)
{
    int at = 0;

    if (pool_used + blocks > POOL_BLOCKS)
        return ENOMEM;
    for (int i=0; i<blocks; i++)
    {
        struct mapentry* b = find_block(slot, i);
        while (pool[at].slot != 0xff)
            at++;
        pool[at].sum = short_sum(psram_write(at * BLOCKSIZE,
            (void*)(PROGBASE + (b - allocation_map)*BLOCKSIZE), BLOCKSIZE));
        pool[at].slot = slot;
        pool[at].block = i;
        pool_used++;
        sysinfo.swapusedk += BLOCKSIZE / 1024;
        b->slot = b->block = 0xff;
    }
    return 0;
}

int swapout(ptptr p)
{
#ifdef DEBUG
	kprintf("swapping out %d (%d)\n", get_slot(p), p->p_pid);
#endif

	uint16_t page = p->p_page;
	if (!page)
		panic(PANIC_ALREADYSWAP);
    if (SWAPDEV == 0xffff)
        return ENOMEM;

    if (get_proc_size_blocks(p) > most_blocks())
        return ENOMEM;

    if (swap_dev == SWAP_PSRAM)
    {
        if (pool_out(get_slot(p), get_proc_size_blocks(p)))
            return ENOMEM;
        p->p_page = 0;
        return 0;
    }

	/* Are we out of swap ? */
	int16_t map = swapmap_alloc();
	if (map == -1)
		return ENOMEM;

    int slot = get_slot(p);
    int blocks = get_proc_size_blocks(p);
    for (int i=0; i<blocks; i++)
    {
        struct mapentry* b = find_block(slot, i);
        int blockindex = b - allocation_map;
        void* p = (void*)PROGBASE + blockindex*BLOCKSIZE;

        block_out(map, i, p);

        b->slot = b->block = 0xff;
    }

	p->p_page = 0;
	p->p_page2 = map;
	return 0;
}

/*
 * Swap ourself in: must be on the swap stack when we do this
 */
void swapin(ptptr p, uint16_t map)
{
    /* What was running. Its udata may be overwritten below. */
    ptptr last = udata.u_ptab;

    int slot = get_slot(p);
    int blocks = get_proc_size_blocks(p);
    int at = -1;
    for (int i=0; i<blocks; i++)
    {
        struct mapentry* b;
        int block = i;
        if (swap_dev == SWAP_PSRAM)
        {
            /* In the order in which they are there */
            do
            {
                if (++at == POOL_BLOCKS)
                    panic("lost in swap");
            } while (pool[at].slot != slot);
            block = pool[at].block;
        }
        while (!(b = find_block(0xff, 0xff)))
        {
            if (swapneeded(p, true))
                continue;
            /* All the others are out. We are on the swapper stack, so what was
               running until now can go too */
            if (last == p || !last->p_page || swapout(last))
                panic("no memory to swap in");
        }
        int blockindex = b - allocation_map;
        void* p = (void*)PROGBASE + blockindex*BLOCKSIZE;

        if (swap_dev == SWAP_PSRAM)
        {
            pool_in(at, p);
            pool_free(at);
        }
        else
            block_in(map, i, p);

        b->slot = slot;
        b->block = block;
    }

    p->p_page = 1;
    p->p_page2 = 0;
    if (swap_dev != SWAP_PSRAM)
        swapmap_add(map); /* its place is free again */
}

arg_t brk_extend(uaddr_t addr)
{
    if (addr < PROGBASE)
        return EINVAL;
    if (addr >= brk_limit()) {
        /* Claim more memory for this process. */
        if (pagemap_realloc(NULL, addr - PROGBASE))
		{
			kprintf("%d: out of memory by %d\n", udata.u_ptab->p_pid,
				addr - brk_limit());
            return ENOMEM;
		}
        return 0;
    }
    return 0;
}

// vim: ts=4 sw=4 et

