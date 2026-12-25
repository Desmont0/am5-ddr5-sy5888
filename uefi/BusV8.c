// Adapted from Peter Hu's PmicTest, MIT (see LICENSE.txt), 67fc57a.
// Read-only screen dump. Logs to marked boot volume only. SMBus byte reads only.
#include <Uefi.h>
#include <Protocol/SmbusHc.h>
static EFI_SMBUS_HC_PROTOCOL *mSmbusHc;
static EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *out;

#include <Protocol/LoadedImage.h>
#include <Protocol/SimpleFileSystem.h>
static CHAR8 logbuf[4096];
static UINTN used;
static BOOLEAN recording;
static void say(CHAR16 *s){
 out->OutputString(out,s);
 if(recording)while(*s && used<sizeof(logbuf))logbuf[used++]=(CHAR8)*s++;
}
static void hex(UINT8 x){
 CHAR16 *digits=L"0123456789ABCDEF";
 CHAR16 buf[]={digits[x>>4],digits[x&15],0}; say(buf);
}
STATIC
UINT8
SmbusReadByte (
  IN  UINT8      SlaveAddr,
  IN  UINT8      Command,
  OUT EFI_STATUS *Status
  )
{
  EFI_SMBUS_DEVICE_ADDRESS  Slave = {0};
  UINTN                     Length;
  UINT8                     Data;

  if (mSmbusHc == NULL) {
    *Status = EFI_NOT_READY;
    return 0;
  }

  Slave.SmbusDeviceAddress = (SlaveAddr >> 1) & 0x7F;
  Length = 1;
  Data   = 0;

  *Status = mSmbusHc->Execute (
                       mSmbusHc,
                       Slave,
                       (UINTN)Command,
                       EfiSmbusReadByte,
                       FALSE,
                       &Length,
                       &Data
                       );
  if(Length!=1)*Status=EFI_DEVICE_ERROR; return Data;
}


static CHAR16 name[]=L"AMD_000.TXT";
static BOOLEAN save(EFI_BOOT_SERVICES *bs, EFI_HANDLE image){
 EFI_GUID li=EFI_LOADED_IMAGE_PROTOCOL_GUID, fs=EFI_SIMPLE_FILE_SYSTEM_PROTOCOL_GUID;
 EFI_LOADED_IMAGE_PROTOCOL *loader;
 EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *vol;
 EFI_FILE_PROTOCOL *root,*f;
 BOOLEAN ok=FALSE;
 if(EFI_ERROR(bs->HandleProtocol(image,&li,(VOID**)&loader))||
    EFI_ERROR(bs->HandleProtocol(loader->DeviceHandle,&fs,(VOID**)&vol))||
    EFI_ERROR(vol->OpenVolume(vol,&root)))return FALSE;
 if(EFI_ERROR(root->Open(root,&f,L"PMIC.LOG",EFI_FILE_MODE_READ,0)))goto done;
 f->Close(f);
 for(UINTN i=1;i<=999;i++){
   name[4]='0'+i/100;name[5]='0'+i/10%10;name[6]='0'+i%10;
   EFI_STATUS e=root->Open(root,&f,name,EFI_FILE_MODE_READ,0);
   if(!EFI_ERROR(e)){f->Close(f);continue;}
   if(e!=EFI_NOT_FOUND)break;
   if(EFI_ERROR(root->Open(root,&f,name,EFI_FILE_MODE_READ|EFI_FILE_MODE_WRITE|EFI_FILE_MODE_CREATE,0)))break;
   UINTN n=used;
   ok=f->Write(f,&n,logbuf)==EFI_SUCCESS && n==used && f->Flush(f)==EFI_SUCCESS;
   if(f->Close(f)!=EFI_SUCCESS)ok=FALSE;
   break;
 }
done:
 root->Close(root);
 return ok;
}
static CHAR16 key(EFI_SYSTEM_TABLE *st){
 EFI_INPUT_KEY k; UINTN idx;
 EFI_SIMPLE_TEXT_INPUT_PROTOCOL *in=st->ConIn;
 if(in && in->WaitForKey)
 while(!EFI_ERROR(st->BootServices->WaitForEvent(1,&in->WaitForKey,&idx))){
   if(!EFI_ERROR(in->ReadKeyStroke(in,&k)) && k.UnicodeChar)
     return k.UnicodeChar>='a'&&k.UnicodeChar<='z'?k.UnicodeChar-32:k.UnicodeChar;
 }
 return 13;
}


// MR numbers are decimal. Unknown, failed and unstable reads never imply unlocked.
static INT16 twice(UINT8 a,UINT8 r){
 EFI_STATUS e;
 UINT8 x=SmbusReadByte(a*2,r,&e);
 if(e!=EFI_SUCCESS)return -1;
 UINT8 y=SmbusReadByte(a*2,r,&e);
 return e==EFI_SUCCESS && x==y?x:-1;
}
static void raw(INT16 x){if(x<0)say(L"??");else hex((UINT8)x);}
static void flag(INT16 x,UINT8 bit){
 say(x<0?L"unknown":(x&(1u<<bit))?L"protected":L"bit clear");
}
#include <Protocol/I2cMaster.h>

