// Adapted from Peter Hu's PmicTest, MIT (see LICENSE.txt), 67fc57a.
// Read-only screen dump. Logs to marked boot volume only. No SMBus writes.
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


static CHAR16 name[]=L"TEST000.TXT";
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


static unsigned errors;
static void byteAt(UINT8 a, UINT8 r){
 EFI_STATUS e;
 UINT8 v=SmbusReadByte(a*2,r,&e);
 if(e){errors++;say(L"--");}else hex(v);
}
static void sample(CHAR16 *stage){
 say(stage);
 for(UINT8 a=0x48;a<=0x4a;a+=2){
   say(L"  ");hex(a);say(L": ");byteAt(a,8);say(L"/");byteAt(a,10);
 }
 say(L"\r\n");
}
static void scan(UINT8 a){
 say(L"Scan ");hex(a);say(L"\r\n");
 for(UINT8 r=0;r<64;r++){
   if(!(r%16)){say(L"R");hex(r);say(L"  ");}
   if(r==55||r==56)say(L"xx");else byteAt(a,r);
   say(r%16==15?L"\r\n":L" ");
 }
}
EFI_STATUS EFIAPI efi_main(EFI_HANDLE image,EFI_SYSTEM_TABLE *st){
 EFI_GUID guid=EFI_SMBUS_HC_PROTOCOL_GUID;
 EFI_BOOT_SERVICES *bs=st->BootServices;
 out=st->ConOut;
 if(EFI_ERROR(bs->LocateProtocol(&guid,NULL,(VOID**)&mSmbusHc)))mSmbusHc=NULL;
 out->ClearScreen(out);used=0;recording=TRUE;errors=0;
 say(L"PMIC v6 | Read only | R08/R0A | -- error, xx skipped\r\n");
 if(mSmbusHc){
   sample(L"Entry    ");sample(L"Repeat   ");
   bs->Stall(1000000);sample(L"After 1s ");
   if(!errors){
     scan(0x48);sample(L"After 48 ");
     scan(0x4a);sample(L"After 4A ");
     for(int i=0;i<10;i++)bs->Stall(1000000);
     sample(L"After 10s");
   }
 }else{errors++;say(L"SMBus unavailable\r\n");}
 say(errors?L"Incomplete. Read errors.\r\n":L"All reads OK.\r\n");
 recording=FALSE;
 if(used<sizeof(logbuf)&&save(bs,image)){
   say(L"Saved: ");say(name);say(L"\r\n");
   say(L"P: power off (Y confirms) | ENTER: exit\r\n");
   if(key(st)=='P'){
     say(L"Power off now? Y confirms, other key exits.\r\n");
     if(key(st)=='Y')st->RuntimeServices->ResetSystem(EfiResetShutdown,EFI_SUCCESS,0,NULL);
   }
 }else{say(L"Save failed. Take a photo. ENTER: exit\r\n");key(st);}
 return EFI_SUCCESS;
}
