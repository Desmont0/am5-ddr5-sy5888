#include "../uefi/AdcV22.c"
static int mode,ticks,ack,writes,bad;
static UINT8 regs[2][256];
static EFI_STATUS EFIAPI mock(const EFI_SMBUS_HC_PROTOCOL *p, EFI_SMBUS_DEVICE_ADDRESS a,EFI_SMBUS_DEVICE_COMMAND c, EFI_SMBUS_OPERATION op,BOOLEAN pec,UINTN *len, VOID *data){
 int i=a.SmbusDeviceAddress==74;UINT8 *r=regs[i],*v=data;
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
 if(n==940000&&++ticks==7&&mode==1){regs[1][8]=8;regs[1][10]=2;}return 0;
}
static EFI_STATUS EFIAPI output(EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *p,CHAR16 *s){return 0;}
static EFI_STATUS EFIAPI tm(EFI_TIME *t,EFI_TIME_CAPABILITIES *c){return EFI_UNSUPPORTED;}
static EFI_STATUS EFIAPI inkey(EFI_SIMPLE_TEXT_INPUT_PROTOCOL *p,EFI_INPUT_KEY *k){return EFI_NOT_READY;}
static EFI_STATUS EFIAPI wr(EFI_FILE_PROTOCOL *p,UINTN *n,VOID *d){return mode==6?EFI_DEVICE_ERROR:0;}
static EFI_STATUS EFIAPI fl(EFI_FILE_PROTOCOL *p){return 0;}
static EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL o;
static EFI_SIMPLE_TEXT_INPUT_PROTOCOL in;
static EFI_BOOT_SERVICES bs;static EFI_RUNTIME_SERVICES rt;static EFI_SYSTEM_TABLE st;
static EFI_SMBUS_HC_PROTOCOL bus;static EFI_FILE_PROTOCOL f;
int test(void){
 o.OutputString=output;out=&o;in.ReadKeyStroke=inkey;bs.Stall=delay;rt.GetTime=tm;
 st.BootServices=&bs;st.RuntimeServices=&rt;st.ConIn=&in;
 file=&f;f.Write=wr;f.Flush=fl;bus.Execute=mock;mSmbusHc=&bus;recording=TRUE;
 for(mode=0;mode<7;mode++){
  faults=used=ack=writes=ticks=0;quiet=FALSE;
  for(int i=0;i<2;i++){
   dirty[i]=zero[i]=cleared[i]=sent[i]=seen[i]=last[i]=0;
   UINT8 *r=regs[i];r[60]=143;r[61]=97;r[59]=2;r[32]=207;r[37]=mode==5?180:120;r[38]=99;r[47]=94;r[21]=44;r[57]=i?90:0;r[50]=128;
   r[8]=mode==0?0:8;r[10]=mode==0?0:2;
  }
  int ok=run(&st,mode!=2);
  if(!restore()||bad||regs[0][48]||regs[1][48])return 10+mode;
  if(ok!=(mode!=3&&mode<5))return 20+mode;
  if(ack!=(mode&&mode<5?2:0))return 30+mode;
  if(mode==1&&(!seen[1]||first[1]!=8||seen[0]))return 40;
  if(mode==4&&(cleared[0]||seen[0]))return 41;
  if((mode==2||mode>=5)&&writes)return 42;
  if(ok&&ticks!=120)return 43;
 }
 return 0;
}
