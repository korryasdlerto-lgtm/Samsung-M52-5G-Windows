#include <stdio.h>
#include <string.h>
#include "otg_logic.h"
static unsigned char R[3][256]; static int failRead, failWrite, n, writes, countdown = -1;
static int tick(void){ if (countdown > 0 && --countdown == 0) { countdown = -1; return 1; } return 0; }
static int rd(void*c,int h,unsigned char r,unsigned char*v){ if (failRead || tick()) return 5; *v=R[h][r]; return 0; }
static int wr(void*c,int h,unsigned char r,unsigned char v){ if (failWrite || tick()) return 5; R[h][r]=v; writes++; return 0; }
static OTG_IO io={0,rd,wr}; static OTG_STATE s; static int bad;
#define CK(x) do{ n++; if(!(x)){ bad++; printf("FAIL line %d: %s\n",__LINE__,#x);} }while(0)
static void reset(int allowed,int muic){ memset(R,0,sizeof R); memset(&s,0,sizeof s); s.Allowed=allowed; s.HasMuic=muic; failRead=failWrite=writes=0; countdown=-1; R[0][0x14]=0xA5; R[0][0x23]=0x31; }
#define OTGMODE ((R[0][0x14]&15)==7)
int main(void){
  reset(1,1); CK(!OtgInit(&s,&io)); CK(R[1][0x29]==0x41 && R[1][0x2B]==0x80);
  CK(!OtgPoll(&s,&io) && !OTGMODE);
  R[1][0x28]=0x22; CK(!OtgPoll(&s,&io)); CK(R[0][0x14]==0xA7 && R[0][0x23]==0x76 && R[2][6]==0x89);      /* device in */
  R[0][0x0D]=1; writes=0; CK(!OtgPoll(&s,&io) && OTGMODE && writes==0);                                    /* stays on, own VBUS is ignored */
  R[1][0x28]=0; CK(!OtgPoll(&s,&io)); CK(R[0][0x14]==0xA5 && R[0][0x23]==0x31 && R[2][6]==0);              /* out: all restored */
  for (int a=0;a<8;a++) if (a!=2){ reset(1,1); R[1][0x28]=a; OtgPoll(&s,&io); CK(!OTGMODE && writes==0); }  /* charger, audio, debug */
  reset(1,1); R[1][0x28]=2; OtgPoll(&s,&io); R[1][0x28]=1; OtgPoll(&s,&io); CK(!OTGMODE);                  /* device -> charger */
  reset(1,1); R[1][0x28]=2; R[0][0x0D]=1; OtgPoll(&s,&io); CK(!OTGMODE); R[0][0x0D]=0; OtgPoll(&s,&io); CK(!OTGMODE);
  R[1][0x28]=0; OtgPoll(&s,&io); R[1][0x28]=2; OtgPoll(&s,&io); CK(OTGMODE);                                /* foreign VBUS blocks until detach */
  reset(0,1); OtgInit(&s,&io); R[1][0x28]=2; OtgPoll(&s,&io); CK(!OTGMODE && writes==0 && s.CcStatus==2);   /* watch only: no writes at all */
  reset(1,0); R[1][0x28]=2; OtgPoll(&s,&io); CK(OTGMODE && R[2][6]==0);                                     /* no MUIC resource */
  reset(1,1); R[1][0x28]=2; OtgPoll(&s,&io); failRead=1; OtgPoll(&s,&io); OtgPoll(&s,&io); OtgPoll(&s,&io); CK(OTGMODE && s.BoostOn);
  failRead=0; R[1][0x28]=0; OtgPoll(&s,&io); CK(!OTGMODE && !s.BoostOn);                                    /* bus back: switched off */
  for (int k=1;k<12;k++){ reset(1,1); R[1][0x28]=2; countdown=k; OtgPoll(&s,&io); countdown=-1;              /* one failed transfer anywhere */
    CK(!OTGMODE || s.BoostOn); R[1][0x28]=0; OtgPoll(&s,&io); OtgPoll(&s,&io); CK(!OTGMODE && !s.BoostOn && R[0][0x23]==0x31 && R[2][6]==0);
    R[1][0x28]=2; OtgPoll(&s,&io); CK(OTGMODE && R[2][6]==0x89); }
  for (int k=1;k<8;k++){ reset(1,1); R[1][0x28]=2; OtgPoll(&s,&io); R[1][0x28]=0; countdown=k; OtgPoll(&s,&io); countdown=-1; OtgPoll(&s,&io); CK(!OTGMODE && !s.BoostOn && R[0][0x23]==0x31 && R[2][6]==0); }
  reset(1,1); R[1][0x28]=2; OtgPoll(&s,&io); CK(!OtgOff(&s,&io)); CK(!OTGMODE && R[2][6]==0);               /* shutdown path */
  printf("%d checks, %d failed\n",n,bad); return bad!=0; }
