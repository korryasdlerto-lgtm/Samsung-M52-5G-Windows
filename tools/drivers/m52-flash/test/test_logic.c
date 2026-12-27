// gcc -Wall -Wextra -I src test/test_logic.c src/flash_logic.c -o tl && ./tl
#include <stdio.h>
#include <string.h>
#include "flash_logic.h"
static int n, bad;
#define CK(x) do{ n++; if(!(x)){ bad++; printf("FAIL line %d: %s\n",__LINE__,#x);} }while(0)
static uint8_t cmdbuf[4][64]; static int resolves;
static const uint8_t* res(void* c, uint64_t h, uint32_t off, uint32_t need){ (void)c; resolves++; if (h >= 4 || off + need > 64) return 0; return cmdbuf[h] + off; }
static void w32(uint8_t* p, uint32_t v){ memcpy(p,&v,4); } static void w64(uint8_t* p, uint64_t v){ memcpy(p,&v,8); }
// packet with k descriptors pointing at cmdbuf[0..k-1]
static uint32_t pkt(uint8_t* P, uint32_t dev, uint32_t code, int k, uint32_t cboff){
  memset(P,0,512); w32(P,dev<<24|code); w32(P+24,cboff); w32(P+28,k);
  for (int i=0;i<k;i++){ uint8_t* d=P+96+cboff+28*i; w64(d+12,i); w32(d+20,0); }
  return 96+cboff+28*k; }
