// gcc -I src/TypeC test/test_torch.c src/TypeC/torch_logic.c -o t && ./t
// The chip as read in Linux before the live torch test: CNTL2 0x05, BSTCNTL1 0xc0, FLEDCNTL1 0x1c, FLEDCNTL2 0x25.
#include <stdio.h>
#include <string.h>
#include "torch_logic.h"
static unsigned char R[3][256]; static int failRead, n, writes, countdown = -1, bad;
static int tick(void){ if (countdown > 0 && --countdown == 0) { countdown = -1; return 1; } return 0; }
static int rd(void*c,int h,unsigned char r,unsigned char*v){ (void)c; if (failRead || tick()) return 5; *v=R[h][r]; return 0; }
static int wr(void*c,int h,unsigned char r,unsigned char v){ (void)c; if (tick()) return 5; R[h][r]=v; writes++; return 0; }
static OTG_IO io={0,rd,wr}; static TORCH_STATE s;
#define CK(x) do{ n++; if(!(x)){ bad++; printf("FAIL line %d: %s\n",__LINE__,#x);} }while(0)
static void reset(int vbus){ memset(R,0,sizeof R); memset(&s,0,sizeof s); s.Code=7; failRead=writes=0; countdown=-1;
  R[0][0x14]=0x05; R[0][0x23]=0xc0; R[0][0x41]=0x1c; R[0][0x42]=0x25; R[0][0x0D]=vbus; }
#define AS_BEFORE (R[0][0x14]==0x05 && R[0][0x23]==0xc0 && R[0][0x41]==0x1c && R[0][0x42]==0x25)
#define LIT (R[0][0x41]==0x1d && R[0][0x42]==0x75)
#define BOOST (R[0][0x14]==0x08 && R[0][0x23]==0x46)
int main(void){
  reset(1); CK(!TorchPoll(&s,&io,0,0) && writes==0 && s.State==TORCH_OFF);                     /* nothing wanted: no writes */
  CK(!TorchPoll(&s,&io,1,0) && LIT && R[0][0x14]==0x05 && R[0][0x23]==0xc0 && s.State==TORCH_ON);   /* with a cable: exactly the Linux live test */
  writes=0; CK(!TorchPoll(&s,&io,1,0) && writes==0);                                           /* stays, no writes */
  CK(!TorchPoll(&s,&io,0,0) && AS_BEFORE && s.State==TORCH_OFF);
  reset(0); CK(!TorchPoll(&s,&io,1,0) && LIT && BOOST && s.State==TORCH_ON_BOOST);             /* on the battery: own boost */
  CK(!TorchPoll(&s,&io,0,0) && AS_BEFORE);
  reset(0); TorchPoll(&s,&io,1,0); R[0][0x0D]=1; CK(!TorchPoll(&s,&io,1,0) && LIT && R[0][0x14]==0x05 && R[0][0x23]==0xc0 && s.State==TORCH_ON);   /* charger in */
  R[0][0x0D]=0; CK(!TorchPoll(&s,&io,1,0) && LIT && BOOST); CK(!TorchPoll(&s,&io,0,0) && AS_BEFORE);                                         /* charger out: current kept from before us */
  reset(1); TorchPoll(&s,&io,1,0); R[0][0x0D]=0; TorchPoll(&s,&io,1,0); R[0][0x0D]=1; TorchPoll(&s,&io,1,0); TorchPoll(&s,&io,0,0); CK(AS_BEFORE);
  /* v5: a device on the port: our boost given back (mode and BSTCNTL1 as before us, for OTG to save), the LED stays lit */
  reset(0); TorchPoll(&s,&io,1,0); R[1][0x28]=0x22; CK(!TorchPoll(&s,&io,1,0) && LIT && R[0][0x14]==0x05 && R[0][0x23]==0xc0 && !s.OwnBoost && s.State==TORCH_ON_OTG);
  R[1][0x28]=0; CK(!TorchPoll(&s,&io,1,0) && LIT && BOOST && s.State==TORCH_ON_BOOST);           /* the device went before OTG started */
  CK(!TorchPoll(&s,&io,1,1) && LIT && R[0][0x14]==0x05 && R[0][0x23]==0xc0 && s.State==TORCH_ON_OTG);   /* OTG boost on */
  R[0][0x14]=0x07; R[0][0x23]=0x46; writes=0; CK(!TorchPoll(&s,&io,1,1) && LIT && writes==0);   /* OTG runs: nothing of OTG touched */
  CK(!TorchPoll(&s,&io,0,1) && R[0][0x41]==0x1c && R[0][0x42]==0x25 && R[0][0x14]==0x07 && R[0][0x23]==0x46);   /* off under OTG: only the LED */
  /* on while a USB headset already runs (OTG mode 7), then the headset out: OTG gives its mode back, our own boost takes over */
  reset(0); R[1][0x28]=0x22; R[0][0x14]=0x07; R[0][0x23]=0x46; writes=0;
  CK(!TorchPoll(&s,&io,1,1) && LIT && R[0][0x14]==0x07 && R[0][0x23]==0x46 && writes==2 && s.State==TORCH_ON_OTG);
  R[1][0x28]=0; R[0][0x14]=0x05; R[0][0x23]=0xc0;      /* OTG off: it puts its mode back; the LED is dark without supply, its register still says torch */
  CK(!TorchPoll(&s,&io,1,0) && LIT && BOOST && s.State==TORCH_ON_BOOST);
  CK(!TorchPoll(&s,&io,0,0) && AS_BEFORE);
  /* a charger plugged while OTG ran is not possible; a charger after: as before */
  reset(1); R[1][0x28]=0x21; CK(!TorchPoll(&s,&io,1,0) && LIT && R[0][0x14]==0x05 && s.State==TORCH_ON);
  reset(0); R[1][0x28]=0x21; CK(!TorchPoll(&s,&io,1,0) && LIT);                                /* a charger by CC does not block */
  reset(0); s.Code=3; TorchPoll(&s,&io,1,0); CK(R[0][0x42]==0x35); TorchPoll(&s,&io,0,0); CK(AS_BEFORE);
  reset(0); TorchPoll(&s,&io,1,0); failRead=1; CK(TorchPoll(&s,&io,1,0)); failRead=0; TorchPoll(&s,&io,0,0); TorchPoll(&s,&io,0,0); CK(AS_BEFORE && !s.OwnBoost && !s.On);
  for (int v=0; v<2; v++) for (int k=1;k<16;k++){                                              /* one failed transfer anywhere, on and off */
    reset(v); countdown=k; TorchPoll(&s,&io,1,0); countdown=-1; TorchPoll(&s,&io,0,0); TorchPoll(&s,&io,0,0); CK(AS_BEFORE && !s.OwnBoost && !s.On && !s.CurSaved);
    reset(v); TorchPoll(&s,&io,1,0); countdown=k; TorchPoll(&s,&io,0,0); countdown=-1; TorchPoll(&s,&io,0,0); CK(AS_BEFORE && !s.OffPending);
    reset(v); countdown=k; TorchPoll(&s,&io,1,0); countdown=-1; TorchPoll(&s,&io,1,0); CK(LIT && (v || BOOST)); TorchPoll(&s,&io,0,0); CK(AS_BEFORE); }
  reset(0); TorchPoll(&s,&io,1,0); CK(!TorchOff(&s,&io) && AS_BEFORE);                         /* driver stop */
  printf("%d checks, %d failed\n",n,bad); return bad!=0; }
