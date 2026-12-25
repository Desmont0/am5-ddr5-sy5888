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
  return Data;
}


static CHAR16 name[]=L"PMIC000.TXT";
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

static const UINT8 baseline[64]={0x00,0x40,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x2C,0x20,0x00,0x00,0x04,0x00,0x05,0x60,0x00,0x60,0x60,0xCF,0x78,0x63,0x00,0x00,0x78,0x63,0x78,0x63,0x80,0x88,0x42,0x20,0x22,0x04,0x5E,0x00,0x00,0x80,0x00,0x0E,0x00,0x00,0,0,0x00,0x00,0x02,0x8F,0x61,0x00,0x80};
// Reference: original DDR5-5200 photo, same on both DIMMs.
static UINT8 prev[2][64],valid[2][64];
static BOOLEAN capture(EFI_HANDLE image,EFI_SYSTEM_TABLE *st,CHAR16 *label,UINT8 sample,BOOLEAN ext){
 EFI_STATUS e;
 UINT8 responding=0;
 out->ClearScreen(out);used=0;recording=TRUE;
 say(L"PMIC v3 | ");say(label);say(L" | sample ");hex(sample);
 say(L" | xx skipped, -- error\r\n");
 if(!mSmbusHc)say(L"SMBus unavailable\r\n");
 for(UINT8 i=0;mSmbusHc && i<2;i++){
   UINT8 a=0x48+2*i;
   UINT8 v=SmbusReadByte(a*2,0x39,&e);
   say(L"Address ");hex(a);
   if(EFI_ERROR(e)){say(L" R39 failed\r\n");continue;}
   responding++;
   say(L" R39=");hex(v);say(L"\r\n");
   UINT8 diff[64],n=0,changes=0,errors=0;
   for(UINT8 r=0;r<(ext?112:64);r++){
     if(!(r%16)){say(L"R");hex(r);say(L"  ");}
     if(r==55||r==56)say(L"xx");
     else{
       e=EFI_SUCCESS;
       UINT8 x=r==57?v:SmbusReadByte(a*2,r,&e);
       if(EFI_ERROR(e)){say(L"--");errors++;}
       else{
         hex(x);
         if(r<64){
           if(x!=baseline[r])diff[n++]=r;
           if(valid[i][r] && prev[i][r]!=x)changes++;
           prev[i][r]=x;valid[i][r]=1;
         }
       }
     }
     say(r%16==15?L"\r\n":L" ");
   }
   say(L"Err=");hex(errors);say(L" Changed vs prev=");hex(changes);
   say(L" Diff vs 5200 (R00-3F):");
   if(!n)say(L" none");
   for(UINT8 j=0;j<n;j++){say(L" ");hex(diff[j]);}
   say(L"\r\n");
 }
 recording=FALSE;
 if(used>=sizeof(logbuf)||!save(st->BootServices,image)){
   say(L"SAVE FAILED. Take photo. Reset cancelled.\r\n");return FALSE;
 }
 say(L"Saved: ");say(name);say(L"\r\n");
 if(!responding)say(L"No PMIC response. Reset disabled.\r\n");
 return responding!=0;
}
EFI_STATUS EFIAPI efi_main(EFI_HANDLE image,EFI_SYSTEM_TABLE *st){
 EFI_GUID guid=EFI_SMBUS_HC_PROTOCOL_GUID;
 EFI_BOOT_SERVICES *bs=st->BootServices;
 out=st->ConOut;
 if(EFI_ERROR(bs->LocateProtocol(&guid,NULL,(VOID**)&mSmbusHc)))mSmbusHc=NULL;
 BOOLEAN ok=capture(image,st,L"BOOT",1,FALSE);
 for(;;){
   say(L"M: 7 samples (~60s)  S: scan  V: R00-6F  ENTER: exit\r\n");
   if(ok)say(L"C: cold reset  W: warm reset  (Y confirms)\r\n");
   CHAR16 c=key(st);
   if(c==13)return EFI_SUCCESS;
   if(c=='S'||c=='V')ok=capture(image,st,c=='V'?L"EXTENDED":L"SCAN",1,c=='V');
   if(c=='M'){
     for(UINT8 j=1;j<=7;j++){
       ok=capture(image,st,L"MONITOR",j,FALSE);
       if(!ok||j==7)break;
       say(L"Monitoring. Next sample in 10 seconds...\r\n");
       for(UINT8 tick=0;tick<10;tick++)bs->Stall(1000000);
     }
     say(L"Monitoring stopped.\r\n");
   }
   if(ok && (c=='C'||c=='W')){
     say(c=='C'?L"COLD reset? Y confirms.\r\n":L"WARM reset? Y confirms.\r\n");
     if(key(st)!='Y'){say(L"Cancelled.\r\n");continue;}
     ok=capture(image,st,c=='C'?L"PRE-COLD":L"PRE-WARM",1,FALSE);
     if(!ok)continue;
     st->RuntimeServices->ResetSystem(c=='C'?EfiResetCold:EfiResetWarm,EFI_SUCCESS,0,NULL);
     return EFI_DEVICE_ERROR;
   }
 }
}
