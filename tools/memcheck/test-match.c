#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "src/match.h"
// a minidump stores memory pieces at odd file offsets, so every byte is tried (the driver itself looks at page starts only)
int main(int c,char**v){ for(int i=1;i<c;i++){ FILE*f=fopen(v[i],"rb"); if(!f)return 1; fseek(f,0,2); long n=ftell(f); rewind(f); char*b=malloc(n); if(fread(b,1,n,f)!=(size_t)n)return 1; fclose(f);
 int full=0,half=0; for(long o=0;o+M52_HEAD<=n;o++){ unsigned w[8]; memcpy(w,b+o,32); int k=M52Match(w); if(k==2){full++; printf("   full at 0x%lx, type word %02x%02x\n",o,(unsigned char)b[o+0x216],(unsigned char)b[o+0x217]);} if(k==1){half++; printf("   half at 0x%lx\n",o);} }
 printf("%s: full %d half %d\n",v[i],full,half); free(b);} return 0; }
