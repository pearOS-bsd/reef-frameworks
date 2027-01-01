/* SPDX-License-Identifier: BSD-2-Clause
 * libobjc.R.dylib: what Reef's frameworks import from libobjc and ours (Apple's objc4) lacks, and the block classes.
 *
 * 1. `_reefTraceRetainsOf`, `_reefTraceRetainsOfPrefix`: debugging hooks of Reef's libobjc (retain tracing for a class name or a prefix);
 *    here they do nothing.
 * 2. The Objective-C classes of blocks.  On the Mac `NSBlock`, `__NSStackBlock__`, `__NSMallocBlock__` and `__NSGlobalBlock__` make a block
 *    answer `copy`, `retain`, `release` ...; the block's isa is the address of `_NSConcreteStackBlock` & co. (arrays of libsystem_blocks), so
 *    that memory must hold the class.  Reef's libobjc does it in `_setUpBlockClasses`.  Without it Foundation sends a message to a block
 *    (`[dictionary keyEnumerator]` is made of one) and objc_msgSend dies on the empty cache of the array.  Here: make real classes with the
 *    runtime SPI objc_initializeClassPair on the memory of the arrays themselves, then objc_registerClassPair.
 *    A CoreFoundation that defines NSBlock itself gets the three subclasses only (making NSBlock again answers nil).
 * The library re-exports /usr/lib/libobjc.A.dylib. */
typedef unsigned long size_t;
typedef struct objc_class *Class;
typedef struct objc_object *id;
typedef struct objc_selector *SEL;
typedef id (*IMP)(id, SEL, ...);
extern Class objc_getClass(const char *);
extern void objc_registerClassPair(Class);
extern int class_addMethod(Class, SEL, IMP, const char *);
extern SEL sel_registerName(const char *);
extern id _objc_rootAutorelease(id);
extern void *_Block_copy(const void *);
extern void _Block_release(const void *);
extern void *_NSConcreteStackBlock[], *_NSConcreteMallocBlock[], *_NSConcreteGlobalBlock[];

#define PEAR_EXPORT __attribute__((visibility("default")))
PEAR_EXPORT void _reefTraceRetainsOf(const char *className) { (void)className; }
PEAR_EXPORT void _reefTraceRetainsOfPrefix(const char *prefix) { (void)prefix; }

static id blk_copy(id self, SEL _cmd, ...) { (void)_cmd; return (id)_Block_copy(self); }
static id blk_self(id self, SEL _cmd, ...) { (void)_cmd; return self; }
static void blk_nothing(id self, SEL _cmd, ...) { (void)self; (void)_cmd; }
static unsigned long blk_one(id self, SEL _cmd) { (void)self; (void)_cmd; return 1; }
static void blk_release(id self, SEL _cmd) { (void)_cmd; _Block_release(self); }
static id blk_autorelease(id self, SEL _cmd) { (void)_cmd; return _objc_rootAutorelease(self); }
static unsigned long blk_count(id self, SEL _cmd) { (void)_cmd; return (*(unsigned *)((char *)self + 8) >> 1) & 0x7fff; }

/* class memory: the arrays of libsystem_blocks are the classes (so the runtime knows them: objc_registerClassPair adds the address to its
 * table of known classes; on the Mac they lie in the dyld cache, which objc treats as known); the metaclasses are ours */
extern Class objc_initializeClassPair(Class, const char *, Class, Class);
static void *metas[4][8] __attribute__((aligned(64)));
static Class make(Class super, const char *name, void **where, void **meta)
{
	Class c = objc_initializeClassPair(super, name, (Class)where, (Class)meta);
	return c;
}
static void add(Class c, const char *sel, void *imp, const char *types) { class_addMethod(c, sel_registerName(sel), (IMP)imp, types); }

__attribute__((constructor)) static void set_up_block_classes(void)
{
	static void *block_array[32] __attribute__((aligned(64)));
	Class nsobject = objc_getClass("NSObject"), block, stack, malloc_, global;
	if (!nsobject || objc_getClass("__NSStackBlock__")) return;
	Class theirs = objc_getClass("NSBlock");
	block = theirs ? theirs : make(nsobject, "NSBlock", block_array, metas[0]);
	add(block, "copy", blk_copy, "@@:");
	add(block, "copyWithZone:", blk_copy, "@@:^{_NSZone=}");
	add(block, "retain", blk_self, "@@:");
	add(block, "release", blk_nothing, "v@:");
	add(block, "autorelease", blk_self, "@@:");
	add(block, "retainCount", blk_one, "Q@:");
	if (!theirs) objc_registerClassPair(block);
	stack = make(block, "__NSStackBlock__", _NSConcreteStackBlock, metas[1]);
	global = make(block, "__NSGlobalBlock__", _NSConcreteGlobalBlock, metas[2]);
	malloc_ = make(block, "__NSMallocBlock__", _NSConcreteMallocBlock, metas[3]);
	add(malloc_, "retain", blk_copy, "@@:");
	add(malloc_, "release", blk_release, "v@:");
	add(malloc_, "autorelease", blk_autorelease, "@@:");
	add(malloc_, "retainCount", blk_count, "Q@:");
	objc_registerClassPair(stack);
	objc_registerClassPair(global);
	objc_registerClassPair(malloc_);
}