#include <Protocol/PciIo.h>
#include <Protocol/CpuIo2.h>
#include <Protocol/DevicePath.h>
static EFI_CPU_IO2_PROTOCOL *cpu;
static UINT16 port;
static void path(EFI_BOOT_SERVICES *bs, EFI_HANDLE h){
 EFI_GUID dp=EFI_DEVICE_PATH_PROTOCOL_GUID;
 UINT8 *p=NULL;
 if(EFI_ERROR(bs->HandleProtocol(h,&dp,(VOID**)&p))||!p){say(L"no path");return;}
 for(UINTN n=0;n<96;){
   UINTN len=p[2]+256u*p[3];
   if(len<4||len>96-n){say(L"...");break;}
   for(UINTN j=0;j<len;j++)hex(p[j]);
   if(p[0]==127&&p[1]==255)break;
   n+=len;p+=len;
 }
}
static void inventory(EFI_BOOT_SERVICES *bs,BOOLEAN isSm){
 EFI_GUID sm=EFI_SMBUS_HC_PROTOCOL_GUID,ic=EFI_I2C_MASTER_PROTOCOL_GUID;
 EFI_GUID pci=EFI_PCI_IO_PROTOCOL_GUID,io=EFI_CPU_IO2_PROTOCOL_GUID;
 EFI_HANDLE *h=NULL;UINTN n=0;
 if(EFI_ERROR(bs->LocateHandleBuffer(ByProtocol,isSm?&sm:&ic,NULL,&n,&h))){
   say(isSm?L"No SMBus handle\r\n":L"No I2C handles\r\n");return;
 }
 for(UINTN i=0;i<n&&i<12;i++){
   VOID *p=NULL;
   if(isSm&&(EFI_ERROR(bs->HandleProtocol(h[i],&sm,&p))||p!=mSmbusHc))continue;
   say(isSm?L"SMB ":L"I2C ");hex(i);say(L" DP ");path(bs,h[i]);say(L"\r\n");
   EFI_PCI_IO_PROTOCOL *dev=NULL;
   if(EFI_ERROR(bs->HandleProtocol(h[i],&pci,(VOID**)&dev))||!dev)continue;
   UINT32 id=0;UINT8 rev=0;UINTN s,b,d,f;
   if(EFI_ERROR(dev->Pci.Read(dev,EfiPciIoWidthUint32,0,1,&id))||
      EFI_ERROR(dev->Pci.Read(dev,EfiPciIoWidthUint8,8,1,&rev)))continue;
   say(L"PCI ");hex(id>>8);hex(id);say(L":");hex(id>>24);hex(id>>16);say(L" rev ");hex(rev);
   if(!EFI_ERROR(dev->GetLocation(dev,&s,&b,&d,&f))){
     say(L" BDF ");hex(b);say(L":");hex(d);say(L".");hex(f);
   }
   say(L"\r\n");
   if(!isSm||id!=0x790b1022||rev!=0x71)continue;
   if(EFI_ERROR(bs->LocateProtocol(&io,NULL,(VOID**)&cpu))||!cpu)continue;
   // Linux i2c-piix4: KernCZ rev >= 51h uses FCH PM MMIO.
   UINT8 lo=0,hi=0;
   if(EFI_ERROR(cpu->Mem.Read(cpu,EfiCpuIoWidthUint8,0xfed80300,1,&lo))||
      EFI_ERROR(cpu->Mem.Read(cpu,EfiCpuIoWidthUint8,0xfed80301,1,&hi)))continue;
   say(L"FCH FED80300 bytes: ");hex(lo);say(L" ");hex(hi);
   if((lo&16)&&lo!=255&&hi>=4&&hi!=255){port=hi*256;say(L" Base: ");hex(hi);say(L"00");}
   say(L"\r\n");
 }
 bs->FreePool(h);
}
static void status(CHAR16 *label){
 if(!port)return;
 UINT8 offsets[]={0,3,4,0},v[4];
 say(label);
 for(int j=0;j<4;j++){
   if(EFI_ERROR(cpu->Io.Read(cpu,EfiCpuIoWidthUint8,port+offsets[j],1,v+j))){
     say(L" IO unavailable\r\n");port=0;return;
   }
 }
 for(int j=0;j<4;j++){say(L" ");hex(v[j]);}
 if(v[3]==255)say(L" invalid");
 else say(v[3]&1?L" busy":L" idle");
 say(L"\r\n");
}
EFI_STATUS EFIAPI efi_main(EFI_HANDLE image,EFI_SYSTEM_TABLE *st){
 EFI_GUID guid=EFI_SMBUS_HC_PROTOCOL_GUID;
 EFI_BOOT_SERVICES *bs=st->BootServices;
 out=st->ConOut;
 if(EFI_ERROR(bs->LocateProtocol(&guid,NULL,(VOID**)&mSmbusHc)))mSmbusHc=NULL;
 do{
   out->ClearScreen(out);used=0;recording=TRUE;port=0;
   say(L"AMD SMBus v8 | hex | reads only | no reset\r\n");
   inventory(bs,FALSE);inventory(bs,TRUE);
   if(port)say(L"Host samples: STS CMD ADDR8 STS | 50->A1, 52->A5\r\n");
   else say(L"Host registers unavailable or unsupported ID\r\n");
   status(L"Before ");
   if(mSmbusHc){
     for(UINT8 a=80;a<=82;a+=2){
       INT16 x=twice(a,0),y=twice(a,1);
       status(a==80?L"After50":L"After52");
       say(L"Hub ");hex(a);say(L" MR0/1 ");raw(x);raw(y);say(L"\r\n");
     }
     bs->Stall(100000);status(L"+100ms ");
   }else say(L"SMBus host unavailable\r\n");
   recording=FALSE;
   if(used<sizeof(logbuf)&&save(bs,image)){say(L"Saved: ");say(name);say(L"\r\n");}
   else say(L"SAVE FAILED. Take a photo.\r\n");
   say(L"R: repeat   ENTER: exit\r\n");
 }while(key(st)=='R');
 return EFI_SUCCESS;
}
