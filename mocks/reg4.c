#include "../uefi/PmicV4.c"
static int count,bad,absent;
static EFI_STATUS EFIAPI mock(const EFI_SMBUS_HC_PROTOCOL *p, EFI_SMBUS_DEVICE_ADDRESS a,EFI_SMBUS_DEVICE_COMMAND c, EFI_SMBUS_OPERATION op,BOOLEAN pec,UINTN *len, VOID *data){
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
static EFI_STATUS EFIAPI wr(EFI_FILE_PROTOCOL*p,UINTN*n,VOID*d){if(!absent){int hits=0;for(int i=0;i+5<*n;i++)if(logbuf[i]==32 && logbuf[i+1]==48 && logbuf[i+2]==56 && logbuf[i+3]==32 && logbuf[i+4]==48 && logbuf[i+5]==65 && logbuf[i+6]==13)hits++;if(hits!=2||*n<470||*n>=4096)bad++;}return 0;}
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
 efi_main((VOID*)1,&st);

 scenario=1;keys=L"WY";kpos=0;efi_main((VOID*)1,&st);
 scenario=2;kpos=0;efi_main((VOID*)1,&st);
 scenario=3;absent=1;kpos=0;efi_main((VOID*)1,&st);
 return bad+2*(reset!=2)+4*(flushes!=15)+8*(ticks!=60)+16*(count!=1832)+32*(files!=16);
}
