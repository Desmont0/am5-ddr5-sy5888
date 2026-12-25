#include "../uefi/SoftV25.c"
static int mode,ticks,ack,writes,bad;
static UINT8 regs[2][256];
static EFI_STATUS EFIAPI mock(const EFI_SMBUS_HC_PROTOCOL *p, EFI_SMBUS_DEVICE_ADDRESS a,EFI_SMBUS_DEVICE_COMMAND c, EFI_SMBUS_OPERATION op,BOOLEAN pec,UINTN *len, VOID *data){
 if(ticks>0&&ticks<180)bad++;int i=a.SmbusDeviceAddress==74;UINT8 *r=regs[i],*v=data;
 if(a.SmbusDeviceAddress!=72+2*i||*len!=1||pec)bad++;
 if(op==EfiSmbusReadByte){*v=r[c];return 0;}
 if(op!=EfiSmbusWriteByte)bad++;
 if((c!=34&&c!=38)||(*v!=98&&*v!=99)||r[c]!=(*v^1))bad++;
 writes++;
 if(mode==4&&writes==2)return 0;
 r[c]=*v;
 if(mode==3&&writes==3)return EFI_DEVICE_ERROR;
 return 0;
}
static EFI_STATUS EFIAPI delay(UINTN n){
 if(mode==5){regs[0][8]=8;regs[0][10]=2;}return 0;
}
static EFI_STATUS EFIAPI output(EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *p,CHAR16 *s){return 0;}
static EFI_STATUS EFIAPI tm(EFI_TIME *t,EFI_TIME_CAPABILITIES *c){return EFI_UNSUPPORTED;}
static EFI_STATUS EFIAPI inkey(EFI_SIMPLE_TEXT_INPUT_PROTOCOL *p,EFI_INPUT_KEY *k){return EFI_NOT_READY;}
static UINT8 disk[30000];static UINTN pos,end,resetCount;
static EFI_STATUS EFIAPI seek(EFI_FILE_PROTOCOL *p,UINT64 n){pos=n==~(UINT64)0?end:n;return 0;}
static EFI_STATUS EFIAPI tell(EFI_FILE_PROTOCOL *p,UINT64 *n){*n=pos;return 0;}
static EFI_STATUS EFIAPI rd(EFI_FILE_PROTOCOL *p,UINTN *n,VOID *d){for(int j=0;j<*n;j++)((UINT8*)d)[j]=disk[pos++];return 0;}
static VOID EFIAPI reset(EFI_RESET_TYPE ty,EFI_STATUS s,UINTN len,VOID *d){if(ty!=EfiResetWarm)bad++;resetCount++;}
static EFI_STATUS EFIAPI wr(EFI_FILE_PROTOCOL *p,UINTN *n,VOID *d){for(int j=0;j<*n;j++)disk[pos++]=((UINT8*)d)[j];end=pos;return mode==6?EFI_DEVICE_ERROR:0;}
static EFI_STATUS EFIAPI fl(EFI_FILE_PROTOCOL *p){return 0;}
static EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL o;
static EFI_SIMPLE_TEXT_INPUT_PROTOCOL in;
static EFI_BOOT_SERVICES bs;static EFI_RUNTIME_SERVICES rt;static EFI_SYSTEM_TABLE st;
static EFI_SMBUS_HC_PROTOCOL bus;static EFI_FILE_PROTOCOL f;
int test(void){
 o.OutputString=output;out=&o;in.ReadKeyStroke=inkey;bs.Stall=delay;rt.GetTime=tm;
 st.BootServices=&bs;st.RuntimeServices=&rt;st.ConIn=&in;
 file=&f;f.Write=wr;f.Flush=fl;bus.Execute=mock;mSmbusHc=&bus;recording=TRUE;
 for(mode=0;mode<12;mode++){
  pos=end=resetCount=0;f.SetPosition=seek;f.GetPosition=tell;f.Read=rd;f.Close=fl;rt.ResetSystem=reset;file=&f;recording=TRUE;faults=used=ack=writes=ticks=0;quiet=FALSE;
  for(int i=0;i<2;i++){

   UINT8 *r=regs[i];r[60]=143;r[61]=97;r[59]=2;r[32]=207;r[33]=120;r[34]=99;r[37]=mode==7?180:120;r[38]=99;r[39]=120;r[40]=99;r[47]=94;r[21]=44;r[57]=i?90:0;r[50]=128;
   r[8]=i?8:0;r[10]=i?2:0;
  }
  warning=0;for(int k=0;k<4;k++)touched[k]=0;
  if(mode==9||mode==10)regs[1][34]=98;
  if(mode==10)regs[1][38]=0x61;
  int ok=run(&st,mode==0?'A':mode==9||mode==10?'R':'B');
  if(bad)return 10+mode;
  if(mode==0||mode==9){
   if(!ok||!match(99)||writes!=(mode?1:8)||resetCount)return 30+mode;
  }else if(mode==1||mode==2||mode==8||mode==11){
   if(resetCount!=1||!match(98)||writes!=12)return 50+mode;
   if(mode==2||mode==8)regs[0][34]=regs[0][38]=99;
   if(mode==8)regs[1][34]=regs[1][38]=99;
   if(mode==11)regs[1][38]=0x60;
   int result=resume(&f,&st);
   if(mode==11){if(result||writes!=12)return 70;}
   else if(!result||!match(99)||writes!=(mode==8?12:mode==2?14:16))return 80+mode;
  }else{
   if(ok||resetCount)return 100+mode;
   if(mode>=6&&writes)return 120+mode;
   if(mode<6&&(!restore()||!match(99)))return 140+mode;
  }
  if(bad)return 160+mode;
 }
 return 0;
}
