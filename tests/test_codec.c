/* Runs one decoder over a file and writes the result to stdout: test_codec KIND FILE [ARGS] */
#include "bs.h"
#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
typedef struct { bs_t b; int fd; } fs_t;
static long fr(bs_t *b, uint8_t *buf, size_t n){ fs_t *f=(fs_t*)b; ssize_t r=read(f->fd,buf,n); if(r<0) return bs_fail(b,BS_IO,"io"); return r; }
static void fc(bs_t *b){ fs_t *f=(fs_t*)b; close(f->fd); free(f); }
static bs_t *fopen_bs(const char *p){ fs_t *f=calloc(1,sizeof *f); f->fd=open(p,O_RDONLY); if(f->fd<0) return NULL; f->b.read=fr; f->b.close=fc; return &f->b; }
int main(int argc,char**argv){
    if(argc<3) return 2;
    bs_t *s=fopen_bs(argv[2]); const char *k=argv[1]; if(!s) return 2;
    bs_t *d=NULL;
    if(!strcmp(k,"inflate")) d=inflate_open(s);
    else if(!strcmp(k,"lzma")){ uint8_t p[5]; for(int i=0;i<5;i++){ unsigned v; sscanf(argv[3]+2*i,"%2x",&v); p[i]=(uint8_t)v;} d=lzma_open(s,p,(uint64_t)strtoull(argv[4],0,10),(size_t)1<<28); }
    else if(!strcmp(k,"lzma2")) d=lzma2_open(s,(uint8_t)atoi(argv[3]),(size_t)1<<28);
    else if(!strcmp(k,"bcj")) d=bcj_open(s,atoi(argv[3]));
    else if(!strcmp(k,"delta")) d=delta_open(s,atoi(argv[3]));
    if(!d){ fprintf(stderr,"open failed\n"); return 3; }
    static uint8_t buf[100000]; size_t sz = argc>5? (size_t)atoi(argv[5]) : sizeof buf;
    for(;;){ long r=d->read(d,buf,sz); if(r<0){ fprintf(stderr,"error %d: %s\n",d->code,d->err); return 1;} if(r==0) break; fwrite(buf,1,(size_t)r,stdout);} 
    d->close(d); return 0; }
