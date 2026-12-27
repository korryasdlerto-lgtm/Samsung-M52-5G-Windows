// gcc -I src/TypeC test/test_flash.c src/TypeC/torch_logic.c -o tf && ./tf
// v7 camera flash. Chip as read in Linux: CNTL2 0x05, BSTCNTL1 0xc0, FLEDCNTL1 0x1c, FLEDCNTL2 0x25.
#include <stdio.h>
#include <string.h>
#include "torch_logic.h"
static unsigned char R[3][256]; static int n, bad, writes, countdown = -1;
static int tick(void){ if (countdown > 0 && --countdown == 0) { countdown = -1; return 1; } return 0; }
static int rd(void*c,int h,unsigned char r,unsigned char*v){ (void)c; if (tick()) return 5; *v=R[h][r]; return 0; }
static int wr(void*c,int h,unsigned char r,unsigned char v){ (void)c; if (tick()) return 5; R[h][r]=v; writes++; return 0; }
static OTG_IO io={0,rd,wr}; static TORCH_STATE s;
#define CK(x) do{ n++; if(!(x)){ bad++; printf("FAIL line %d: %s\n",__LINE__,#x);} }while(0)
static void reset(int vbus){ memset(R,0,sizeof R); memset(&s,0,sizeof s); s.Code=7; writes=0; countdown=-1;
  R[0][0x14]=0x05; R[0][0x23]=0xc0; R[0][0x41]=0x1c; R[0][0x42]=0x25; R[0][0x0D]=vbus; }
#define AS_BEFORE (R[0][0x14]==0x05 && R[0][0x23]==0xc0 && R[0][0x41]==0x1c && R[0][0x42]==0x25)
#define CLEAN (!s.On && !s.OwnBoost && !s.CurSaved && !s.FlashCurSaved && s.FlashLevel==FLASH_OFF)
#define HIGH (R[0][0x41]==0x1e && (R[0][0x42]&0x0f)==0x0f && R[0][0x14]==0x08 && R[0][0x23]==0x46)
#define LOW (R[0][0x41]==0x1d && (R[0][0x42]&0x70)==0x70)
#define BOOST (R[0][0x14]==0x08 && R[0][0x23]==0x46)
int main(void){
  for (int v=0; v<2; v++) {
    reset(v); CK(!TorchFlash(&s,&io,FLASH_OFF,0,0) && writes==0 && CLEAN);              /* off when off: nothing written */
    CK(!TorchFlash(&s,&io,FLASH_HIGH,0,0) && HIGH && s.FlashLevel==FLASH_HIGH);          /* high: flash mode, current 15, own boost also with a charger */
    writes=0; CK(!TorchFlash(&s,&io,FLASH_HIGH,0,0) && writes==0);                       /* repeated: no writes */
    CK(!TorchFlash(&s,&io,FLASH_OFF,0,0) && AS_BEFORE && CLEAN);
    reset(v); CK(!TorchFlash(&s,&io,FLASH_LOW,0,0) && LOW && s.FlashLevel==FLASH_LOW && (v ? R[0][0x14]==0x05 : BOOST));   /* low = the torch path */
    CK(!TorchFlash(&s,&io,FLASH_HIGH,0,0) && HIGH);                                      /* low -> high */
    CK(!TorchFlash(&s,&io,FLASH_LOW,0,0) && LOW && (R[0][0x42]&0x0f)==0x05 && (v ? R[0][0x14]==0x05 : BOOST));   /* high -> low: flash current back */
    CK(!TorchFlash(&s,&io,FLASH_OFF,0,0) && AS_BEFORE && CLEAN);
    reset(v); CK(!TorchFlash(&s,&io,FLASH_HIGH,0,1) && LOW && s.FlashLevel==FLASH_LOW);  /* 9 V charger: low instead */
    TorchFlash(&s,&io,FLASH_OFF,0,0); CK(AS_BEFORE && CLEAN);
    reset(v); R[1][0x28]=0x22; CK(!TorchFlash(&s,&io,FLASH_HIGH,0,0) && R[0][0x41]==0x1d && s.FlashLevel==FLASH_LOW && R[0][0x14]==0x05);   /* device on the port: low, no own boost */
    TorchFlash(&s,&io,FLASH_OFF,0,0); CK(AS_BEFORE && CLEAN);
    reset(v); R[0][0x14]=0x07; R[0][0x23]=0x46; CK(!TorchFlash(&s,&io,FLASH_HIGH,1,0) && R[0][0x41]==0x1d && R[0][0x14]==0x07);   /* OTG boost on: low from it */
    TorchFlash(&s,&io,FLASH_OFF,1,0); CK(R[0][0x41]==0x1c && R[0][0x14]==0x07 && R[0][0x42]==0x25);
    /* the user torch on (battery: own boost), then the camera flash, then off: everything as before the torch */
    reset(v); TorchPoll(&s,&io,1,0); CK(!TorchFlash(&s,&io,FLASH_HIGH,0,0) && HIGH);
    CK(!TorchFlash(&s,&io,FLASH_OFF,0,0) && AS_BEFORE && CLEAN);
    CK(!TorchPoll(&s,&io,1,0) && LOW);  TorchPoll(&s,&io,0,0); CK(AS_BEFORE);              /* the torch comes back at the next poll */
    /* one failed transfer anywhere: the LED ends dark, and a second off puts everything back */
    for (int lv=1; lv<=2; lv++) for (int k=1;k<20;k++) {
      reset(v); countdown=k; TorchFlash(&s,&io,lv,0,0); countdown=-1; TorchFlash(&s,&io,FLASH_OFF,0,0); TorchFlash(&s,&io,FLASH_OFF,0,0);
      CK(AS_BEFORE && CLEAN);
      reset(v); TorchFlash(&s,&io,lv,0,0); countdown=k; TorchFlash(&s,&io,FLASH_OFF,0,0); countdown=-1; TorchFlash(&s,&io,FLASH_OFF,0,0);
      CK(AS_BEFORE && CLEAN);
      reset(v); TorchFlash(&s,&io,FLASH_LOW,0,0); countdown=k; TorchFlash(&s,&io,FLASH_HIGH,0,0); countdown=-1; TorchFlash(&s,&io,FLASH_OFF,0,0); TorchFlash(&s,&io,FLASH_OFF,0,0);
      CK(AS_BEFORE && CLEAN);
      reset(v); countdown=k; int rc=TorchFlash(&s,&io,lv,0,0); countdown=-1;
      CK(rc ? (R[0][0x41]&3)==0 : (R[0][0x41]&3)==lv);                                   /* an error never leaves a lit LED */
    }
  }
  printf("%d checks, %d failed\n",n,bad); return bad!=0; }
