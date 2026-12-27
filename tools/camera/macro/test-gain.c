// Runs our calc/fill (g.bin) and the functions of the Samsung library (0x1060, 0x1508) under qemu-aarch64 and compares all outputs.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <sys/mman.h>
typedef int (*fn)(void*, void*);
static unsigned char *load(const char *f){ FILE *h=fopen(f,"rb"); unsigned char *m=mmap(0,1<<16,7,MAP_PRIVATE|MAP_ANONYMOUS,-1,0); size_t n=fread(m,1,1<<16,h); fclose(h); __builtin___clear_cache((char*)m,(char*)m+n); return m; }
int main(int c, char **v){
  unsigned char *o=load(v[1]), *s=load(v[2]); fn oc=(fn)o, of=(fn)(o+0xe0), sc=(fn)(s+0x1060), sf=(fn)(s+0x1508);
  static unsigned int regs[512]; regs[0x330/4]=0x41; regs[0x334/4]=3; regs[0x33c/4]=0xb6; regs[0x344/4]=0xb1;
  long n=0, bad=0; srand(1);
  for(int i=0;i<400000;i++){
    union{float f;unsigned u;} a[4]={0}, b[4]; a[0].f = i<4000 ? 1+i/100.0f : 1+rand()%150000/1000.0f; /* below 1.0 ours clamps to 1.0, theirs gives 0 or NaN */ a[1].u = i%7==0 ? rand()%12 : 4+rand()%7550; memcpy(b,a,sizeof a);
    union{float f;unsigned u;} x[32]={0}, y[32]={0}; int r=oc(x,a), q=sc(y,b);
    int k = x[1].u!=y[1].u || x[0].f!=y[0].f || x[15].u!=y[15].u || abs((int)x[3].u-(int)y[3].u)>4 || fabsf(x[2].f-x[3].u/256.0f)>1e-6 || fabsf(x[12].f-y[12].f)>0.02f || r!=1 || q!=1 || a[0].u==0x7fffffff;
    float want=a[0].f*(a[1].u>=4?(float)a[1].u/x[15].u:1); if(want<1) want=1; if(want<155 && fabsf(x[0].f*x[2].f*x[12].f/want-1)>1e-4) k=1;
    n++; if(k && bad++<8) printf("gain %f lines %u: our %u %g %u %g %g %u  samsung %u %g %u %g %g %u\n",a[0].f,a[1].u,x[1].u,x[0].f,x[3].u,x[2].f,x[12].f,x[15].u,y[1].u,y[0].f,y[3].u,y[2].f,y[12].f,y[15].u);
    struct{void*p;unsigned a,d,l,f;} in={regs,x[1].u,x[3].u,x[15].u,x[15].u+16+rand()%8000}; unsigned g[80]={0},h[80]={0}; of(g,&in); sf(h,&in);
    if(memcmp(g,h,sizeof g)){ if(bad++<8) printf("fill differs\n"); }
  }
  unsigned g[80]; struct{void*p;unsigned a,d,l,f;} in={regs,8,0x123,1000,2004}; of(g,&in); for(unsigned i=0;i<g[0];i++) printf("%02x=%02x ",g[10*i+2],g[10*i+8]);
  printf("\nnull %d %d %d\ncases %ld bad %ld\n",oc(0,g),oc(g,0),of(0,g),n,bad); return bad!=0; }
