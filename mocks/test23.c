#include "../uefi/QuietV23.c"
static int mode,ticks,ack,writes,bad;
static UINT8 regs[2][256];
static EFI_STATUS EFIAPI mock(const EFI_SMBUS_HC_PROTOCOL *p, EFI_SMBUS_DEVICE_ADDRESS a,EFI_SMBUS_DEVICE_COMMAND c, EFI_SMBUS_OPERATION op,BOOLEAN pec,UINTN *len, VOID *data){
 if(ticks>0&&ticks<180)bad++;int i=a.SmbusDeviceAddress==74;UINT8 *r=regs[i],*v=data;
 if(a.SmbusDeviceAddress!=72+2*i||*len!=1||pec)bad++;
 if(op==EfiSmbusReadByte){*v=r[c];return 0;}
 if(op!=EfiSmbusWriteByte)bad++;
 if(c==16&&*v==8){ack++;if(mode!=4)r[8]=r[10]=0;return 0;}
 if(c!=48||(*v!=128&&*v!=144&&*v!=168&&*v!=0))bad++;
 writes++;r[c]=*v;r[49]=74;
 if(mode==3&&*v==144&&i)return EFI_DEVICE_ERROR;
 return 0;
}
static EFI_STATUS EFIAPI delay(UINTN n){
 if(n==1000000&&++ticks==7&&mode==1){regs[1][8]=8;regs[1][10]=2;}return 0;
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
 for(mode=0;mode<9;mode++){
  pos=end=resetCount=0;f.SetPosition=seek;f.GetPosition=tell;f.Read=rd;f.Close=fl;rt.ResetSystem=reset;file=&f;recording=TRUE;faults=used=ack=writes=ticks=0;quiet=FALSE;
  for(int i=0;i<2;i++){
   expected[i]=dirty[i]=zero[i]=cleared[i]=sent[i]=seen[i]=0;
   UINT8 *r=regs[i];r[60]=143;r[61]=97;r[59]=2;r[32]=207;r[37]=mode==5?180:120;r[38]=99;r[47]=94;r[21]=44;r[57]=i?90:0;r[50]=128;
   r[8]=mode==0?0:8;r[10]=mode==0?0:2;
  }

  int on=mode==1||mode==2||mode==3||mode==8;
  int ok=prepare(&st,on);
  if(ok!=(mode<3||mode>6))return 20+mode;
  if(ok&&mode<2){if(!idle(&st)||ticks!=180)return 30+mode;}
  if(ok&&mode>=2){
   arm(&st,on?'C':'D');
   if(resetCount!=1||regs[0][48]!=(on?144:0))return 40;
   for(int i=0;i<2;i++){dirty[i]=0;expected[i]=0;}
   if(mode==8)regs[1][48]=0;
   regs[1][8]=8;regs[1][10]=2;
   if(!resume(&f,&st)||end==pos&&disk[end-1]!=10||dirty[0]||dirty[1]||regs[1][8]!=8)return 50+mode;
   if(regs[0][48]||regs[1][48])return 60+mode;
  }
  if(!restore()||bad||regs[0][48]||regs[1][48])return 10+mode;
  if((mode==0||mode==5||mode==6||mode==7)&&writes)return 70+mode;
 }
 return 0;
}
