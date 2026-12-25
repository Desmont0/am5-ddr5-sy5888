// Adapted from Peter Hu's PmicTest, MIT (see LICENSE.txt), 67fc57a.
// Read-only PMIC monitoring. No host status clear.
#include <Uefi.h>
#include <Protocol/SmbusHc.h>
static EFI_SMBUS_HC_PROTOCOL *mSmbusHc;
static EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *out;

#include <Protocol/LoadedImage.h>
#include <Protocol/SimpleFileSystem.h>
static CHAR8 logbuf[4096];
static UINTN used;
static BOOLEAN recording,quiet;
static void say(CHAR16 *s){
 if(!quiet)out->OutputString(out,s);
 if(recording)while(*s && used<sizeof(logbuf))logbuf[used++]=(CHAR8)*s++;
}
static void hex(UINT8 x){
 CHAR16 *digits=L"0123456789ABCDEF";
 CHAR16 buf[]={digits[x>>4],digits[x&15],0}; say(buf);
}
static CHAR16 name[]=L"MON_000.TXT";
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

typedef struct {int r[4];} Reading;
static Reading sample(void){
 Reading v;
 for(int i=0;i<4;i++)v.r[i]=reg(i<2?0x48:0x4a,i%2?10:8);
 return v;
}
static BOOLEAN equal(Reading a,Reading b){
 for(int i=0;i<4;i++)if(a.r[i]!=b.r[i])return FALSE;
 return TRUE;
}
static int classify(Reading v){
 if(v.r[0]==0&&v.r[1]==0&&v.r[2]==0&&v.r[3]==0)return 1;
 if(v.r[2]==8&&v.r[3]==2&&((!v.r[0]&&!v.r[1])||(v.r[0]==8&&v.r[1]==2)))return 2;
 return 0;
}
static void display(Reading v){
 say(L" 48:");raw(v.r[0]);say(L"/");raw(v.r[1]);
 say(L" 4A:");raw(v.r[2]);say(L"/");raw(v.r[3]);
}
static void forecast(int p){say(p==1?L"PASS":p==2?L"HANG":L"UNKNOWN");}
static void stamp(EFI_SYSTEM_TABLE *st,UINTN tick){
 EFI_TIME t;
 say(L"tick=");dec(tick);
 if(!st->RuntimeServices->GetTime(&t,NULL)){
   say(L" RTC=");dec(t.Hour);say(L":");dec(t.Minute);say(L":");dec(t.Second);
 }
}

static void dump(void){
 quiet=TRUE;
 for(UINT8 a=72;a<=74;a+=2){
   say(L"\r\nPMIC ");hex(a);say(L" xx skipped -- error\r\n");
   for(UINT8 r=0;r<64;r++){
     if(!(r%16)){say(L"R");hex(r);say(L" ");}
     if(r==55||r==56)say(L"xx");else raw(reg(a,r));
     say(r%16==15?L"\r\n":L" ");
   }
 }
 quiet=FALSE;
}
static BOOLEAN report(EFI_HANDLE image,EFI_SYSTEM_TABLE *st,CHAR16 *event,UINTN tick,Reading prev,Reading v,BOOLEAN full,BOOLEAN final){
 used=0;recording=TRUE;
 say(L"\r\nPMIC v13 ");say(event);say(L" ");stamp(st,tick);
 say(L"\r\nPrevious");display(prev);say(L"\r\nCurrent ");display(v);
 if(full)dump();
 Reading check=sample();
 say(L"\r\nVerify  ");display(check);
 say(final?L"\r\nPRE-WARM prediction: ":L"\r\nEstimate: ");
 forecast(equal(v,check)?classify(v):0);say(L"\r\n");
 recording=FALSE;
 if(used>=sizeof(logbuf)||!save(st->BootServices,image))return FALSE;
 say(L"Saved ");say(name);say(L"\r\n");return TRUE;
}
EFI_STATUS EFIAPI efi_main(EFI_HANDLE image,EFI_SYSTEM_TABLE *st){
 EFI_BOOT_SERVICES *bs=st->BootServices;EFI_GUID g=EFI_SMBUS_HC_PROTOCOL_GUID;
 EFI_EVENT ev[2];UINTN idx,tick=0;BOOLEAN armed=FALSE,reset=FALSE;
 out=st->ConOut;out->ClearScreen(out);recording=FALSE;
 say(L"PMIC v13 | R08/R0A | 1 Hz | W then Y: warm reboot | ENTER: exit\r\n");
 if(!st->ConIn||!st->ConIn->WaitForKey||bs->LocateProtocol(&g,NULL,(VOID**)&mSmbusHc)||!mSmbusHc)goto fail;
 ev[0]=st->ConIn->WaitForKey;
 if(bs->CreateEvent(EVT_TIMER,0,NULL,NULL,&ev[1]))goto fail;
 Reading prev=sample();
 if(!report(image,st,L"START",tick,prev,prev,FALSE,FALSE))goto stop;
 if(bs->SetTimer(ev[1],TimerPeriodic,10000000ULL))goto stop;
 for(;;){
   if(bs->WaitForEvent(2,ev,&idx))goto stop;
   if(!idx){
     EFI_INPUT_KEY k;if(st->ConIn->ReadKeyStroke(st->ConIn,&k))continue;
     CHAR16 c=k.UnicodeChar;
     if(c==13){bs->CloseEvent(ev[1]);return EFI_SUCCESS;}
     if(armed&&(c=='Y'||c=='y')){reset=TRUE;break;}
     armed=(c=='W'||c=='w');
     continue;
   }
   tick++;
   if(tick%60==0 && (!bs->SetWatchdogTimer||bs->SetWatchdogTimer(300,0x10013,0,NULL))){
     say(L"\r\nWatchdog refresh unavailable. Monitoring stopped.\r\n");goto stop;
   }
   Reading v=sample();
   if(!equal(prev,v)){
     if(!report(image,st,L"CHANGE",tick,prev,v,TRUE,FALSE))goto stop;
     prev=v;
   }
   say(L"\r#");dec(tick);display(v);say(L" ");forecast(classify(v));
   say(armed?L" Y: confirm reset     ":L" W: reboot ENTER: exit");
 }
 bs->CloseEvent(ev[1]);
 if(reset){
   Reading last=sample();
   if(!report(image,st,L"FINAL",tick,prev,last,!equal(prev,last),TRUE))goto fail;
   st->RuntimeServices->ResetSystem(EfiResetWarm,EFI_SUCCESS,0,NULL);
   goto fail;
 }
stop:
 bs->CloseEvent(ev[1]);
fail:
 say(L"\r\nStopped: check USB, SMBus or timer. No reboot. ENTER to exit.\r\n");key(st);return EFI_SUCCESS;
}

