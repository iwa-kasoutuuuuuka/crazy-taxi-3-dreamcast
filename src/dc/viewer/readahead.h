/* readahead.h - files are read ahead into main RAM by a thread of its own; every reader (fs_read) then finds them there without knowing about it.
 * It sits below the file system: -Wl,--wrap=cdrom_read_sectors_ex.  Anything that was not asked for goes to the drive as before.  docs/LOAD.md */
#ifndef CT3_READAHEAD_H
#define CT3_READAHEAD_H
#include <stdint.h>
/* CITY and DRIVER are given back piece by piece as they are read; KEEP, MENU and SCENE stay until ra_drop. SCENE does not wait for a quiet drive */
enum { RA_KEEP = 1, RA_CITY = 2, RA_DRIVER = 4, RA_MENU = 8, RA_SCENE = 16, RA_OLD = 32, RA_COMMON = 64, RA_LATE = 128, RA_PACKED = 256, RA_EASY = 512 };      /* COMMON: as CITY, but the same for all cities. With one of them: LATE = behind everything that is not; PACKED = a SCENE that may come out of start.lz (it is unpacked when it is used, 5 ms for 128 KB); EASY = the first to go when memory is short: nobody waits for it when it is read again */
#ifndef CT3_HOST
/* The fast start (gdrom.c): the drive works from diag_start() on, beside the video and the sound being set up. Whatever goes wrong there ends it, and the same start goes on in the old order */
void boot_begin(void);                                        /* ra_init(), the first time. X held: not fast at all */
void boot_slow(const char *why);                              /* from now on the old order */
int  boot_fast(void);                                         /* 1 = begun, not over, nothing went wrong */
int  boot_failed(void);                                       /* 1 = begun, not over, something went wrong */
int  boot_slowed(void);                                       /* 1 = this start is a slow one, also afterwards */
void boot_ready(void);                                        /* the drive has been initialised and the directory is there: the file system need not do it once more */
int  boot_fresh(void);                                        /* 1 = for this one time cdrom_reinit() has nothing to do */
void boot_end(void);                                          /* before the logo */
int  ra_drive(void *buf, int sector, int n, int mode);        /* gdrom.c: one command, tried again after an error */
enum { RA_PATIENCE = 700, RA_BRIEF = 100 };                    /* ms */
int  ra_drive_for(void *buf, int sector, int n, int mode, int ms);
void ra_slow(void);                                           /* gdrom.c: the drive has not begun yet. The thread no longer comes before the main thread */
void ra_init(void);                                           /* once, first thing after the start: reads the directory */
int  ra_want(const char *name, uint32_t off, uint32_t len, int tag);      /* "ac.wal"; len 0 = to the end. 0 = no such file. Calling it again costs nothing */
int  ra_ready(const char *name, uint32_t off, uint32_t len);  /* 1 = all of it is in RAM */
int  ra_coming(const char *name, uint32_t off, uint32_t len); /* 1 = some of it was asked for and is not in RAM yet */
int  ra_busy(void);                                           /* 1 = files are still to come and there is room for them */
void ra_drop(int tags);
int  ra_give(size_t need);                                      /* diag.c, when malloc of so many bytes fails: 1 = something was given back, try again */
int  ra_lost(void);                                             /* 1 = since the last call the list was given up after two errors in a row (lid open, bad disc) */
void *ra_claim(size_t n);                                       /* a piece on 32 bytes of the place for the large files of a city; what was read ahead into it moves away. NULL: too large, or everything as without this file */
int  ra_lend(void *p);                                          /* gives it back for reading ahead, 1 = p was one. Not free() */
void *ra_spare(size_t n, size_t left);                          /* memalign(32, n), but gives nothing back for it: NULL if no piece is that large or less than left bytes would stay free */
void ra_age(void);                                              /* SCENE becomes OLD: ra_want what is still needed, then ra_drop(RA_OLD) */
void ra_hurry(int on);                                        /* 1 = somebody waits for the files: the readers wait for the thread, so the drive goes through the list in one sweep */
void ra_hold(int on);                                         /* 1 = leave the drive alone (movies) */
void ra_eager(int on);                                        /* 1 = do not wait for a quiet drive (the gaps that a film leaves) */
uint32_t ra_mark(void);                                       /* everything asked for until now ... */
float ra_time(uint32_t mark);                                 /* ... will be there in so many seconds, by what the last commands took */
void ra_print(const char *when);
#else                                                           /* PC */
#include <malloc.h>
#define ra_init() ((void)0)
#define boot_fast() 0
#define boot_slowed() 0
#define boot_end() ((void)0)
#define ra_spare(n, left) memalign(32, n)
#define ra_claim(n) ((void)(n), NULL)
#define ra_lend(p) ((void)(p), 0)
static inline int ra_want(const char *n, uint32_t o, uint32_t l, int t) { (void)n; (void)o; (void)l; (void)t; return 0; }
#define ra_ready(n, o, l) 0
#define ra_busy() 0
#define ra_coming(n, o, l) 0
#define ra_drop(t) ((void)(t))
#define ra_age() ((void)0)
#define ra_lost() 0
#define ra_give(n) 0
#define ra_hurry(o) ((void)(o))
#define ra_hold(o) ((void)(o))
#define ra_eager(o) ((void)(o))
#define ra_print(w) ((void)(w))
#endif
#endif
