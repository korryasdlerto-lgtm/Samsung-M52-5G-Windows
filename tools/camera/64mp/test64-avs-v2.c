#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
// runs the three hooks from the finished .sys: the jump in, the cave, and the jump back (landing replaced by a return)
typedef unsigned long u; static u port[80];
int main(int c,char**v){ static unsigned char f[600000]; FILE*h=fopen(v[1],"rb"); fread(f,1,sizeof f,h);
 unsigned char*m=mmap(0,0x30000,7,MAP_PRIVATE|MAP_ANONYMOUS,-1,0); memcpy(m,f+0x47800,0x29200); // PAGE, VA 0x140074000
 u cfg=0x8ad18-0x74000, pre=0x8a7c8-0x74000, cfg2=0x8b150-0x74000; *(unsigned*)(m+cfg2+4)=0xd61f03c0; *(unsigned*)(m+cfg+4)=0xd61f03c0; *(unsigned*)(m+pre+4)=0xd61f03c0; __builtin___clear_cache((char*)m,(char*)m+0x30000);
 unsigned S[]={80235648,194654208,67108864,67108863,33554432,20086656,16384}, N[]={4,7,1,0}; int bad=0;
 for(int i=0;i<7;i++)for(int j=0;j<4;j++){ unsigned n=N[j],s=S[i],want=(s>=67108864&&n>1)?1:n; unsigned out[2]={0}; memset(port,0,sizeof port); *(unsigned*)((char*)port+448)=n;
  asm volatile("sub sp,sp,#64\n mov w26,%w1\n mov w19,%w2\n mov x23,%3\n blr %4\n ldp w0,w1,[sp]\n stp w0,w1,[%0]\n add sp,sp,#64":: "r"(out),"r"(n),"r"(s),"r"(port),"r"(m+cfg):"x0","x1","x9","x19","x23","x26","x30","cc","memory");
  int a=out[0]==want&&out[1]==s&&*(unsigned*)((char*)port+448)==want;
  unsigned w5; u x23; *(unsigned*)((char*)port+448)=n;
  asm volatile("mov w5,%w2\n mov x1,%3\n mov x21,%4\n blr %5\n mov %w0,w5\n mov %1,x23":"=&r"(w5),"=&r"(x23):"r"(n),"r"((u)s|0xabcd00000000ul),"r"(port),"r"(m+pre):"x1","x5","x9","x21","x23","x30","cc","memory");
  int b=w5==want&&x23==s&&*(unsigned*)((char*)port+448)==want; unsigned o2[2]={0}, w8; *(unsigned*)((char*)port+448)=n;
  asm volatile("sub sp,sp,#64\n mov w24,%w2\n mov w21,%w3\n mov x20,%4\n mov w8,#77\n blr %5\n ldp w0,w1,[sp]\n stp w0,w1,[%1]\n add sp,sp,#64\n mov %w0,w8":"=&r"(w8):"r"(o2),"r"(n),"r"(s),"r"(port),"r"(m+cfg2):"x0","x1","x8","x9","x20","x21","x24","x30","cc","memory");
  int d=o2[0]==want&&o2[1]==s&&w8==77&&*(unsigned*)((char*)port+448)==want; if(!d)a=0;
  if(!a||!b){bad++;printf("BAD size %u count %u: %d %d\n",s,n,a,b);} }
 printf("cases 28, bad %d\n",bad); return bad; }
