#include "../uefi/MapV21.c"
#include <Protocol/PciIo.h>
#include <Protocol/CpuIo2.h>
static UINT8 refs[2][1024]={
#include "testA21.h"
,
#include "testB21.h"
}; static int pages[2];static char trace[100]; static int count,bad,absent;
static int ticks;static int pg=3,reads,writes,mode;
static UINT8 expected(int i){return i==2?18:(i/128*13+i%128);}
static EFI_STATUS EFIAPI mock(const EFI_SMBUS_HC_PROTOCOL *p, EFI_SMBUS_DEVICE_ADDRESS a,EFI_SMBUS_DEVICE_COMMAND c, EFI_SMBUS_OPERATION op,BOOLEAN pec,UINTN *len, VOID *data){
 UINTN addr=a.SmbusDeviceAddress;
 if(addr==80||addr==82){
 int j=addr==82;
 if(op==EfiSmbusWriteByte){if(c!=11||*(UINT8*)data>7)bad++;pages[j]=*(UINT8*)data;return 0;}
 if(op!=EfiSmbusReadByte)bad++;
 if(mode==7&&c==145&&pages[j]==4)return EFI_DEVICE_ERROR;
 *(UINT8*)data=c==0?(mode==8?0:81):c==1?24:c==11?pages[j]:refs[mode==9?0:j^(mode==2)][128*pages[j]+c-128];
 return 0;}
 if((addr!=72&&addr!=74)||*len!=1||c==55||c==56||c>=112)bad++;
 if(mode==14&&c==25)return EFI_DEVICE_ERROR; if(mode==15&&c==32){*(UINT8*)data=206;return 0;} int bit=addr==72?1:2;
 if(op==EfiSmbusWriteByte){
   if(c!=16||*(UINT8*)data!=8||!(pg&bit))bad++;
   writes++;
   if(mode==7)return EFI_DEVICE_ERROR;
   if(mode!=5)pg&=~bit;
   return 0;
 }
 if(op!=EfiSmbusReadByte)bad++;
 int x=0;
 switch(c){case 57:x=(addr==74 && (mode==1||ticks>=30))?90:0;break;case 65:if(mode==2)return EFI_DEVICE_ERROR;break;
 case 60:x=mode==4?1:143;break;case 61:x=97;break;case 59:x=2;break;
 case 34:case 40:x=99;break;case 44:x=32;break;case 45:x=34;break;case 64:x=mode==10?199:0;break;case 88:x=mode==10?147:0;break;case 32:x=207;break;case 37:x=120;break;case 38:x=99;break;case 47:x=94;break;case 21:x=44;break;
 case 8:x=pg&bit?8:0;break;case 10:x=pg&bit?2:0;if(mode==8)x=1;break;
 }
 if(mode==9&&writes&&ticks>=4)pg=1;
 *(UINT8*)data=x;return 0;
}static int has(char *s){for(int i=0;i<used;i++){int j=0;while(i+j<used && s[j] && logbuf[i+j]==s[j])j++;if(!s[j])return 1;}return 0;}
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
static int delay; static int scenario; static CHAR16 *keys=L"MVCNCY"; static EFI_STATUS EFIAPI pause1(UINTN n){delay+=n;ticks++;return 0;}
static char rows[20][10]; static int id;static EFI_STATUS EFIAPI rd(EFI_FILE_PROTOCOL*p,UINTN*n,VOID*d){for(int j=0;j<10;j++)((char*)d)[j]=rows[id][j];return 0;}
static EFI_STATUS EFIAPI pos(EFI_FILE_PROTOCOL*p,UINT64 n){if(n!=3)bad++;return 0;}
static EFI_STATUS EFIAPI op(EFI_FILE_PROTOCOL*p,EFI_FILE_PROTOCOL**f,CHAR16*n,UINT64 m,UINT64 attr){
 *f=&file;if(n[4]=='.')return 0;
 id=10*(n[5]-48)+n[6]-48;
 if(m==1||m==3)return id<=files?0:EFI_NOT_FOUND;
 if(id!=files+1)bad++; files++;return 0;
}
static EFI_STATUS EFIAPI closef(EFI_FILE_PROTOCOL*p){return 0;}
static EFI_STATUS EFIAPI flush(EFI_FILE_PROTOCOL*p){flushes++;return variant==6 && flushes==2?EFI_DEVICE_ERROR:0;}
static EFI_STATUS EFIAPI wr(EFI_FILE_PROTOCOL*p,UINTN*n,VOID*d){if(*n==1)rows[id][3]=*(char*)d;else for(int j=0;j<10;j++)rows[id][j]=((char*)d)[j];return 0;}
static EFI_STATUS EFIAPI volume(EFI_SIMPLE_FILE_SYSTEM_PROTOCOL*v,EFI_FILE_PROTOCOL**r){*r=&file;return 0;}
static EFI_SIMPLE_FILE_SYSTEM_PROTOCOL vol={.OpenVolume=volume};
static EFI_LOADED_IMAGE_PROTOCOL li;
static EFI_STATUS EFIAPI handle(EFI_HANDLE h,EFI_GUID*g,VOID**p){if(h==(VOID*)2){if(g->Data1==smg.Data1)*p=&bus;else if(g->Data1==pguid.Data1)*p=&pc;else return EFI_NOT_FOUND;return 0;}*p=h?(VOID*)&li:(VOID*)&vol;return 0;}
static EFI_STATUS EFIAPI waitkey(UINTN n,EFI_EVENT*e,UINTN*i){*i=n==2&&mode!=5;return 0;}
static EFI_STATUS EFIAPI readkey(EFI_SIMPLE_TEXT_INPUT_PROTOCOL*p,EFI_INPUT_KEY*k){k->UnicodeChar=keys[kpos]?keys[kpos++]:13;return 0;}
static VOID EFIAPI restart(EFI_RESET_TYPE t,EFI_STATUS s,UINTN n,VOID*d){if(t!=EfiResetWarm||!has("PRE-WARM"))bad++;reset++;}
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
 file.Read=rd;file.SetPosition=pos;file.Open=op;file.Write=wr;file.Flush=flush;file.Close=closef;
 files=0;
 for(int i=1;i<=9;i++){
   mode=variant=i;keys=i==5?L"":L"M";pages[0]=3;pages[1]=0;
   delay=reset=reads=kpos=flushes=count=writes=ticks=0;absent=0;
   efi_main((VOID*)1,&st);
   if(pages[0]!=3||pages[1]||reset||writes||bad||used>=sizeof(logbuf))return 20+i;
   if(i==1&&!has("First valid"))return 41;
   if(i==2&&!has("SWAPPED"))return 42;
   if(i==3&&!has("Same positions"))return 43;
   if(i>=4&&i!=6&&logbuf[3]!='-')return 50+i;
   if(i==7&&!has("repeat failed"))return 67;
   if(i==9&&!has("Pair not verified"))return 69;
 }
 return 0;
}
