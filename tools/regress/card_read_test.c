#include <kos.h>
#include <dc/vmufs.h>
#include <dc/vmu_pkg.h>
#include <dc/maple/vmu.h>
#include <time.h>
#include "progress.h"
#ifndef SAVE_PLACES
#define P5 1
#endif
#if NEWV
#define INS(t,n,r,l) save_insert(t,n,r,l)
#else
#define INS(t,n,r,l) save_insert(t,r,l)
#endif
static uint8_t mem[256][512]; static int plug=1; static maple_device_t M={{2}};
long nw, off_at=-1; int rskip; int rfail_blk=-1, rfail_n=0;       /* power off before block write number off_at; the next rfail_n reads of a block fail */
maple_device_t *maple_enum_dev(int p,int u){ return p==0&&u==1&&plug?&M:NULL; }
int vmu_block_read(maple_device_t*m,uint16_t b,uint8_t*o){ if(!plug)return -1; if(b==rfail_blk&&rfail_n&&!(rskip>0&&rskip--)){ if(rfail_n>0)rfail_n--; return -1;} memcpy(o,mem[b&255],512); return 0; }
int vmu_block_write(maple_device_t*m,uint16_t b,const uint8_t*i){ if(!plug)return -1; if(nw++==off_at){plug=0;return -1;} memcpy(mem[b&255],i,512); return 0; }
int vmu_pkg_build(vmu_pkg_t *s, uint8_t **d, int *k) { *k = (640 + s->data_len + 511) & ~511; *d = calloc(1, *k); memcpy(*d + 640, s->data, s->data_len); return 0; }
void *thd_create(bool d, void*(*f)(void*),void*a){ pthread_t t; (void)d; pthread_create(&t,0,f,a); return (void*)1; }
void thd_sleep(int ms){ usleep(ms*20); }
static void format(void){save_vmu_check=NULL; rskip=0;  memset(mem,0,sizeof mem); vmu_root_t*r=(void*)mem[255]; uint16_t*f=(void*)mem[254]; memset(r->magic,0x55,16); r->fat_loc=254;r->fat_size=1;r->dir_loc=253;r->dir_size=13;r->blk_cnt=200; for(int i=0;i<256;i++)f[i]=0xfffc; for(int i=241;i<254;i++)f[i]=i==241?0xfffa:i-1; f[254]=f[255]=0xfffa; plug=1;off_at=-1;nw=0;rfail_n=0;rfail_blk=-1; }
static int freeb(void){ return vmufs_free_blocks(&M); }
static void filler(const char*n,int bl){ uint8_t*b=calloc(bl,512); int r=vmufs_write(&M,n,b,bl*512,1); if(r)printf("filler %d\n",r); free(b); }
static void earn(int c){ ProgResult r; prog_arcade(0,0,c,0,0,&r); }
static void run(int n){ while(n--){prog_step(); usleep(30);} }
static void boot(void){ prog_stop(); prog_start(); for(int i=0;i<20000&&prog_state()==PROG_LOADING;i++)run(1); run(5); }
static void settle(void){ for(int i=0;i<4000&&(prog_busy()||(prog_dirty()&&prog_state()!=PROG_FULL&&prog_state()!=PROG_IO)||i<5);i++)run(1); }
static vmu_dir_t *ent(const char*n){ for(int b=253;b>240;b--)for(int i=0;i<16;i++){vmu_dir_t*d=(vmu_dir_t*)mem[b]+i; if(d->filetype&&!strncmp(d->filename,n,12))return d;} return 0; }
static uint16_t pal[16]; static uint8_t ico[512];
static SaveVmu st(int cents,SaveData*d){ SaveRec r={cents,20261224,1,0}; INS(d->arcade[0][0],SAVE_PLACES,&r,0); return save_vmu_store(0,1,d,pal,ico); }
#if NEWV
static void big(SaveData*d){ for(int i=0;i<150;i++)(&d->arcade[0][0][0])[i]=(SaveRec){0x7fffffff-(i*7919%10)*3,(2000+(i*37)%128)*10000+101+i%28,1,1}; for(int i=0;i<125;i++)(&d->crazy[0][0])[i]=(SaveRec){0xffffff-(i*31%7),(2000+(i*53)%128)*10000+1201,2,2}; }
#endif
static const char *NM[]={"OK","NOCARD","NONE","BROKEN","NEWER","FULL","IO","CHANGED"};
int main(void){ SaveData d; setvbuf(stdout,0,_IONBF,0);
 for(int at=0;at<2;at++){ format(); save_default(&d); st(1000,&d); st(2000,&d); vmu_dir_t*b=ent("CT3_SAVE.B"); if(at){rfail_blk=b->firstblk;rfail_n=1;} boot(); printf("boot: state %d best %d serial %u\n",prog_state(),(int)prog_data()->arcade[0][0][0].value,(unsigned)prog_data()->serial); if(!at){rfail_blk=b->firstblk;rfail_n=1;} earn(3000); settle(); run(500); printf("  newest file unreadable once %s: after the next record state %d dirty %d \"%s\"\n",at?"at boot":"at the save",prog_state(),prog_dirty(),prog_notice()?prog_notice():"-"); prog_stop(); } }