static void fire(int i, int op, uint64_t req){ memset(cmdbuf[i],0,64); cmdbuf[i][2]=op; cmdbuf[i][3]=11; w32(cmdbuf[i]+4,500); w32(cmdbuf[i]+8,0); w64(cmdbuf[i]+24,req); }
int main(void){
  FLASH_LOGIC s; uint8_t P[512]; uint32_t out=0, wr=0, len; uint64_t req;
  FlashLogicInit(&s);
  /* argument checks of the original */
  CK(FlashLogicDispatch(0,23,0,0,0,0,0,0,0)==FL_ENULL);
  CK(FlashLogicDispatch(&s,23,0,4,0,0,0,0,0)==FL_ENULL);           /* no input, length given */
  CK(FlashLogicDispatch(&s,5,0,0,&out,4,0,0,0)==FL_ENULL);         /* output without Written */
  CK(FlashLogicDispatch(&s,5,0,0,&out,4,&wr,0,0)==FL_OK && out==2 && wr==4);
  CK(FlashLogicDispatch(&s,7,0,0,&out,4,&wr,0,0)==FL_OK && out==3);
  CK(FlashLogicDispatch(&s,9,0,0,&out,8,&wr,0,0)==FL_EBADPARM);
  CK(FlashLogicDispatch(&s,5,0,0,0,0,0,0,0)==FL_OK);                 /* no output: ok */
  CK(FlashLogicDispatch(&s,8,0,0,0,0,0,0,0)==FL_EUNSUPPORTED && FlashLogicDispatch(&s,2049,0,0,0,0,0,0,0)==FL_EUNSUPPORTED);
  CK(FlashLogicDispatch(&s,2052,0,0,0,0,0,0,0)==FL_EUNSUPPORTED && FlashLogicDispatch(&s,27,0,0,0,0,0,0,0)==FL_EUNSUPPORTED);
  CK(s.Counts[5]==2 && s.Counts[8]==1 && s.Counts[27]==1 && s.Counts[30]==1);
  /* pre-flash, main flash, off at SOF of request + 3 */
  fire(0,2,0); len=pkt(P,7,1,1,0); CK((FlashLogicDispatch(&s,2051,P,len,0,0,0,res,0)==FL_OK && s.CslStatus==FL_OK) && s.Level==FL_LOW && s.LowMa[0]==500);
  req=40; fire(0,3,req); CK((FlashLogicDispatch(&s,2051,P,len,0,0,0,res,0)==FL_OK && s.CslStatus==FL_OK) && s.Level==FL_HIGH && s.MainOn && s.OffReq==43);
  fire(0,1,0); CK((FlashLogicDispatch(&s,2051,P,len,0,0,0,res,0)==FL_OK && s.CslStatus==FL_OK) && s.Level==FL_HIGH);   /* off before the SOF: main flash stays */
  w64((uint8_t*)&req,41); { uint64_t r=41; CK(FlashLogicDispatch(&s,22,&r,8,0,0,0,0,0)==FL_OK && s.Level==FL_HIGH); r=43; CK(FlashLogicDispatch(&s,22,&r,8,0,0,0,0,0)==FL_OK && s.Level==FL_OFF && !s.MainOn); }
  fire(0,2,0); CK((FlashLogicDispatch(&s,2051,P,len,0,0,0,res,0)==FL_OK && s.CslStatus==FL_OK) && s.Level==FL_LOW);
  CK(FlashLogicDispatch(&s,24,0,0,0,0,0,0,0)==FL_OK && s.Level==FL_OFF);                          /* stream stop: dark */
  fire(0,2,0); FlashLogicDispatch(&s,2051,P,len,0,0,0,res,0); fire(0,1,0); CK((FlashLogicDispatch(&s,2051,P,len,0,0,0,res,0)==FL_OK && s.CslStatus==FL_OK) && s.Level==FL_OFF);
  /* several buffers, offset of the table, other command types ignored */
  fire(0,2,0); fire(1,3,7); cmdbuf[2][3]=10; cmdbuf[2][2]=1; len=pkt(P,7,1,3,16);
  CK((FlashLogicDispatch(&s,2051,P,len,0,0,0,res,0)==FL_OK && s.CslStatus==FL_OK) && s.Level==FL_HIGH && s.OffReq==10);
  FlashLogicDispatch(&s,4,0,0,0,0,0,0,0); CK(s.Level==FL_OFF);                                     /* power down */
  fire(0,3,5); cmdbuf[0][3]=10; len=pkt(P,7,1,1,0); CK((FlashLogicDispatch(&s,2051,P,len,0,0,0,res,0)==FL_OK && s.CslStatus==FL_OK) && s.Level==FL_OFF);   /* not a fire command */
  fire(0,3,5); len=pkt(P,7,2,1,0); CK((FlashLogicDispatch(&s,2051,P,len,0,0,0,res,0)==FL_OK && s.CslStatus==FL_OK) && s.Level==FL_OFF && s.CmdN==1 && s.Cmd[0][2]==3);   /* 0.3: non-realtime packet only logged (original: type 14) */
  /* bad packets: never a light, never a read outside */
  resolves=0; len=pkt(P,7,0,1,0); fire(0,2,0); CK((FlashLogicDispatch(&s,2051,P,len,0,0,0,res,0)==FL_OK && s.CslStatus==FL_OK) && resolves==1 && s.Level==FL_OFF && s.CmdN==1 && s.Cmd[0][2]==2);     /* init packet: read and logged, no light */
  len=pkt(P,5,1,1,0); fire(0,3,1); CK((FlashLogicDispatch(&s,2051,P,len,0,0,0,res,0)==FL_OK && s.CslStatus==FL_EUNSUPPORTED) && s.Level==FL_OFF);   /* not a flash packet */
  len=pkt(P,7,1,2,0); CK((FlashLogicDispatch(&s,2051,P,len-5,0,0,0,res,0)==FL_OK && s.CslStatus==FL_EBADPARM));           /* descriptor past the end */
  CK((FlashLogicDispatch(&s,2051,P,31,0,0,0,res,0)==FL_OK && s.CslStatus==FL_EBADPARM) && (FlashLogicDispatch(&s,2051,0,0,0,0,0,res,0)==FL_OK && s.CslStatus==FL_EBADPARM));
  len=pkt(P,7,1,1,0); w64(P+96+12,9); CK((FlashLogicDispatch(&s,2051,P,len,0,0,0,res,0)==FL_OK && s.CslStatus==FL_EBADPARM) && s.Level==FL_OFF);   /* handle not resolvable */
  len=pkt(P,7,1,1,0); w32(P+28,17); CK((FlashLogicDispatch(&s,2051,P,512,0,0,0,res,0)==FL_OK && s.CslStatus==FL_EBADPARM));   /* too many buffers */
  len=pkt(P,7,1,1,0); w32(P+24,0xFFFFFFF0u); CK((FlashLogicDispatch(&s,2051,P,512,0,0,0,res,0)==FL_OK && s.CslStatus==FL_EBADPARM));   /* offset overflow */
  CK((FlashLogicDispatch(&s,2051,P,len,0,0,0,0,0)==FL_OK && s.CslStatus==FL_EBADPARM));                                    /* no resolver */
  { uint64_t r=1; CK(FlashLogicDispatch(&s,22,&r,4,0,0,0,0,0)==FL_EBADPARM); }
  { uint8_t b=5; uint32_t w=77; FlashLogicDispatch(&s,25,&b,1,0,0,0,0,0); FlashLogicDispatch(&s,26,&w,4,0,0,0,0,0); CK(s.Byte25==5 && s.Word26==77); }
  { uint8_t c[12]={0}; w32(c+8,3); FlashLogicDispatch(&s,2050,c,12,0,0,0,0,0); CK(s.TriggerType==3); }
  { uint8_t o[40]; memset(o,1,40); CK(FlashLogicDispatch(&s,6,0,0,o,40,&wr,0,0)==FL_OK && wr==40 && o[0]==0 && o[39]==0); }
  /* 0.2 logging: first three packets and the last one, 2050 payload, error of 2051 never returned */
  { FLASH_LOGIC t; uint8_t Q[512]; int i; FlashLogicInit(&t);
    for (i=0;i<6;i++){ len=pkt(Q,7,0,1,0); Q[4]=(uint8_t)i; CK(FlashLogicDispatch(&t,2051,Q,len,0,0,0,res,0)==FL_OK); }
    CK(t.CslPackets==6 && t.Raw[0][4]==0 && t.Raw[1][4]==1 && t.Raw[2][4]==2 && t.Raw[3][4]==5 && t.RawLen[3]==len);
    memset(Q,0xAB,512); CK(FlashLogicDispatch(&t,2051,Q,300,0,0,0,res,0)==FL_OK && t.RawLen[3]==300 && t.Raw[3][127]==0xAB && t.CslStatus!=FL_OK && t.LastError==0);
    CK(FlashLogicDispatch(&t,2051,Q,5,0,0,0,res,0)==FL_OK && t.RawLen[3]==5 && t.Raw[3][4]==0xAB && t.Raw[3][5]==0 && t.CslStatus==FL_EBADPARM);
    CK(FlashLogicDispatch(&t,2051,0,0,0,0,0,res,0)==FL_OK && t.RawLen[3]==0 && t.Raw[3][0]==0);
    CK(FlashLogicDispatch(&t,2050,Q,100,0,0,0,0,0)==FL_OK && t.Raw2050Len==100 && t.Raw2050[63]==0xAB && t.TriggerType==0xABABABABu);
    CK(FlashLogicDispatch(&t,2050,Q,3,0,0,0,0,0)==FL_OK && t.Raw2050Len==3 && t.Raw2050[2]==0xAB && t.Raw2050[3]==0); }
  /* 0.3: the real packet of CamX: InLen 116, offset of descriptor 0 at 116..119 */
  { FLASH_LOGIC t; uint8_t Q[512]; FlashLogicInit(&t);
    len=pkt(Q,7,1,1,0); CK(len==124); fire(0,3,100);
    CK(FlashLogicDispatch(&t,2051,Q,116,0,0,0,res,0)==FL_OK && t.CslStatus==FL_EBADPARM && t.Level==FL_OFF);     /* tail not known readable */
    t.CslAvail=119; CK(FlashLogicDispatch(&t,2051,Q,116,0,0,0,res,0)==FL_OK && t.CslStatus==FL_EBADPARM && t.Level==FL_OFF);
    t.CslAvail=120; CK(FlashLogicDispatch(&t,2051,Q,116,0,0,0,res,0)==FL_OK && t.CslStatus==FL_OK && t.Level==FL_HIGH && t.OffReq==103 && t.RawLen[2]==116);
    t.CslAvail=256; CK(t.Raw[2][116]==0 && t.CslOps[1]==3);
    FlashLogicDispatch(&t,24,0,0,0,0,0,0,0); CK(t.Level==FL_OFF);
    resolves=0; len=pkt(Q,7,0x7f,1,0); w64(Q+96+12,0xffff8c8ae3fc7220ull); CK(FlashLogicDispatch(&t,2051,Q,116,0,0,0,res,0)==FL_OK && t.CslStatus==FL_OK && resolves==0 && t.CslOps[3]==1 && t.Level==FL_OFF);   /* nop */
    len=pkt(Q,7,9,1,0); CK(FlashLogicDispatch(&t,2051,Q,116,0,0,0,res,0)==FL_OK && t.CslOps[4]==1);
    fire(0,2,0); len=pkt(Q,7,0,1,0); CK(FlashLogicDispatch(&t,2051,Q,116,0,0,0,res,0)==FL_OK && t.CslOps[0]==1 && t.Level==FL_OFF && t.CmdN==1);   /* init */
    fire(0,2,0); len=pkt(Q,7,1,1,0); w64(Q+96+12,9); CK(FlashLogicDispatch(&t,2051,Q,116,0,0,0,res,0)==FL_OK && t.CslStatus==FL_EBADPARM && t.Level==FL_OFF);   /* fire, handle bad */
    len=pkt(Q,7,1,1,0); CK(FlashLogicDispatch(&t,2051,Q,116,0,0,0,res,0)==FL_OK && t.Level==FL_LOW); }
  printf("%d checks, %d failed\n",n,bad); return bad!=0; }
