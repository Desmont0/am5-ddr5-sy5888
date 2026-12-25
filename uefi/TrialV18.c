// Adapted from Peter Hu's PmicTest, MIT (see LICENSE.txt), 67fc57a.
// Experimental JEDEC 301-2 Table 104 event acknowledgement. SY5888 implementation unverified.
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
static CHAR16 name[]=L"P18_000.TXT";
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

// Observed immutable/config bytes for this pair only. No vendor unlock.

static void modeName(int m){CHAR16 buf[]={m,0};say(buf);}
static void reportMode(int x){say(x==3?L"CCM":x==2?L"DCM":L"?");}
static void modes(UINT8 a){
 int x=reg(a,41),y=reg(a,42);
 hex(a);say(L" R29=");raw(x);say(L" R2A=");raw(y);say(L" R32=");raw(reg(a,50));
 say(L" A/B/C fields: ");reportMode(x>>6);say(L"/");reportMode(y>>6);say(L"/");reportMode(y<0?-1:(y>>2)&3);say(L"\r\n");
}
static BOOLEAN identity(UINT8 a){
 UINT8 r[]={60,61,59,32,37,38,47,21,16,57}, expected[]={143,97,2,207,120,99,94,44,0,0};
 BOOLEAN ok=TRUE;
 for(int i=0;i<10;i++){int x=reg(a,r[i]);if(x!=expected[i]){ok=FALSE;
 say(L"Mismatch ");hex(a);say(L" R");hex(r[i]);say(L" actual=");raw(x);say(L" expected=");hex(expected[i]);say(L"\r\n");}}
 return ok;
}
static BOOLEAN known(Reading v){
 for(int i=0;i<4;i+=2)
   if(!((v.r[i]==0&&v.r[i+1]==0)||(v.r[i]==8&&v.r[i+1]==2)))return FALSE;
 return !faults;
}
static BOOLEAN clean(Reading v){return known(v)&&!target(v);}
static BOOLEAN stable(Reading want){
 BOOLEAN left=identity(72),right=identity(74);if(!left||!right||!known(want))return FALSE;
 Reading a=sample();Reading b=sample();
 if(!faults&&equal(a,want)&&equal(b,want))return TRUE; say(L"Unstable:");display(a);display(b);say(L"\r\n");return FALSE;
}
static BOOLEAN clearOne(UINT8 addr,Reading want){
 if((addr!=72&&addr!=74)||want.r[addr-72]!=8||want.r[addr-72+1]!=2||!stable(want))return FALSE;
 EFI_SMBUS_DEVICE_ADDRESS dev={0};dev.SmbusDeviceAddress=addr;
 UINT8 data=8;UINTN len=1;
 EFI_STATUS e=mSmbusHc->Execute(mSmbusHc,dev,0x10,EfiSmbusWriteByte,FALSE,&len,&data);
 return e==EFI_SUCCESS&&len==1;
}
static BOOLEAN history(EFI_HANDLE image,EFI_SYSTEM_TABLE *st){
 EFI_BOOT_SERVICES *bs=st->BootServices;
 EFI_GUID li=EFI_LOADED_IMAGE_PROTOCOL_GUID, fs=EFI_SIMPLE_FILE_SYSTEM_PROTOCOL_GUID;
 EFI_LOADED_IMAGE_PROTOCOL *loader;
 EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *vol;
 EFI_FILE_PROTOCOL *root,*f;
 UINTN totals[4][3]={{0}};
 BOOLEAN ok=FALSE;
 if(bs->HandleProtocol(image,&li,(VOID**)&loader)||
    bs->HandleProtocol(loader->DeviceHandle,&fs,(VOID**)&vol)||
    vol->OpenVolume(vol,&root))return FALSE;
 if(root->Open(root,&f,L"PMIC.LOG",EFI_FILE_MODE_READ,0))goto end;
 f->Close(f);
 for(UINTN i=1;i<=999;i++){
   name[4]='0'+i/100;name[5]='0'+i/10%10;name[6]='0'+i%10;
   EFI_STATUS e=root->Open(root,&f,name,EFI_FILE_MODE_READ,0);
   if(e==EFI_NOT_FOUND)break;
   if(e)goto end;
   CHAR8 h[7];UINTN n=7;
   e=f->Read(f,&n,h);f->Close(f);
   if(e||n!=7||h[0]!='V'||h[1]!='1'||h[2]!='8'||h[5]!='\r'||h[6]!='\n')goto end;
   if(h[3]=='-')continue;
   if(h[4]<'A'||h[4]>'D')goto end;
   if(h[3]=='?'){
     say(L"Previous reset request ");say(name);say(L" mode ");modeName(h[4]);
     say(L"\r\nP = POST without power off | H = hang | U = unknown / no reset | Enter = defer and exit\r\n");
     CHAR16 k=key(st);
     if(k!='P'&&k!='H'&&k!='U'){root->Close(root);return FALSE;}
     h[3]=(CHAR8)k;n=1;
     if(root->Open(root,&f,name,EFI_FILE_MODE_READ|EFI_FILE_MODE_WRITE,0))goto end;
     BOOLEAN saved=!f->SetPosition(f,3)&&!f->Write(f,&n,h+3)&&n==1&&!f->Flush(f);
     if(f->Close(f)||!saved)goto end;
   }
   if(h[3]!='P'&&h[3]!='H'&&h[3]!='U')goto end;
   totals[h[4]-'A'][h[3]=='P'?0:h[3]=='H'?1:2]++;
 }
 for(int j=0;j<4;j++){
   modeName('A'+j);say(L"  POST=");dec(totals[j][0]);say(L"  hang=");dec(totals[j][1]);say(L"  unknown=");dec(totals[j][2]);say(L"\r\n");
 }
 ok=TRUE;
end:
 root->Close(root);return ok;
}
EFI_STATUS EFIAPI efi_main(EFI_HANDLE image,EFI_SYSTEM_TABLE *st){
 EFI_BOOT_SERVICES *bs=st->BootServices;EFI_GUID g=EFI_SMBUS_HC_PROTOCOL_GUID;
 out=st->ConOut;out->ClearScreen(out);recording=TRUE;quiet=FALSE;used=faults=0;
 
 recording=FALSE;say(L"v18 | SY5888 | diagnostics first\r\n");
 if(!history(image,st)){say(L"Deferred or log failure.\r\n");goto done;}
 if(bs->LocateProtocol(&g,NULL,(VOID**)&mSmbusHc)||!mSmbusHc)goto fail;
 recording=TRUE;say(L"V18--\r\n");stamp(st,0);say(L"\r\n");
 Reading v=check(L"ENTRY");dump();modes(72);modes(74);
 if(!stable(v)){say(L"Guard failed or unknown flags.\r\n");goto stop;}
 if(!storeLog(image,st))goto fail;
 if(!target(v)){say(L"No 08/02. Diagnostic only.\r\n");goto done;}
 say(L"A: NO clear 10s (hang possible) | B: clear 10s | C: clear 1s | D: clear minimum\r\n");
 say(L"ENTER: exit. All trials request warm reset. Experimental: power/data loss possible.\r\n");
 CHAR16 m=key(st);if(m<'A'||m>'D')return EFI_SUCCESS;
 modeName(m);say(m=='A'?L" NO write. ":L" One R10=08 per flagged PMIC. ");
 say(L"Y confirms reset trial, other key cancels.\r\n");if(key(st)!='Y')return EFI_SUCCESS;
 recording=TRUE;say(L"Selected ");modeName(m);say(L"\r\n");
 if(!stable(v))goto stop;
 if(!storeLog(image,st))goto fail;
 recording=TRUE;
 if(!stable(v))goto stop;
 if(m!='A')for(UINT8 a=72;a<=74;a+=2){
   if(v.r[a-72]!=8)continue;
   say(L"Attempt R10=08 on ");hex(a);say(L"\r\n");
   if(!clearOne(a,v)){say(L"Guard or transaction failed. No retry.\r\n");goto stop;}
   v.r[a-72]=v.r[a-72+1]=0;
   if(bs->Stall(10000)||!equal(check(L"Readback 10ms"),v)||!stable(v))goto stop;
 }
 if(m=='A'&&bs->Stall(10000))goto stop;
 int seconds=m=='D'?0:m=='C'?1:10;
 for(int i=0;i<seconds;i++){
   if(bs->Stall(i?1000000:990000)||!equal(check(L"Hold"),v)||faults)goto stop;
 }
 dump();stamp(st,seconds);say(L"\r\n");
 if(!equal(check(L"PRE-WARM"),v)||!stable(v))goto stop;
 logbuf[3]='?';logbuf[4]=(CHAR8)m;
 if(!storeLog(image,st))goto fail;
 logbuf[3]=logbuf[4]='-';recording=TRUE;
 if(!stable(v)){say(L"Final check failed. Mark U next time.\r\n");goto stop;}
 st->RuntimeServices->ResetSystem(EfiResetWarm,EFI_SUCCESS,0,NULL);
 say(L"Reset returned. Mark U next time.\r\n");
stop:
 recording=TRUE;say(L"STOP. No further actions. Read errors=");dec(faults);say(L"\r\n");
 check(L"STOP");dump();if(!storeLog(image,st))goto fail;
 goto done;
fail:
 say(L"SMBus unavailable or USB save failure. No reboot.\r\n");
done:
 say(L"ENTER: exit.\r\n");key(st);return EFI_SUCCESS;
}
