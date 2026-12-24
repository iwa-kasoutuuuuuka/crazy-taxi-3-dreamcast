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
static long nr,swap_at=-1; static uint8_t mem2[256][512]; static void sw(void){ static uint8_t t[256][512]; memcpy(t,mem,sizeof t); memcpy(mem,mem2,sizeof t); memcpy(mem2,t,sizeof t); }
int vmu_block_read(maple_device_t*m,uint16_t b,uint8_t*o){ if(nr++==swap_at)sw();  if(!plug)return -1; if(b==rfail_blk&&rfail_n&&!(rskip>0&&rskip--)){ if(rfail_n>0)rfail_n--; return -1;} memcpy(o,mem[b&255],512); return 0; }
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

static int whole(const char*n,int bl,int v){ void*b;int l; if(vmufs_read(&M,n,&b,&l))return 0; int ok=l==bl*512; for(int i=0;i<l&&ok;i++)ok=((uint8_t*)b)[i]==v; free(b); return ok; }
static int fill(const char*n,int bl,int v){ uint8_t*b=malloc(bl*512); memset(b,v,bl*512); int r=vmufs_write(&M,n,b,bl*512,1); free(b); return r; }
static uint32_t want_serial; static long at_check; static int chk(SaveVmu st,const SaveData*o){ at_check=nr; return st==SV_OK&&o->arcade[0][0][0].value<9000; }
int main(void){ SaveData d,e; setvbuf(stdout,0,_IONBF,0);
 /* A: the power goes off between FAT and directory (blocks above were free); then another file is saved; then the game saves */
 for(int bl=2;bl<=9;bl++){ format(); save_default(&d); filler("ABOVE",10); st(1000,&d); st(2000,&d); vmufs_delete(&M,"ABOVE"); filler("REST",6); nw=0; off_at=5; st(3000,&d); plug=1; off_at=-1;
   save_vmu_load(0,1,&e); d=e; int f=fill("OTHER",bl,0x77), w0=whole("OTHER",bl,0x77); void*b;int l; int rr=vmufs_read(&M,"CT3_SAVE.A",&b,&l); SaveVmu s1=st(4000,&d); int w1=whole("OTHER",bl,0x77); SaveVmu s2=st(4001,&d),s3=st(4002,&d); int w2=whole("OTHER",bl,0x77);
   printf("other file of %d blocks: written %d good %d; read of A %d; next save %s: other file good %d; two more %s %s: good %d\n",bl,f,w0,rr,NM[s1],w1,NM[s2],NM[s3],w2); }
 /* B: a card taken out and another put in between two block reads inside the write */
 int lost=0,n=0; long chkpt=0,first=-1,last=-1; for(long at=0;at<260;at++){ format(); save_default(&d); st(1,&d); st(9000,&d); st(9001,&d); SaveData good=d; st(9002,&d); good=d; memcpy(mem2,mem,sizeof mem); 
   format(); save_default(&d); filler("ABOVE",10); st(1000,&d); st(2000,&d); vmufs_delete(&M,"ABOVE"); nw=0; off_at=5; st(3000,&d); plug=1; off_at=-1; save_vmu_load(0,1,&d); save_vmu_check=chk; at_check=0; nr=0; swap_at=at; st(4000,&d); swap_at=-1; save_vmu_check=NULL; if(at>150)chkpt=at_check; if(at>=nr)break; n=nr; save_vmu_load(0,1,&e); if(e.arcade[0][0][0].value!=9002){ lost++; if(first<0)first=at; last=at; } }
 printf("swap at each of %d reads: the newest save of the second card lost %d times (reads %ld..%ld); the check before the write is at read %ld\n",n,lost,first,last,chkpt);
 /* C: block operations of one save */
 for(int k=0;k<3;k++){ format(); save_default(&d); if(k==2)filler("ABOVE",10); st(1000,&d); st(2000,&d); if(k==2){vmufs_delete(&M,"ABOVE"); nw=0; off_at=5; st(3000,&d); plug=1; off_at=-1; save_vmu_load(0,1,&d);} if(k==1){rfail_blk=ent("CT3_SAVE.A")->firstblk;rfail_n=-1;} nr=nw=0; SaveVmu s=st(5000,&d); printf("%s: %s, %ld block reads, %ld writes\n",k==0?"normal":k==1?"block that never reads":"after the power cut",NM[s],nr,nw); }
}
