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


static CHAR16 name[]=L"HUBS000.TXT";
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
static void inspect(UINT8 a){
 say(L"\r\nHub 0x");hex(a);
 INT16 hi=twice(a,0),lo=twice(a,1);
 say(L"  MR0/1=");raw(hi);raw(lo);
 if(hi!=0x51||lo!=0x18){say(L"  Unknown ID / read error. Skipped.\r\n");return;}
 INT16 rev=twice(a,2),bank=twice(a,3),id=twice(a,4);
 say(L"  SPD5118  MR2 revision=");raw(rev);
 say(L"\r\nMR3/4 vendor=");raw(bank);say(L" ");raw(id);
 if(bank>=0 && id>=0 && (bank&127)==6 && (id&127)==0x32)
   say(L"  Montage (consistent with M88SPD5118)");
 say(L"\r\n");
 INT16 l=twice(a,12),h=twice(a,13),state=twice(a,48);
 say(L"MR12=");raw(l);say(L" MR13=");raw(h);say(L" MR48=");raw(state);
 say(L"  WP override: ");say(state<0?L"unknown":(state&4)?L"on":L"off");
 say(L"\r\n64-byte blocks 0..15: ");
 for(UINT8 i=0;i<16;i++){
   INT16 m=i<8?l:h;
   say(m<0?L"?":(m&(1u<<(i%8)))?L"P":L"-");
 }
 say(L"\r\nPMIC ID (block 3): ");flag(l,3);
 say(L"   CRC (block 7): ");flag(l,7);say(L"\r\n");
}
EFI_STATUS EFIAPI efi_main(EFI_HANDLE image,EFI_SYSTEM_TABLE *st){
 EFI_GUID guid=EFI_SMBUS_HC_PROTOCOL_GUID;
 EFI_BOOT_SERVICES *bs=st->BootServices;
 out=st->ConOut;
 if(EFI_ERROR(bs->LocateProtocol(&guid,NULL,(VOID**)&mSmbusHc)))mSmbusHc=NULL;
 do{
   out->ClearScreen(out);used=0;recording=TRUE;
   say(L"SPD Hub v5 | SMBus reads only | raw values in hex\r\n");
   say(L"P protected, - protection bit clear, ? unavailable or unstable\r\n");
   if(mSmbusHc){inspect(0x50);inspect(0x52);}
   else say(L"SMBus host unavailable.\r\n");
   say(L"\r\nNo write test. A clear bit alone does not guarantee write access.\r\n");
   recording=FALSE;
   if(used<sizeof(logbuf)&&save(bs,image)){say(L"Saved: ");say(name);say(L"\r\n");}
   else say(L"SAVE FAILED. Take a photo.\r\n");
   say(L"R: repeat   ENTER: exit\r\n");
 }while(key(st)=='R');
 return EFI_SUCCESS;
}
