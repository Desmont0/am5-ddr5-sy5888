#include "../uefi/SequenceV12.c"
static char trace[100]; static int count,bad,absent;
static int pg=3,reads,writes,mode;
static UINT8 expected(int i){return i==2?18:(i/128*13+i%128);}
static EFI_STATUS EFIAPI mock(const EFI_SMBUS_HC_PROTOCOL *p, EFI_SMBUS_DEVICE_ADDRESS a,EFI_SMBUS_DEVICE_COMMAND c, EFI_SMBUS_OPERATION op,BOOLEAN pec,UINTN *len, VOID *data){
 UINTN addr=a.SmbusDeviceAddress;
 if((addr!=80&&addr!=82&&addr!=72&&addr!=74)||op!=EfiSmbusReadByte||*len!=1)bad++;
 if(count<99)trace[count++]=addr<80?80:84;else bad++;
 switch(c){
 case 26: *(UINT8*)data=mode;break;case 49: *(UINT8*)data=addr==80?0x24:0xfc;break;case 50: *(UINT8*)data=addr==80?2:31;break;case 8:case 10:break;case 0:*(UINT8*)data=81;break;
 case 1:*(UINT8*)data=24;break;
 case 2:*(UINT8*)data=21;break;
 case 3:*(UINT8*)data=134;break;
 case 4:*(UINT8*)data=50;break;
 case 12:if(mode)return EFI_DEVICE_ERROR;*(UINT8*)data=addr==80?8:128;break;
 case 13:*(UINT8*)data=mode?reads++:0;break;
 case 11:case 18:case 27:case 48:*(UINT8*)data=0;break;
 default:bad++;
 }
 return 0;
}
static int has(char *s){for(int i=0;i<used;i++){int j=0;while(i+j<used && s[j] && logbuf[i+j]==s[j])j++;if(!s[j])return 1;}return 0;}
static EFI_SMBUS_HC_PROTOCOL bus={.Execute=mock};
static EFI_GUID smg=EFI_SMBUS_HC_PROTOCOL_GUID,pguid=EFI_PCI_IO_PROTOCOL_GUID;
static int ios,flags,variant,ops;
static EFI_STATUS EFIAPI mem(EFI_CPU_IO2_PROTOCOL*p,EFI_CPU_IO_PROTOCOL_WIDTH w,UINT64 a,UINTN n,VOID*v){
 if(a!=0xfed80300&&a!=0xfed80301)bad++;
 *(UINT8*)v=a&1?11:247;return 0;
}
static EFI_STATUS EFIAPI io(EFI_CPU_IO2_PROTOCOL*p,EFI_CPU_IO_PROTOCOL_WIDTH w,UINT64 a,UINTN n,VOID*v){
 ios++;if(a!=0xb00&&a!=0xb03&&a!=0xb04)bad++;
 *(UINT8*)v=(variant==3&&ios==3)||(variant==4&&ios==5)?1:flags;return 0;
}
static EFI_STATUS EFIAPI ack(EFI_CPU_IO2_PROTOCOL*p,EFI_CPU_IO_PROTOCOL_WIDTH w,UINT64 a,UINTN n,VOID*v){
 if(a!=0xb00||w!=EfiCpuIoWidthUint8||n!=1||*(UINT8*)v!=flags||!flags||(flags&~6))bad++;
 ops++;if(variant!=5)flags=0;return 0;
}
static EFI_CPU_IO2_PROTOCOL cp={.Io.Write=ack,.Mem.Read=mem,.Io.Read=io};
static EFI_STATUS EFIAPI cfg(EFI_PCI_IO_PROTOCOL*p,EFI_PCI_IO_PROTOCOL_WIDTH w,UINT32 off,UINTN n,VOID*v){
 if(off==8)*(UINT8*)v=mode?0x70:0x71;else *(UINT32*)v=0x790b1022;return 0;
}
static EFI_STATUS EFIAPI loc(EFI_PCI_IO_PROTOCOL*p,UINTN*s,UINTN*b,UINTN*d,UINTN*f){*s=*b=*f=0;*d=20;return 0;}
static EFI_PCI_IO_PROTOCOL pc={.Pci.Read=cfg,.GetLocation=loc};
static EFI_STATUS EFIAPI locate(EFI_GUID*g,VOID*r,VOID**p){if(absent)return EFI_NOT_FOUND;*p=g->Data1==smg.Data1?(VOID*)&bus:(VOID*)&cp;return 0;}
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
static EFI_STATUS EFIAPI flush(EFI_FILE_PROTOCOL*p){flushes++;return variant==6 && flushes==2?EFI_DEVICE_ERROR:0;}
static EFI_STATUS EFIAPI wr(EFI_FILE_PROTOCOL*p,UINTN*n,VOID*d){return 0;}
static EFI_STATUS EFIAPI volume(EFI_SIMPLE_FILE_SYSTEM_PROTOCOL*v,EFI_FILE_PROTOCOL**r){*r=&file;return 0;}
static EFI_SIMPLE_FILE_SYSTEM_PROTOCOL vol={.OpenVolume=volume};
static EFI_LOADED_IMAGE_PROTOCOL li;
static EFI_STATUS EFIAPI handle(EFI_HANDLE h,EFI_GUID*g,VOID**p){if(h==(VOID*)2){if(g->Data1==smg.Data1)*p=&bus;else if(g->Data1==pguid.Data1)*p=&pc;else return EFI_NOT_FOUND;return 0;}*p=h?(VOID*)&li:(VOID*)&vol;return 0;}
static EFI_STATUS EFIAPI waitkey(UINTN n,EFI_EVENT*e,UINTN*i){*i=n==2&&variant==7;return 0;}
static EFI_STATUS EFIAPI readkey(EFI_SIMPLE_TEXT_INPUT_PROTOCOL*p,EFI_INPUT_KEY*k){k->UnicodeChar=keys[kpos]?keys[kpos++]:13;return 0;}
static VOID EFIAPI restart(EFI_RESET_TYPE t,EFI_STATUS s,UINTN n,VOID*d){if(t!=EfiResetWarm||flushes!=2||!has("END STS"))bad++;reset++;}
static EFI_SIMPLE_TEXT_INPUT_PROTOCOL in={.ReadKeyStroke=readkey,.WaitForKey=(VOID*)1};
static EFI_STATUS EFIAPI gt(EFI_TIME*t,EFI_TIME_CAPABILITIES*c){t->Hour=0;t->Minute=0;t->Second=0;return 0;}
static EFI_STATUS EFIAPI ce(UINT32 type,EFI_TPL tpl,EFI_EVENT_NOTIFY f,VOID*d,EFI_EVENT*e){*e=(VOID*)2;return 0;}
static EFI_STATUS EFIAPI se(EFI_EVENT e,EFI_TIMER_DELAY t,UINT64 n){ticks=n/10000000;return 0;}
static EFI_STATUS EFIAPI cl(EFI_EVENT e){return 0;}
static EFI_RUNTIME_SERVICES rt={.GetTime=gt,.ResetSystem=restart};
static EFI_STATUS EFIAPI lh(EFI_LOCATE_SEARCH_TYPE t, EFI_GUID*g,VOID*k,UINTN*n,EFI_HANDLE**h){static EFI_HANDLE a=(VOID*)2;*h=&a;*n=1;return EFI_SUCCESS;}
static EFI_STATUS EFIAPI fp(VOID*x){return 0;}
static EFI_STATUS EFIAPI ph(EFI_HANDLE h,EFI_GUID***p,UINTN*n){static EFI_GUID g=EFI_SMBUS_HC_PROTOCOL_GUID;static EFI_GUID *a=&g;*p=&a;*n=1;return 0;}
static EFI_BOOT_SERVICES b={.LocateHandleBuffer=lh,.FreePool=fp,.ProtocolsPerHandle=ph,.CreateEvent=ce,.SetTimer=se,.CloseEvent=cl,.Stall=pause1,.LocateProtocol=locate,.HandleProtocol=handle,.WaitForEvent=waitkey};
static EFI_SYSTEM_TABLE st={.ConOut=&o,.BootServices=&b,.ConIn=&in,.RuntimeServices=&rt};




int test(void){
 file.Open=op;file.Write=wr;file.Flush=flush;file.Close=closef;
 CHAR16 k[]={65,89,0}; keys=k;
 char *expectedSeq[]={"PPPP","TTTTTTTTTTTT","PPPPTTTTTTTTTTTT","TTTTTTTTTTTTPPPP",""};
 for(int i=0;i<9;i++){
   k[0]=65+i%5; k[1]=i==8?78:89;variant=i;mode=0;
   reset=kpos=flushes=ticks=count=0;files=1;
   efi_main((VOID*)1,&st);
   if(reset!=(i<6)||ticks!=(i==8?0:1)||ops)return i+20;
   if(i<5){
     int pos=0;char *x=expectedSeq[i];
     for(int j=0;j<2;j++)for(int t=0;x[t];t++)if(trace[pos++]!=x[t])return i+40;
     if(count!=pos||flushes!=2)return 50+i;
     if(i>0&&i<4&&(!has("34.25 C")||!has("-0.25 C")))return 60+i;
   }
 }
 return bad;
}
