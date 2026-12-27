// loads QcWICEncoder7280.dll in qemu-aarch64 and runs the wrapper encode; kernel driver calls are only logged
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdarg.h>
#include <unistd.h>
#include <time.h>
#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <ucontext.h>
#include <sys/mman.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;
#define B 0x180000000ull
static u8 *I=(u8*)B; static u32 le; static pthread_mutex_t G=PTHREAD_MUTEX_INITIALIZER; static u64 failsz=0;
typedef struct{pthread_mutex_t m;}CS; typedef struct{pthread_cond_t c;}CV;
typedef struct{int kind,set,manual;pthread_mutex_t m;pthread_cond_t c;char name[64];pthread_t t;}HD;
static CS*cs(void**p){pthread_mutex_lock(&G);if(!*p){CS*c=calloc(1,sizeof*c);pthread_mutexattr_t a;pthread_mutexattr_init(&a);pthread_mutexattr_settype(&a,PTHREAD_MUTEX_RECURSIVE);pthread_mutex_init(&c->m,&a);*p=c;}pthread_mutex_unlock(&G);return *p;}
static CV*cv(void**p){pthread_mutex_lock(&G);if(!*p){CV*c=calloc(1,sizeof*c);pthread_cond_init(&c->c,0);*p=c;}pthread_mutex_unlock(&G);return *p;}
static void Ics(void**p){*p=0;} static u32 IcsEx(void**p,u32 a,u32 b){*p=0;return 1;} static void Ecs(void**p){pthread_mutex_lock(&cs(p)->m);} static void Lcs(void**p){pthread_mutex_unlock(&cs(p)->m);} static void Dcs(void**p){}
static void Icv(void**p){*p=0;} static void Wcv(void**p){pthread_cond_broadcast(&cv(p)->c);}
static void ts(struct timespec*t,u32 ms){clock_gettime(CLOCK_REALTIME,t);t->tv_sec+=ms/1000;t->tv_nsec+=(ms%1000)*1000000;if(t->tv_nsec>999999999){t->tv_sec++;t->tv_nsec-=1000000000;}}
static u32 Scv(void**c,void**m,u32 ms){struct timespec t;int r;if(ms==~0u)r=pthread_cond_wait(&cv(c)->c,&cs(m)->m);else{ts(&t,ms);r=pthread_cond_timedwait(&cv(c)->c,&cs(m)->m,&t);}if(r){le=1460;return 0;}return 1;}
static HD*ev[256];static int nev;
static HD*mk(int man,int init,const char*n){HD*h=calloc(1,sizeof*h);h->kind=1;h->manual=man;h->set=init;pthread_mutex_init(&h->m,0);pthread_cond_init(&h->c,0);if(n){strncpy(h->name,n,63);ev[nev++]=h;}return h;}
static void*CEA(void*a,u32 m,u32 i,const char*n){le=0;return mk(m,i,n);} static void*CEW(void*a,u32 m,u32 i,void*n){return mk(m,i,0);}
static void*OEA(u32 a,u32 b,const char*n){for(int i=nev-1;i>=0;i--)if(!strcmp(ev[i]->name,n))return ev[i];le=2;printf("OpenEvent %s missing\n",n);return 0;}
static u32 SE(HD*h){pthread_mutex_lock(&h->m);h->set=1;pthread_cond_broadcast(&h->c);pthread_mutex_unlock(&h->m);return 1;}
static u32 RE(HD*h){pthread_mutex_lock(&h->m);h->set=0;pthread_mutex_unlock(&h->m);return 1;}
static u32 WSO(HD*h,u32 ms){if((u64)h+1<2)return ~0u;if(h->kind==2){pthread_join(h->t,0);return 0;}int r=0;struct timespec t;if(ms!=~0u)ts(&t,ms);pthread_mutex_lock(&h->m);while(!h->set&&!r)r=ms==~0u?pthread_cond_wait(&h->c,&h->m):pthread_cond_timedwait(&h->c,&h->m,&t);if(!r&&!h->manual)h->set=0;pthread_mutex_unlock(&h->m);return r?0x102:0;}
struct th{u32(*f)(void*);void*a;}; static void*tr(void*p){struct th t=*(struct th*)p;t.f(t.a);return 0;}
static void*CT(void*a,u64 s,void*f,void*arg,u32 fl,u32*id){struct th*t=malloc(sizeof*t);t->f=f;t->a=arg;HD*h=calloc(1,sizeof*h);h->kind=2;pthread_create(&h->t,0,tr,t);if(id)*id=1;return h;}
static u32 one(void){return 1;} static u32 zero(void){return 0;} static u32 GLE(void){return le;} static void SLE(u32 e){le=e;}
static u32 QPC(u64*p){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);*p=t.tv_sec*10000000ull+t.tv_nsec/100;return 1;} static u32 QPF(u64*p){*p=10000000;return 1;}
static void*CFA(const char*n){printf("CreateFileA %s\n",n);HD*h=calloc(1,sizeof*h);h->kind=3;return h;}
static void*CFW(void*n){return CFA("(wide)");}
static u32 Ls(u32*l){*l=12;return 0;} static u32 La(void*g,void*d,char*b,u32 l,u32 f){memset(b,0,l);strcpy(b,"\\\\?\\jpeg");return 0;}
static u8*big;
static void*Mal(u64 n){void*p=(failsz&&n>=failsz)?0:malloc(n);if(n>1000000)printf("  malloc %llu (0x%llx) = %p\n",(unsigned long long)n,(unsigned long long)n,p);if(n>40000000&&p)big=p;if(p)memset(p,0xEE,n>4096?4096:n);return p;}
static void Fre(void*p){free(p);} static u32 cnh(u64 n){printf("  callnewh %llu\n",(unsigned long long)n);return 0;}
static int fmt(char*b,u64 n,const char*f,u64*a){const char*f0=f;char o[4096];int k=0;while(*f&&k<3500){if(*f!='%'){o[k++]=*f++;continue;}if(f[1]=='%'){o[k++]='%';f+=2;continue;}char s[32];int j=0;s[j++]=*f++;while(*f&&!strchr("diuxXpscSfge",*f)&&j<20)s[j++]=*f++;char c=*f++;s[j++]=c;s[j]=0;u64 v=*a++;if(c=='s'&&v>0x1000&&v<0x100000000ull&&v>0x600000)printf("odd %s fmt %s\n",s,f0);if(strchr("fge",c)){double d;memcpy(&d,&v,8);k+=sprintf(o+k,s,d);}else if(c=='S')k+=sprintf(o+k,"<S>");else if(c=='s'){if(strchr(s,'l'))k+=sprintf(o+k,"<w>");else k+=snprintf(o+k,500,s,v?(char*)v:"(null)");}else if(strstr(s,"ll")||c=='p')k+=sprintf(o+k,s,v);else k+=sprintf(o+k,s,(u32)v);}o[k]=0;if(b&&n){strncpy(b,o,n);b[n-1]=0;}return k;}
static int vsp(u64 op,char*b,u64 n,const char*f,void*l,u64*a){int k=fmt(b,n,f,a);const char*q=strrchr(b,'\\');printf("  log: %.260s\n",q?q+1:b);return k;} static int vswp(u64 op,u16*b,u64 n,u16*f,void*l,u64*a){char F[1024];int i=0;while(f[i]&&i<1000){F[i]=f[i];i++;}F[i]=0;for(char*z=F;*z;z++)if(*z=='%'&&z[1]=='s')z[1]='p';char o[4096];int k=fmt(o,1024,F,a);for(i=0;o[i]&&i<n-1;i++)b[i]=o[i];b[i]=0;return i;}
static int vsps(u64 op,char*b,u64 n,const char*f,void*l,u64*a){int k=fmt(b,n,f,a);const char*q=strstr(b,"src\\");printf("  L: %.300s\n",q?q+4:b);return k;}
static int mcs(void*d,u64 n,void*s,u64 c){if(c>n){printf("memcpy_s overflow %llu>%llu\n",(unsigned long long)c,(unsigned long long)n);return 34;}memmove(d,s,c);return 0;} static int scs(char*d,u64 n,char*s){strcpy(d,s);return 0;} static int sct(char*d,u64 n,char*s){strcat(d,s);return 0;}
static int wcm(u16*a,u16*b){while(*a&&*a==*b)a++,b++;return *a-*b;}
static void Rex(u32 c){printf("RaiseException %x (C++ throw)\n",c);fflush(stdout);_exit(3);}
static u32 Reg(void*a,void*b,void*c,void*d,void*e,void*f){return 2;}
static u32 DIO(void*h,u32 c,u8*in,u32 nin,u8*out,u32 nout,u32*ret,void*ov){u64*q=(u64*)in;printf("IOCTL %x in %u:",c,nin);for(u32 i=0;i+4<=nin&&i<72;i+=4)printf(" %x",*(u32*)(in+i));printf("\n");
 if(c==0x23201b){u32*w=(u32*)in;printf("*** OUTPUT ENQUEUE addr 0x%llx length 0x%x\n",(unsigned long long)q[0],w[2]);{FILE*z=fopen(getenv("OUT")?getenv("OUT"):"/dev/null","wb");if(z&&big)fwrite(big,1,300000,z);fclose(z);}fflush(stdout);_exit(q[0]<0x1000000||w[2]>0xf0000000?1:0);}
 if(ret)*ret=nout;le=0;return 1;}
