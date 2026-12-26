#define MAXNAME		2048

#define	NAMELEN		32	/* 31 usable */

struct name {
	char name[NAMELEN];
	uint16_t id;
	struct name *next;
};
