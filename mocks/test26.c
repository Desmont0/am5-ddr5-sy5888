#include "../uefi/WinV26.c"
static int mode,ticks,writes,bad;
static UINT8 regs[2][256];
static EFI_STATUS EFIAPI mock(const EFI_SMBUS_HC_PROTOCOL *p, EFI_SMBUS_DEVICE_ADDRESS a,EFI_SMBUS_DEVICE_COMMAND c, EFI_SMBUS_OPERATION op,BOOLEAN pec,UINTN *len, VOID *data){
 if(ticks>0&&ticks<180)bad++;int i=a.SmbusDeviceAddress==74;UINT8 *r=regs[i],*v=data;
 if(a.SmbusDeviceAddress!=72+2*i||*len!=1||pec)bad++;
 if(op==EfiSmbusReadByte){*v=r[c];return 0;}
 if(op!=EfiSmbusWriteByte)bad++;
 if((c!=34&&c!=38)||(*v<96||*v>99)||(r[c]&252)!=(*v&252))bad++;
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
static CHAR16 choice;static EFI_STATUS EFIAPI inkey(EFI_SIMPLE_TEXT_INPUT_PROTOCOL *p,EFI_INPUT_KEY *k){k->UnicodeChar=choice;choice=13;return 0;}
static UINT8 disk[30000];static UINTN pos,end;
static EFI_STATUS EFIAPI wr(EFI_FILE_PROTOCOL *p,UINTN *n,VOID *d){for(int j=0;j<*n;j++)disk[pos++]=((UINT8*)d)[j];end=pos;return mode==6||(mode==14&&writes)?EFI_DEVICE_ERROR:0;}
static EFI_STATUS EFIAPI fl(EFI_FILE_PROTOCOL *p){return 0;}
static EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL o;
static EFI_SIMPLE_TEXT_INPUT_PROTOCOL in;
static EFI_BOOT_SERVICES bs;static EFI_RUNTIME_SERVICES rt;static EFI_SYSTEM_TABLE st;
static EFI_SMBUS_HC_PROTOCOL bus;static EFI_FILE_PROTOCOL f;

static EFI_LOADED_IMAGE_PROTOCOL loaded;
static EFI_SIMPLE_FILE_SYSTEM_PROTOCOL fs;
static EFI_HANDLE handles[2];
static UINT8 bytes[256];
static int started,preload,atStart;
static EFI_STATUS EFIAPI clear(EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *p){return 0;}
static EFI_STATUS EFIAPI wait(UINTN n,EFI_EVENT *events,UINTN *index){*index=0;return 0;}
static EFI_STATUS EFIAPI locate(EFI_GUID *g,VOID *d,VOID **p){*p=&bus;return 0;}
static EFI_STATUS EFIAPI volume(EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *v,EFI_FILE_PROTOCOL **r){*r=&f;return 0;}
static EFI_STATUS EFIAPI op(EFI_FILE_PROTOCOL *p,EFI_FILE_PROTOCOL **h,CHAR16 *name,UINT64 m,UINT64 a){
 *h=&f;return name[1]=='2'&&m==1?EFI_NOT_FOUND:0;
}
static EFI_STATUS EFIAPI hp(EFI_HANDLE h,EFI_GUID *g,VOID **p){
 *p=h==&st?(VOID*)&loaded:h==&fs?(VOID*)&fs:(VOID*)bytes;return 0;
}
static EFI_STATUS EFIAPI list(EFI_LOCATE_SEARCH_TYPE s,EFI_GUID *g,VOID *key,UINTN *cnt,EFI_HANDLE **p){*cnt=mode==12?2:1;*p=handles;return 0;}
static EFI_STATUS EFIAPI freep(VOID *p){return 0;}
static EFI_STATUS EFIAPI loadwin(BOOLEAN b,EFI_HANDLE parent,EFI_DEVICE_PATH_PROTOCOL *dp,VOID *src,UINTN n,EFI_HANDLE *child){
 if(writes||src||b||parent!=&st)bad++;
 UINT8 *node=((UINT8*)dp)+sizeof(HARDDRIVE_DEVICE_PATH);
 if(node[0]!=4||node[1]!=4||node[2]!=4+sizeof(path)||node[4+sizeof(path)]!=127)bad++;
 for(int i=0;i<sizeof(path);i++)if(node[i+4]!=((UINT8*)path)[i])bad++;
 if(mode==13)return EFI_SECURITY_VIOLATION;
 *child=&bus;preload++;return 0;
}
static EFI_STATUS EFIAPI startwin(EFI_HANDLE h,UINTN *n,CHAR16 **d){
 if(!preload||h!=&bus||file||!end)bad++;
 started++;atStart=regs[0][34];
 if(!match(atStart))bad++;
 return EFI_ABORTED;
}
int test(void){
 o.OutputString=output;o.ClearScreen=clear;st.ConOut=&o;in.ReadKeyStroke=inkey;in.WaitForKey=&o;bs.WaitForEvent=wait;bs.Stall=delay;rt.GetTime=tm;
 st.BootServices=&bs;st.RuntimeServices=&rt;st.ConIn=&in;
 f.Open=op;f.Close=fl;f.Write=wr;f.Flush=fl;bus.Execute=mock;
 fs.OpenVolume=volume;loaded.DeviceHandle=&fs;
 bs.LocateProtocol=locate;bs.HandleProtocol=hp;bs.LocateHandleBuffer=list;bs.FreePool=freep;
 bs.LoadImage=loadwin;bs.StartImage=startwin;bs.UnloadImage=freep;
 HARDDRIVE_DEVICE_PATH *hd=(VOID*)bytes;
 hd->Header.Type=4;hd->Header.SubType=1;hd->Header.Length[0]=sizeof(*hd);hd->SignatureType=2;hd->MBRType=2;hd->PartitionNumber=1;
 bytes[sizeof(*hd)]=127;bytes[sizeof(*hd)+1]=255;bytes[sizeof(*hd)+2]=4;
 for(mode=0;mode<17;mode++){
  for(int j=0;j<16;j++)hd->Signature[j]=((UINT8*)&esp)[j];
  if(mode==11)hd->Signature[0]^=1;
  for(int k=0;k<4;k++)touched[k]=0;
  recording=quiet=FALSE;file=NULL;faults=used=writes=pos=end=started=preload=atStart=0;
  for(int i=0;i<2;i++){
   UINT8 *r=regs[i];r[60]=143;r[61]=97;r[59]=2;r[32]=207;r[33]=120;r[34]=99;r[37]=mode==7?180:120;r[38]=99;r[39]=120;r[40]=99;r[47]=94;r[21]=44;r[57]=i?90:0;r[50]=128;
   r[8]=i?8:0;r[10]=i?2:0;
   if(mode==8||mode==9||mode==10)r[34]=r[38]=98;
  }
  choice=mode==0?'B':mode==1?'C':mode==2?'D':mode==8?'A':mode==9?'R':mode==10?'W':mode==15?13:'B';
  if(mode==16)regs[1][34]=0x52;
  efi_main(&st,&st);
  if(bad)return 10+mode;
  if(started!=(mode<=2||mode==8||mode==10))return 30+mode;
  if(mode<=2&&atStart!=98-mode)return 50+mode;
  if(mode==8&&atStart!=99)return 59;
  if(mode==10&&(!match(98)||writes))return 60;
  if(mode!=10&&mode!=16&&!match(99))return 70+mode;
  if((mode==6||mode==7||(mode>=11&&mode!=14))&&writes)return 100+mode;
  if(mode==9&&writes!=4)return 123;
  if(mode==16&&regs[1][34]!=0x52)return 124;
 }
 return 0;
}
