// Adapted from Peter Hu's PmicTest, MIT (see LICENSE.txt), 67fc57a.
// ASUS PRIME B650M-R 4016. Warm reset. C/D read R08 and R0A only.
#include <Uefi.h>
#include <Protocol/SmbusHc.h>
static EFI_SMBUS_HC_PROTOCOL *mSmbusHc;
static EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *out;

#include <Protocol/LoadedImage.h>
#include <Protocol/SimpleFileSystem.h>
static CHAR8 logbuf[16384];
static UINTN used;
static BOOLEAN recording,quiet;
static void say(CHAR16 *s){
 if(!quiet)out->OutputString(out,s);
 if(recording)while(*s && used<sizeof(logbuf))logbuf[used++]=(CHAR8)*s++;
}
static CHAR16 name[]=L"P30_000.TXT";
static EFI_FILE_PROTOCOL *file;
static UINTN trial=1;
static BOOLEAN resume(EFI_FILE_PROTOCOL *,EFI_SYSTEM_TABLE *);
static BOOLEAN save(EFI_BOOT_SERVICES *bs, EFI_HANDLE image,EFI_SYSTEM_TABLE *st,BOOLEAN history){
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
   if(history){
     trial=i;
     if(i==1){ok=TRUE;break;}
     i--;name[4]='0'+i/100;name[5]='0'+i/10%10;name[6]='0'+i%10;
     if(root->Open(root,&f,name,EFI_FILE_MODE_READ|EFI_FILE_MODE_WRITE,0))break;
     ok=resume(f,st);
     if(f->Close(f))ok=FALSE;
     file=NULL;break;
   }
   if(i!=trial)break;
   if(EFI_ERROR(root->Open(root,&f,name,EFI_FILE_MODE_READ|EFI_FILE_MODE_WRITE|EFI_FILE_MODE_CREATE,0)))break;
   file=f;ok=TRUE;break;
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
static void stamp(EFI_SYSTEM_TABLE *st,UINTN tick){
 EFI_TIME t;
 say(L"tick=");dec(tick);
 if(!st->RuntimeServices->GetTime(&t,NULL)){
   say(L" RTC=");dec(t.Hour);say(L":");dec(t.Minute);say(L":");dec(t.Second);
 }
}

static BOOLEAN flush(void){
 UINTN n=used;
 if(!file||n>=sizeof(logbuf)||file->Write(file,&n,logbuf)||n!=used||file->Flush(file))return FALSE;
 used=0;return TRUE;
}


static BOOLEAN same(const VOID *x,const VOID *y,UINTN n){
 for(UINTN i=0;i<n;i++)if(((UINT8*)x)[i]!=((UINT8*)y)[i])return FALSE;
 return TRUE;
}
static const CHAR8 sequence[]="ACBDBDAC";
static BOOLEAN returned,answered;
static BOOLEAN resume(EFI_FILE_PROTOCOL *f,EFI_SYSTEM_TABLE *st){
 CHAR8 tail[13];UINTN n=sizeof tail;UINT64 size;
 if(f->SetPosition(f,~(UINT64)0)||f->GetPosition(f,&size))return FALSE;
 if(size<n)return FALSE;
 if(f->SetPosition(f,size-n)||f->Read(f,&n,tail)||n!=sizeof tail)return FALSE;
 if(same(tail,"P30 CLOSED!\r\n",13))return TRUE;
 if(trial<2||trial>9||!same(tail,"P30 WAIT ",9)||!same(tail+10,"!\r\n",3)||tail[9]!=sequence[trial-2])return FALSE;
 file=f;CHAR16 m[]={tail[9],0};
 if(returned){
  recording=TRUE;say(L"RESET RETURNED\r\nP30 CLOSED!\r\n");recording=FALSE;
  return flush();
 }
 recording=TRUE;say(L"NEXT BOOT ");stamp(st,1);say(L"\r\n");recording=FALSE;
 say(L"Previous ");say(name);say(L" mode ");say(m);
 say(L"\r\nY or 1 = direct POST    N or 2 = hung, needed power off\r\nU or 3 = unsure    ENTER = defer without recording\r\n");
 CHAR16 k;
 while(TRUE){
  k=key(st);
  if(k==13){used=0;trial=0;return TRUE;}
  if(k=='1')k='Y';
  if(k=='2')k='N';
  if(k=='3')k='U';
  if(k=='Y'||k=='N'||k=='U')break;
  say(L"Use 1, 2 or 3.\r\n");
 }
 recording=TRUE;say(L"FOLLOWUP ");say(m);
 say(k=='Y'?L" DIRECT\r\n":k=='N'?L" POWER RECOVERY\r\n":L" UNKNOWN\r\n");
 say(L"P30 CLOSED!\r\n");recording=FALSE;answered=TRUE;return flush();
}
static void hex(UINT8 x){
 CHAR16 *digits=L"0123456789ABCDEF";
 CHAR16 buf[]={digits[x>>4],digits[x&15],0}; say(buf);
}
static unsigned faults; static int reg(UINT8 a,UINT8 r){
 EFI_SMBUS_DEVICE_ADDRESS dev={0};dev.SmbusDeviceAddress=a;
 UINT8 v=0;UINTN n=1;
 if(mSmbusHc->Execute(mSmbusHc,dev,r,EfiSmbusReadByte,FALSE,&n,&v)||n!=1){faults++;return -1;}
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
static void display(Reading v){
 say(L" 48:");raw(v.r[0]);say(L"/");raw(v.r[1]);
 say(L" 4A:");raw(v.r[2]);say(L"/");raw(v.r[3]);
}

static UINTN samples,hits[2],changes;
static BOOLEAN window(EFI_SYSTEM_TABLE *st,CHAR16 mode){
 EFI_BOOT_SERVICES *bs=st->BootServices;
 EFI_EVENT ev[3]={NULL,NULL,NULL};
 BOOLEAN poll=mode=='C'||mode=='D',ok=FALSE;
 EFI_GUID g=EFI_SMBUS_HC_PROTOCOL_GUID;
 UINTN interval=mode=='D'?100000:2500000;
 Reading last={{0,0,0,0}};
 samples=hits[0]=hits[1]=changes=faults=0;
 if(poll&&(bs->LocateProtocol(&g,NULL,(VOID**)&mSmbusHc)||!mSmbusHc))return FALSE;
 ev[1]=st->ConIn->WaitForKey;
 if(bs->CreateEvent(EVT_TIMER,TPL_APPLICATION,NULL,NULL,&ev[0]))return FALSE;
 if(poll&&bs->CreateEvent(EVT_TIMER,TPL_APPLICATION,NULL,NULL,&ev[2]))goto done;
 if(bs->SetTimer(ev[0],TimerRelative,mode=='A'?10000000:300000000))goto done;
 if(poll&&bs->SetTimer(ev[2],TimerPeriodic,interval))goto done;
 for(;;){
   UINTN idx;
   if(poll){
     Reading v=sample();
     if(faults)goto done;
     if(!samples||!equal(v,last)){
       if(changes<40){say(L"sample ");dec(samples);display(v);say(L"\r\n");}
       changes++;
     }
     last=v;samples++;
     for(int j=0;j<2;j++)if(v.r[j*2]==8&&v.r[j*2+1]==2)hits[j]++;
   }
   if(bs->WaitForEvent(poll?3:2,ev,&idx))goto done;
   if(idx==0){ok=TRUE;break;}
   if(idx==1){EFI_INPUT_KEY k;st->ConIn->ReadKeyStroke(st->ConIn,&k);goto done;}
   if(idx!=2||!poll||samples>5000)goto done;
 }
 if(poll){say(L"Last");display(last);say(L"\r\n");}
 say(L"Samples=");dec(samples);say(L" reads=");dec(samples*4);
 say(L" hits48=");dec(hits[0]);say(L" hits4A=");dec(hits[1]);
 say(L" runs=");dec(changes);say(L" (first 40 runs logged)\r\n");
done:
 if(ev[2]&&bs->CloseEvent(ev[2]))ok=FALSE;
 if(bs->CloseEvent(ev[0]))ok=FALSE;
 return ok;
}
EFI_STATUS EFIAPI efi_main(EFI_HANDLE image,EFI_SYSTEM_TABLE *st){
 EFI_BOOT_SERVICES *bs=st->BootServices;
 out=st->ConOut;out->ClearScreen(out);quiet=recording=returned=answered=FALSE;used=0;
 say(L"v30 | 8 UEFI warm resets | no PMIC writes | A C B D B D A C\r\n");
 if(!save(bs,image,st,TRUE))goto fail;
 if(!trial)return EFI_SUCCESS;
 if(trial>8){say(L"All 8 recorded. ENTER to exit.\r\n");key(st);return EFI_SUCCESS;}
 CHAR16 m[]={sequence[trial-1],0};
 say(L"A 1s idle  B 30s idle  C 30s/250ms  D 30s/10ms\r\n");
 say(L"Trial ");dec(trial);say(L"/8 mode ");say(m);
 say(L"\r\nS = start then AUTOMATIC warm reset. ENTER = exit.\r\n");
 if(key(st)!='S')return EFI_SUCCESS;
 say(L"Running. Any key during timer cancels. Do not press Ctrl+Alt+Del.\r\n");
 recording=quiet=TRUE;used=0;
 say(L"v30 EfiResetWarm trial ");dec(trial);say(L" mode ");say(m);say(L"\r\n");
 stamp(st,0);say(L"\r\n");
 if(!window(st,m[0])){quiet=recording=FALSE;say(L"Cancelled or timer/SMBus failure. No reset. ENTER\r\n");key(st);return EFI_ABORTED;}
 stamp(st,1);say(L"\r\nP30 WAIT ");say(m);say(L"!\r\n");
 quiet=recording=FALSE;
 if(!save(bs,image,st,FALSE))goto fail;
 BOOLEAN ok=flush();
 if(file->Close(file)||!ok)goto fail;
 file=NULL;
 st->RuntimeServices->ResetSystem(EfiResetWarm,EFI_SUCCESS,0,NULL);
 returned=TRUE;
 if(!save(bs,image,st,TRUE))goto fail;
 say(L"Firmware returned from reset. Trial invalid. ENTER\r\n");key(st);return EFI_DEVICE_ERROR;
fail:
 recording=quiet=FALSE;
 say(L"USB or log error. No further reset. ENTER\r\n");key(st);return EFI_ABORTED;
}
