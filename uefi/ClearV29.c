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
static CHAR16 name[]=L"P29_000.TXT";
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
static void display(Reading v){
 say(L" 48:");raw(v.r[0]);say(L"/");raw(v.r[1]);
 say(L" 4A:");raw(v.r[2]);say(L"/");raw(v.r[3]);
}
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
static BOOLEAN identity(UINT8 a){
 return (a==72||a==74)&&reg(a,0x3c)==0x8f&&reg(a,0x3d)==0x61&&reg(a,0x3b)==2&&
 reg(a,0x20)==0xcf&&reg(a,0x25)==0x78&&reg(a,0x26)==0x63&&
 reg(a,0x2f)==0x5e&&reg(a,0x15)==0x2c&&reg(a,0x10)==0&&reg(a,0x39)==0;
}
static BOOLEAN known(Reading v){
 for(int i=0;i<4;i+=2)
   if(!((v.r[i]==0&&v.r[i+1]==0)||(v.r[i]==8&&v.r[i+1]==2)))return FALSE;
 return !faults;
}
static BOOLEAN clean(Reading v){return known(v)&&!target(v);}
static BOOLEAN extra(UINT8 a){return reg(a,9)==0&&reg(a,11)==0&&reg(a,0x33)==0&&reg(a,0x14)==0&&reg(a,0x32)==0x80;}
static BOOLEAN stable(Reading want){
 if(!extra(72)||!extra(74)||!identity(72)||!identity(74)||!known(want))return FALSE;
 Reading a=sample();Reading b=sample();
 return !faults&&equal(a,want)&&equal(b,want);
}

static BOOLEAN sendOnce(UINT8 a, Reading v, CHAR16 mode){
 if((mode!='A'&&mode!='B')||(a!=72&&a!=74)||v.r[a-72]!=8||v.r[a-71]!=2||!stable(v))return FALSE;
 EFI_SMBUS_DEVICE_ADDRESS dev={0}; dev.SmbusDeviceAddress=a;
 UINTN n=1; UINT8 val=mode=='A'?1:8;
 return mSmbusHc->Execute(mSmbusHc,dev,mode=='A'?0x14:0x10,EfiSmbusWriteByte,FALSE,&n,&val)==EFI_SUCCESS&&n==1;
}
static BOOLEAN checkpoint(EFI_HANDLE image,EFI_SYSTEM_TABLE *st){
 BOOLEAN ok=storeLog(image,st); recording=TRUE;return ok;
}
EFI_STATUS EFIAPI efi_main(EFI_HANDLE image,EFI_SYSTEM_TABLE *st){
 EFI_BOOT_SERVICES *bs=st->BootServices;EFI_GUID g=EFI_SMBUS_HC_PROTOCOL_GUID;
 out=st->ConOut;out->ClearScreen(out);recording=TRUE;quiet=FALSE;used=faults=0;
 say(L"v29 | SY5888 | 48 and 4A | R08/R0A | no automatic writes or reset\r\n");
 if(bs->LocateProtocol(&g,NULL,(VOID**)&mSmbusHc)||!mSmbusHc)goto fail;
 stamp(st,0);say(L"\r\n");
 Reading v=check(L"Entry");dump();
 if(!stable(v))goto stop;
 if(!target(v)){
   say(L"Watching up to 30 s for 08/02...\r\n");
   for(int i=1;i<=120;i++){
    if(bs->Stall(250000))goto stop;
    v=sample();if(!known(v))goto stop;
    if(target(v)){stamp(st,i);display(v);say(L"\r\n");dump();break;}
   }
 }
 if(!target(v)){say(L"No event. No write.\r\n");goto finish;}
 if(bs->Stall(100000)||!stable(v))goto stop;
 if(!checkpoint(image,st))goto fail;
 say(L"A = R14=01 global | B = R10=08 targeted | C = observe only\r\n");
 say(L"One command per flagged PMIC. SY5888 mapping unverified. Power loss possible.\r\n");
 say(L"Use separate events for A/B. ENTER exits without writing.\r\n");
 CHAR16 mode=key(st);
 if(mode!='A'&&mode!='B'&&mode!='C')return EFI_SUCCESS;
 say(mode=='A'?L"A R14=01":mode=='B'?L"B R10=08":L"C read-only");
 display(v);say(L"\r\n");
 if(mode!='C'){say(L"Y confirms. Any other key cancels.\r\n");if(key(st)!='Y')return EFI_SUCCESS;}
 if(mode=='C'){
   for(int i=0;i<10;i++){if(bs->Stall(1000000))goto stop;check(L"Control +1s step");if(faults)goto stop;}
   goto finish;
 }
 for(UINT8 a=72;a<=74;a+=2){
   if(v.r[a-72]!=8)continue;
   say(L"Pending address ");hex(a);say(L"\r\n");
   if(!checkpoint(image,st))goto fail;
   if(!sendOnce(a,v,mode)){say(L"Guard/transaction failed. No retry.\r\n");goto stop;}
   v.r[a-72]=v.r[a-71]=0;
   UINTN delay[]={0,1000,9000,90000,900000,4000000,5000000};
   BOOLEAN passed=TRUE; quiet=TRUE;
   for(int i=0;i<7;i++){
     if(delay[i]&&bs->Stall(delay[i]))goto stop;
     if(i==0)say(L"Bus OK. Delays exclude SMBus and console overhead.\r\n");
     say(L"Step us=");dec(delay[i]);
     Reading now=sample();display(now);
     int r14=reg(a,20),r9=reg(a,9),rb=reg(a,11),r33=reg(a,51);
     say(L" R14=");raw(r14);say(L" R09/0B/33=");raw(r9);say(L"/");raw(rb);say(L"/");raw(r33);say(L"\r\n");
     if(r14||r9||rb||r33)passed=FALSE;
     if(faults)goto stop;
     if(!equal(now,v))passed=FALSE;
   }
   dump();
   check(L"After 10s");if(!passed||!stable(v))goto stop;
   say(L"Immediate and sustained clear on ");hex(a);say(L"\r\n");
 }
 if(!clean(v))goto stop;
 say(L"Both 00/00 after hold.\r\n");goto finish;
stop:
 quiet=FALSE; say(L"STOP: status, identity, bus or timing check failed. No further writes.\r\n");
finish:
 check(L"Final");if(!checkpoint(image,st))goto fail;
 goto done;
fail:
 say(L"SMBus or USB save failure. No further writes.\r\n");
done:
 say(L"ENTER: return to firmware.\r\n");key(st);return EFI_SUCCESS;
}

