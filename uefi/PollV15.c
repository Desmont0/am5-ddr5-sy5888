// Adapted from Peter Hu's PmicTest, MIT (see LICENSE.txt), 67fc57a.
// Read-only PMIC monitoring. No host status clear.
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
static void hex(UINT8 x){
 CHAR16 *digits=L"0123456789ABCDEF";
 CHAR16 buf[]={digits[x>>4],digits[x&15],0}; say(buf);
}
static CHAR16 name[]=L"P15_000.TXT";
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

static BOOLEAN target(Reading v){
 return (v.r[0]==8&&v.r[1]==2)||(v.r[2]==8&&v.r[3]==2);
}
static Reading check(CHAR16 *stage){
 say(stage);Reading v=sample();display(v);say(L"\r\n");return v;
}
static BOOLEAN storeLog(EFI_HANDLE image,EFI_SYSTEM_TABLE *st){
 recording=FALSE;
 if(used>=sizeof(logbuf)||!save(st->BootServices,image))return FALSE;
 say(L"Saved ");say(name);say(L"\r\n");return TRUE;
}
static BOOLEAN phase(EFI_SYSTEM_TABLE *st,UINTN secs,BOOLEAN poll,Reading *prev){
 EFI_BOOT_SERVICES *bs=st->BootServices;EFI_EVENT ev[2];UINTN idx;
 BOOLEAN ok=FALSE;int temp[2]={0,0};UINTN unstable=0;
 if(!st->ConIn||!st->ConIn->WaitForKey||bs->CreateEvent(EVT_TIMER,0,NULL,NULL,&ev[1]))return FALSE;
 ev[0]=st->ConIn->WaitForKey;
 if(bs->SetTimer(ev[1],TimerPeriodic,poll?1000000:10000000))goto done;
 for(UINTN i=1;i<=secs*(poll?10:1);i++){
   if(bs->WaitForEvent(2,ev,&idx))goto done;
   if(idx==0){EFI_INPUT_KEY k;st->ConIn->ReadKeyStroke(st->ConIn,&k);goto done;}
   if(poll){
     for(UINT8 j=0;j<2;j++){
       UINT8 a=80+2*j;
       int h=reg(a,50);int l=reg(a,49);int h2=reg(a,50);
       if(faults)goto done;
       if(h!=h2)unstable++;
       temp[j]=h==h2?h*256+l:-1;
     }
     if(i%10)continue;
   }
   UINTN sec=poll?i/10:i;
   Reading v=sample();
   quiet=equal(v,*prev)&&sec%5!=0;
   stamp(st,sec);display(v);
   if(poll){
     say(L" MR50:49");
     for(int j=0;j<2;j++){say(L" ");if(temp[j]<0)say(L"----");else{hex(temp[j]>>8);hex(temp[j]);}}
   }
   if(!equal(v,*prev)){say(L" CHANGE");if(classify(v)==1)say(L" TO ZERO");}
   say(L"\r\n");quiet=FALSE;*prev=v;
   if(faults)goto done;
 }
 ok=TRUE;
done:
 bs->CloseEvent(ev[1]);
 if(poll){say(L"Unstable temperature pairs: ");dec(unstable);say(L"\r\n");}
 return ok;
}
EFI_STATUS EFIAPI efi_main(EFI_HANDLE image,EFI_SYSTEM_TABLE *st){
 EFI_BOOT_SERVICES *bs=st->BootServices;EFI_GUID g=EFI_SMBUS_HC_PROTOCOL_GUID;
 out=st->ConOut;out->ClearScreen(out);recording=TRUE;quiet=FALSE;used=faults=0;
 say(L"v15 | Read only | 48/4A R08/R0A | any key during timer cancels\r\n");
 if(bs->LocateProtocol(&g,NULL,(VOID**)&mSmbusHc)||!mSmbusHc)goto fail;
 stamp(st,0);say(L"\r\n");
 Reading v=check(L"ENTRY"),v2=check(L"VERIFY");
 if(faults||!equal(v,v2))goto cancel;
 if(target(v)){
   say(L"08/02 detected. Capturing both PMICs.\r\n");
   dump();v=check(L"AFTER DUMP");
   if(faults)goto cancel;
   if(!storeLog(image,st))goto fail;
   recording=TRUE;
   if(!target(v)){say(L"Target gone before baseline. No polling.\r\n");goto finish;}
   say(L"BASELINE 10s PMIC only\r\n");
   if(!phase(st,10,FALSE,&v))goto cancel;
   if(!target(v)){say(L"Target gone before sensor check. No polling.\r\n");goto finish;}
   for(UINT8 a=80;a<=82;a+=2){
     int h=reg(a,0);int l=reg(a,1);int cfg=reg(a,26);
     say(L"Hub ");hex(a);say(L" MR26=");raw(cfg);say(L"\r\n");
     if(h!=81||l!=24||cfg<0||(cfg&1)){say(L"Hub unavailable or sensor disabled.\r\n");goto cancel;}
   }
   v=check(L"AFTER HUB ID");
   if(faults)goto cancel;
   if(!target(v)){say(L"Target gone before polling.\r\n");goto finish;}
   say(L"POLL 60s SPD temperature 10 Hz; PMIC 1 Hz\r\n");
   if(!phase(st,60,TRUE,&v))goto cancel;
   say(L"FOLLOW-UP 10s PMIC only\r\n");
   if(!phase(st,10,FALSE,&v))goto cancel;
 }else say(L"No 08/02 at entry. Control run; no temperature reads.\r\n");
finish:
 v=check(L"END");v2=check(L"VERIFY");
 if(faults||!equal(v,v2))goto cancel;
 say(L"Estimate: ");forecast(classify(v));say(L"\r\n");
 if(!storeLog(image,st))goto fail;
 say(L"W then Y: warm reboot | ENTER: exit\r\n");
 if(key(st)!='W')return EFI_SUCCESS;
 say(L"Y confirms. Other key exits.\r\n");
 if(key(st)!='Y')return EFI_SUCCESS;
 recording=TRUE;stamp(st,0);say(L"\r\n");
 v=check(L"PRE-WARM");v2=check(L"VERIFY");
 if(faults||!equal(v,v2))goto cancel;
 say(L"Prediction: ");forecast(classify(v));say(L"\r\n");
 if(!storeLog(image,st))goto fail;
 st->RuntimeServices->ResetSystem(EfiResetWarm,EFI_SUCCESS,0,NULL);
 return EFI_DEVICE_ERROR;
cancel:
 say(L"Stopped: cancelled, timer issue or invalid reading. Read errors: ");dec(faults);say(L"\r\n");
 if(storeLog(image,st))goto exit;
fail:
 say(L"SMBus unavailable or USB save failed.\r\n");
exit:
 say(L"No reset. ENTER to exit.\r\n");key(st);return EFI_SUCCESS;
}
