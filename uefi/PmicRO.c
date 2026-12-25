// Adapted from Peter Hu's PmicTest, MIT (see LICENSE.txt), 67fc57a.
// Read-only screen dump. No writes to SMBus, storage or boot variables.
#include <Uefi.h>
#include <Protocol/SmbusHc.h>
static EFI_SMBUS_HC_PROTOCOL *mSmbusHc;
static EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *out;
static void say(CHAR16 *s){out->OutputString(out,s);}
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
  return Data;
}

EFI_STATUS EFIAPI efi_main(EFI_HANDLE image, EFI_SYSTEM_TABLE *st){
 EFI_GUID guid=EFI_SMBUS_HC_PROTOCOL_GUID;
 EFI_BOOT_SERVICES *bs=st->BootServices;
 out=st->ConOut;
 out->ClearScreen(out);
 say(L"DDR5 PMIC | SMBus byte reads only | No unlock or programming\r\n");
 EFI_STATUS status=bs->LocateProtocol(&guid,NULL,(VOID**)&mSmbusHc);
 if(EFI_ERROR(status)||!mSmbusHc){
   say(L"EFI SMBus host protocol unavailable. No bus access.\r\n");
 }else{
   say(L"First host: 48, 4A. 7-bit addresses. -- = read failed.\r\n");
   for(UINT8 a=0x48;a<=0x4a;a+=2){
     UINT8 v=SmbusReadByte(a*2,0x39,&status);
     if(EFI_ERROR(status))continue;
     say(L"\r\nAddress ");hex(a);say(L"  R39=");hex(v);
     if(a!=0x48 && a!=0x4a){say(L"  probe only\r\n");continue;}
     say(L"\r\n");
     for(UINT8 r=0;r<0x40;r++){
       if(!(r%16)){say(L"R");hex(r);say(L"  ");}
       if(r==0x37||r==0x38)say(L"xx");
       else if(r==0x39)hex(v);
       else {
         UINT8 b=SmbusReadByte(a*2,r,&status);
         if(EFI_ERROR(status))say(L"--");else hex(b);
       }
       say(r%16==15?L"\r\n":L" ");
     }
   }
   say(L"\r\nScan complete. xx = skipped. No address shown = no R39 response.\r\n");
 }
 say(L"Take a photo. Press ENTER to exit to firmware.\r\n");
 EFI_INPUT_KEY k; UINTN idx;
 if(st->ConIn && st->ConIn->WaitForKey)
 while(!EFI_ERROR(bs->WaitForEvent(1,&st->ConIn->WaitForKey,&idx))){
   if(!EFI_ERROR(st->ConIn->ReadKeyStroke(st->ConIn,&k)) && k.UnicodeChar==13)break;
 }
 return EFI_SUCCESS;
}
