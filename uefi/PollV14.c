// Adapted from Peter Hu's PmicTest, MIT (see LICENSE.txt), 67fc57a.
// Read-only SPD5118 and PMIC monitoring. No host status clear.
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
static CHAR16 name[]=L"P14_000.TXT";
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



static void dec(UINTN n){
 CHAR16 buf[24];UINTN k=23;buf[k]=0;
 do{buf[--k]='0'+n%10;n/=10;}while(n);
 say(buf+k);
}
static int reg(UINT8 a,UINT8 r){
 EFI_SMBUS_DEVICE_ADDRESS dev={0};dev.SmbusDeviceAddress=a;
 UINT8 v=0;UINTN n=1;
 if(mSmbusHc->Execute(mSmbusHc,dev,r,EfiSmbusReadByte,FALSE,&n,&v)||n!=1)return -1;
 return v;
}
static void raw(int v){if(v<0)say(L"--");else hex(v);}

static unsigned errors;
static int get(UINT8 a,UINT8 r){
 int v=reg(a,r);if(v<0)errors++;return v;
}
static UINT32 flags(CHAR16 *s){
 UINT32 x=0;say(s);
 for(UINT8 a=72;a<=74;a+=2){
   say(L" ");hex(a);say(L":");
   int h=get(a,8);int l=get(a,10);raw(h);say(L"/");raw(l);
   x=(x<<16)|((h&255)<<8)|(l&255);
 }
 say(L"\r\n");return x;
}
static int clockSec(EFI_SYSTEM_TABLE *st){
 EFI_TIME t;if(st->RuntimeServices->GetTime(&t,NULL))return -1;
 return t.Hour*3600+t.Minute*60+t.Second;
}
static BOOLEAN run(EFI_SYSTEM_TABLE *st,CHAR16 c){
 EFI_BOOT_SERVICES *bs=st->BootServices;
 EFI_EVENT ev[2];UINTN idx;BOOLEAN ok=FALSE;
 if(!st->ConIn||!st->ConIn->WaitForKey||bs->CreateEvent(EVT_TIMER,0,NULL,NULL,&ev[1]))return FALSE;
 ev[0]=st->ConIn->WaitForKey;
 if(bs->SetTimer(ev[1],TimerPeriodic,10000000ULL))goto done;
 for(UINTN i=1;i<=60;i++){
   if(bs->WaitForEvent(2,ev,&idx))goto done;
   if(!idx){EFI_INPUT_KEY k;st->ConIn->ReadKeyStroke(st->ConIn,&k);goto done;}
   int val[2]={0,0};
   if(c!='A')for(int j=0;j<2;j++){
     UINT8 a=80+2*j;
     int h=get(a,c=='B'?50:0);
     int l=get(a,c=='B'?49:1);
     int check=get(a,c=='B'?50:0);
     if(h!=check||(c=='C'&&(h!=81||l!=24)))errors++;
     val[j]=(h&255)*256+(l&255);
   }
   if(errors)goto done;
   if(i%10==0){
     say(L"t=");dec(i);
     if(c!='A')for(int j=0;j<2;j++){say(L" ");hex(val[j]>>8);hex(val[j]);}
     say(L"\r\n");
   }
 }
 ok=TRUE;
done:
 bs->CloseEvent(ev[1]);return ok;
}
EFI_STATUS EFIAPI efi_main(EFI_HANDLE image,EFI_SYSTEM_TABLE *st){
 EFI_BOOT_SERVICES *bs=st->BootServices;EFI_GUID g=EFI_SMBUS_HC_PROTOCOL_GUID;
 out=st->ConOut;out->ClearScreen(out);recording=FALSE;used=errors=0;
 say(L"v14 | No register writes | R08/R0A before and after 60s\r\n");
 say(L"A: quiet  B: temperature  C: hub ID  ENTER: exit\r\n");
 CHAR16 c=key(st);if(c<'A'||c>'C')return EFI_SUCCESS;
 say(L"Y: start, then AUTO warm reboot. Any key during timer cancels.\r\n");
 if(key(st)!='Y')return EFI_SUCCESS;
 if(bs->LocateProtocol(&g,NULL,(VOID**)&mSmbusHc)||!mSmbusHc){say(L"No SMBus.\r\n");goto done;}
 recording=TRUE;
 say(c=='A'?L"v14 A QUIET\r\n":c=='B'?L"v14 B TEMP MR50:49\r\n":L"v14 C HUB ID MR0:1\r\n");
 UINT32 before=flags(L"START");
 for(UINT8 a=80;a<=82;a+=2){
   int h=get(a,0);int l=get(a,1);int cfg=get(a,26);
   say(L"Hub ");hex(a);say(L" MR26=");raw(cfg);say(L"\r\n");
   if(h!=81||l!=24||(c=='B'&&(cfg&1)))errors++;
 }
 recording=FALSE;
 if(!save(bs,image)){say(L"USB save failed.\r\n");goto done;}
 say(L"Start: ");say(name);say(L"\r\n");
 if(errors){say(L"Read error, unknown hub or temperature disabled.\r\n");goto done;}
 recording=TRUE;
 int start=clockSec(st);
 BOOLEAN ok=run(st,c);
 int end=clockSec(st);
 say(L"RTC seconds: ");if(start<0||end<0)say(L"?");else dec((end-start+86400)%86400);
 say(L"\r\n");
 if(ok){
   UINT32 after=flags(L"END");
   UINT32 check=flags(L"VERIFY");
   if(errors||after!=check)ok=FALSE;
   else say(before==after?L"Unchanged\r\n":after==0?L"Transition to zero\r\n":L"Changed\r\n");
 }
 say(ok?L"Warm reset after save\r\n":L"Cancelled or invalid sample. No reset.\r\n");
 recording=FALSE;
 if(!save(bs,image)){say(L"USB save failed.\r\n");goto done;}
 say(L"Report: ");say(name);say(L"\r\n");
 if(ok)st->RuntimeServices->ResetSystem(EfiResetWarm,EFI_SUCCESS,0,NULL);
done:
 say(L"No reboot. ENTER to exit.\r\n");key(st);return EFI_SUCCESS;
}