static int w2m(u64*r,char*d,u64 n,u16*q,u64 c){u64 i=0;while(q&&q[i]&&i+1<n){if(d)d[i]=q[i];i++;}if(d)d[i]=0;if(r)*r=i+1;return 0;}
static u32 cr(void){return 13;}
static int mbw(u32 cp,u32 fl,char*a,int n,u16*b,int m){int k=0;if(n<0)n=strlen(a)+1;for(;k<n;k++)if(b&&k<m)b[k]=(u8)a[k];return n;}
static void miss(int i){printf("missing import %x\n",i);_exit(4);}
static struct{const char*n;void*f;}T[]={{"wcstombs_s",w2m},{"MultiByteToWideChar",mbw},{"CreateFileFromAppW",CFW},{"CM_Open_DevNode_Key",cr},{"CM_Get_Device_ID_ListW",cr},{"CM_Get_DevNode_PropertyW",cr},{"CM_Locate_DevNodeW",cr},{"CM_Get_Device_ID_List_SizeW",cr},{"EnterCriticalSection",Ecs},{"LeaveCriticalSection",Lcs},{"InitializeCriticalSection",Ics},{"InitializeCriticalSectionEx",IcsEx},{"DeleteCriticalSection",Dcs},{"WaitForSingleObject",WSO},{"CreateEventW",CEW},{"CreateEventA",CEA},{"OpenEventA",OEA},{"SetEvent",SE},{"ResetEvent",RE},{"SleepConditionVariableCS",Scv},{"InitializeConditionVariable",Icv},{"WakeConditionVariable",Wcv},{"CreateThread",CT},{"CloseHandle",one},{"GetLastError",GLE},{"SetLastError",SLE},{"QueryPerformanceCounter",QPC},{"QueryPerformanceFrequency",QPF},{"CreateFileA",CFA},{"DeviceIoControl",DIO},{"CM_Get_Device_Interface_List_SizeA",Ls},{"CM_Get_Device_Interface_ListA",La},{"malloc",Mal},{"calloc",calloc},{"free",Fre},{"_callnewh",cnh},{"__stdio_common_vsprintf",vsp},{"__stdio_common_vswprintf",vswp},{"__stdio_common_vsprintf_s",vsps},{"memcpy_s",mcs},{"memmove_s",mcs},{"strcpy_s",scs},{"strcat_s",sct},{"strcmp",strcmp},{"wcscmp",wcm},{"RaiseException",Rex},{"RegQueryValueExW",Reg},{"RegQueryValueExA",Reg},{"RegCloseKey",zero},{"GetCurrentThreadId",one},{"GetCurrentProcessId",one},{"EventWriteTransfer",zero},{"EventRegister",zero},{"EventUnregister",zero},{"GetLocalTime",zero}};
static u64 wr(void*s,void*b,u32 n,u32*o){printf("stream write %u\n",n);if(o)*o=n;return 0;} static u64 st0(void*s){return 0;}
static void sg(int n,siginfo_t*i,void*u){mcontext_t*m=&((ucontext_t*)u)->uc_mcontext;printf("SEGV addr %p pc %llx lr %llx x0 %llx x1 %llx x8 %llx x18 %llx\n",i->si_addr,m->pc,m->regs[30],m->regs[0],m->regs[1],m->regs[8],m->regs[18]);fflush(stdout);_exit(6);}
int main(int c,char**v){struct sigaction sa={0};sa.sa_sigaction=sg;sa.sa_flags=SA_SIGINFO;sigaction(11,&sa,0);sigaction(4,&sa,0);sigaction(5,&sa,0);setvbuf(stdout,0,_IOLBF,0);u32 w=atoi(v[2]),h=atoi(v[3]);if(c>5)failsz=strtoull(v[5],0,0);
 static u8 f[600000];FILE*F=fopen(v[1],"rb");if(!F)return 2;fread(f,1,sizeof f,F);if(mmap(I,0x69000,7,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0)==MAP_FAILED)return 9;
 u32 p=*(u32*)(f+60),n=*(u16*)(f+p+6),s=p+24+*(u16*)(f+p+20);memcpy(I,f,1024);for(u32 i=0;i<n;i++){u32*q=(u32*)(f+s+40*i+8);memcpy(I+q[1],f+q[3],q[2]);}
 u32*d=(u32*)(I+*(u32*)(f+p+24+120));for(;d[3];d+=5){u64*a=(u64*)(I+d[0]),*t=(u64*)(I+d[4]);for(;*a;a++,t++){const char*nm=*a>>63?"#":(char*)I+*a+2;void*x=0;for(u32 i=0;i<sizeof T/sizeof*T;i++)if(!strcmp(T[i].n,nm))x=T[i].f;if(!x){u32*z=mmap(0,4096,7,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);z[0]=0xd2800000|((((u8*)t-I)&0xffff)<<5);z[1]=0x58000050;z[2]=0xd61f0200;*(u64*)(z+3)=(u64)miss;*(u64*)(z+3)=(u64)miss;/* ldr x16,#8 */x=z;__builtin___clear_cache((char*)z,(char*)z+64);}*t=(u64)x;}}
 __builtin___clear_cache((char*)I,(char*)I+0x34000);
 static u8 ob[0x200],pr[2360],ms[128],tsr[128];void*vt[16];for(int i=0;i<16;i++)vt[i]=st0;vt[4]=wr;static void*str[4];str[0]=vt;
 ((void*(*)(void*))(B+0x31c00))(ob);printf("init %x\n",((u32(*)(void*))(B+0x31970))(ob));printf("defaults %x\n",((u32(*)(void*,void*))(B+0x31690))(ob,pr));printf("stream %x\n",((u32(*)(void*,void*))(B+0x318a0))(ob,str));
 u64 ys=(u64)w*h;u8*px=mmap(0,ys*3/2+4096,3,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);if(px==MAP_FAILED)return 8;
 for(u32 y=0;y<h;y++)for(u32 x=0;x<w;x++)px[(u64)y*w+x]=((x/578+y/578)&1)?x*255ull/w:y*255ull/h;for(u32 y=0;y<h/2;y++)for(u32 x=0;x<w;x+=2){px[ys+(u64)y*w+x]=64+x*128ull/w;px[ys+(u64)y*w+x+1]=64+y*256ull/h;}
 for(int k=0;k<2;k++){u8*m=k?tsr:ms;u8*(*bi)(void*)=(void*)(B+0x36c8);m[0]=atoi(v[4]);*(u32*)(m+12)=1;*(u32*)(m+4)=w;*(u32*)(m+8)=h;bi(m+16);bi(m+24);*(u32*)(m+32)=w;*(u32*)(m+36)=h;
  u8*bl=*(u8**)(m+16),*bc=*(u8**)(m+24);*(void**)bl=px;*(u32*)(bl+20)=ys;*(void**)bc=px+ys;*(u32*)(bc+20)=ys/2;}
 printf("encode...\n");u32 r=((u32(*)(void*,void*,void*,void*,void*))(B+0x310e0))(ob,pr,ms,tsr,0);printf("encode result %x\n",r);return 5;}
