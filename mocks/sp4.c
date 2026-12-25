#include "../uefi/PmicV4.c"
static int count,bad,absent;
static int pg=3,reads,writes,mode;
static UINT8 expected(int i){return i==2?18:(i/128*13+i%128);}
static EFI_STATUS EFIAPI mock(const EFI_SMBUS_HC_PROTOCOL *p, EFI_SMBUS_DEVICE_ADDRESS a,EFI_SMBUS_DEVICE_COMMAND c, EFI_SMBUS_OPERATION op,BOOLEAN pec,UINTN *len, VOID *data){
 if(a.SmbusDeviceAddress==0x50||a.SmbusDeviceAddress==0x52){
 if(*len!=1)bad++;
 if(op==EfiSmbusWriteByte){if(c!=11||*(UINT8*)data>7)bad++;pg=*(UINT8*)data;writes++;return 0;}
 if(op!=EfiSmbusReadByte)bad++;
 if(c==0)*(UINT8*)data=mode==3?0:0x51;
 else if(c==1)*(UINT8*)data=0x18;
 else if(c==11)*(UINT8*)data=pg;
 else if(c>=128){reads++;if(mode==1 && reads==333)return EFI_DEVICE_ERROR;*(UINT8*)data=expected(pg*128+c-128)^(mode==2 && reads==1600);}
 else bad++;
 return 0;
 }
 if(op!=EfiSmbusReadByte || *len!=1 || (a.SmbusDeviceAddress!=0x48 && a.SmbusDeviceAddress!=0x4a) || c>111 || c==55 || c==56 || absent)bad++;
 count++; *(UINT8*)data=c==8?8:c==10?2:c<64?baseline[c]:0;return EFI_SUCCESS;
}
static EFI_SMBUS_HC_PROTOCOL bus={.Execute=mock};
static EFI_STATUS EFIAPI locate(EFI_GUID*g,VOID*r,VOID**p){if(absent)return EFI_NOT_FOUND;*p=&bus;return 0;}
static EFI_STATUS EFIAPI msg(EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL*p,CHAR16*s){return 0;}
static EFI_STATUS EFIAPI clear(EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL*p){return 0;}
static EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL o={.OutputString=msg,.ClearScreen=clear};

static EFI_FILE_PROTOCOL file;
static int files=1,flushes,reset,kpos;
static int scenario,ticks; static CHAR16 *keys=L"MVCNCY"; static EFI_STATUS EFIAPI pause1(UINTN n){ticks++;return 0;}
static EFI_STATUS EFIAPI op(EFI_FILE_PROTOCOL*p,EFI_FILE_PROTOCOL**f,CHAR16*n,UINT64 m,UINT64 attr){
 *f=&file;if(n[4]=='.')return 0;
 int id=10*(n[5]-48)+n[6]-48;
 if(m==1)return id<=files?0:EFI_NOT_FOUND;
 if(id!=files+1)bad++; files++;return 0;
}
static EFI_STATUS EFIAPI closef(EFI_FILE_PROTOCOL*p){return 0;}
static EFI_STATUS EFIAPI flush(EFI_FILE_PROTOCOL*p){flushes++;return scenario==2 && flushes==14?EFI_DEVICE_ERROR:0;}
static EFI_STATUS EFIAPI wr(EFI_FILE_PROTOCOL*p,UINTN*n,VOID*d){if(*n!=1024)bad++;for(int i=0;i<1024;i++)if(((UINT8*)d)[i]!=expected(i))bad++;return 0;}
static EFI_STATUS EFIAPI volume(EFI_SIMPLE_FILE_SYSTEM_PROTOCOL*v,EFI_FILE_PROTOCOL**r){*r=&file;return 0;}
static EFI_SIMPLE_FILE_SYSTEM_PROTOCOL vol={.OpenVolume=volume};
static EFI_LOADED_IMAGE_PROTOCOL li;
static EFI_STATUS EFIAPI handle(EFI_HANDLE h,EFI_GUID*g,VOID**p){*p=h?(VOID*)&li:(VOID*)&vol;return 0;}
static EFI_STATUS EFIAPI waitkey(UINTN n,EFI_EVENT*e,UINTN*i){return 0;}
static EFI_STATUS EFIAPI readkey(EFI_SIMPLE_TEXT_INPUT_PROTOCOL*p,EFI_INPUT_KEY*k){k->UnicodeChar=keys[kpos]?keys[kpos++]:13;return 0;}
static VOID EFIAPI restart(EFI_RESET_TYPE t,EFI_STATUS s,UINTN n,VOID*d){if(scenario==0?(t!=EfiResetCold||flushes!=10):(scenario!=1||t!=EfiResetWarm||flushes!=12))bad++;reset++;}
static EFI_SIMPLE_TEXT_INPUT_PROTOCOL in={.ReadKeyStroke=readkey,.WaitForKey=(VOID*)1};
static EFI_RUNTIME_SERVICES rt={.ResetSystem=restart};
static EFI_BOOT_SERVICES b={.Stall=pause1,.LocateProtocol=locate,.HandleProtocol=handle,.WaitForEvent=waitkey};
static EFI_SYSTEM_TABLE st={.ConOut=&o,.BootServices=&b,.ConIn=&in,.RuntimeServices=&rt};
int test(void){
 file.Open=op;file.Write=wr;file.Flush=flush;file.Close=closef;

 out=&o;mSmbusHc=&bus;
 for(mode=0;mode<4;mode++){
   reads=writes=0;
   if(!dumpSpd((VOID*)1,&st,0x50)||pg!=3)bad++;
   if(!mode && (reads!=2048||writes!=17))bad++;
   if(mode==3 && writes)bad++;
 }
 mode=0;dumpSpd((VOID*)1,&st,0x52);
 return bad||pg!=3||flushes!=2||files!=3;
}
