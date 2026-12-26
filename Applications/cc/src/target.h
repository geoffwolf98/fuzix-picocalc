#define TARGET_MAX_INT		2147483647UL
#define TARGET_MAX_LONG		2147483647UL	/* and a double persenne prime too */
#define TARGET_MAX_UINT		4294967295UL
#define TARGET_MAX_PTR		TARGET_MAX_UINT

#define TARGET_CHAR_MASK	0x00FFU
#define TARGET_SHORT_MASK	0xFFFFU
#define TARGET_LONG_MASK	0xFFFFFFFFUL

extern unsigned target_ptr;
extern unsigned target_sizeof(unsigned t);
extern unsigned target_alignof(unsigned t, unsigned storage);
extern unsigned type_alignof(unsigned t);
extern unsigned target_argsize(unsigned t);
extern unsigned target_ptr_arith(unsigned t);
extern unsigned target_scale_ptr(unsigned t, unsigned scale);
extern unsigned target_ptroff_to_byte(unsigned t);
extern struct node *target_struct_ref(struct node *n, unsigned type, unsigned off);
extern unsigned target_remove_cast(struct node *l, struct node *r);
extern unsigned target_type_remap(unsigned t);
extern unsigned target_register(unsigned t, unsigned s);
extern void target_reginit(void);

/* An int is the same as a long */
#define CINT	CLONG
#define UINT	ULONG

#define TARGET_CHAR_UNSIGNED
