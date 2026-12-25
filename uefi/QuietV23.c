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
static CHAR16 name[]=L"P23_000.TXT";
static EFI_FILE_PROTOCOL *file;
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
     if(i==1){ok=TRUE;break;}
     i--;name[4]='0'+i/100;name[5]='0'+i/10%10;name[6]='0'+i%10;
     if(root->Open(root,&f,name,EFI_FILE_MODE_READ|EFI_FILE_MODE_WRITE,0))break;
     ok=resume(f,st);
     if(f->Close(f))ok=FALSE;
     file=NULL;break;
   }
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

static int expected[2];
static BOOLEAN identity(UINT8 a){
 int r39=reg(a,0x39);
 for(int r=4;r<=7;r++)if(reg(a,r)!=0)return FALSE;
 return (r39==0||r39==0x5a)&&reg(a,9)==0&&reg(a,11)==0&&reg(a,0x32)==0x80&&reg(a,0x30)==expected[(a-72)/2]&&(a==72||a==74)&&reg(a,0x3c)==0x8f&&reg(a,0x3d)==0x61&&reg(a,0x3b)==2&&
 reg(a,0x20)==0xcf&&reg(a,0x25)==0x78&&reg(a,0x26)==0x63&&
 reg(a,0x2f)==0x5e&&reg(a,0x15)==0x2c&&reg(a,0x10)==0;
}
static BOOLEAN known(Reading v){
 for(int i=0;i<4;i+=2)
   if(!((v.r[i]==0&&v.r[i+1]==0)||(v.r[i]==8&&v.r[i+1]==2)))return FALSE;
 return !faults;
}

static BOOLEAN flush(void){
 UINTN n=used;
 if(!file||n>=sizeof(logbuf)||file->Write(file,&n,logbuf)||n!=used||file->Flush(file))return FALSE;
 used=0;return TRUE;
}
static BOOLEAN put(UINT8 a,UINT8 r,UINT8 val){
 if((a!=72&&a!=74)||!((r==16&&val==8)||(r==48&&(val==0||val==144))))return FALSE;
 EFI_SMBUS_DEVICE_ADDRESS dev={0};dev.SmbusDeviceAddress=a;
 UINTN n=1;
 return !mSmbusHc->Execute(mSmbusHc,dev,r,EfiSmbusWriteByte,FALSE,&n,&val)&&n==1;
}
static BOOLEAN dirty[2],cleared[2],zero[2],seen[2],sent[2];
static int first[2];
static BOOLEAN restore(void){
 BOOLEAN ok=TRUE;
 for(int i=0;i<2;i++)if(dirty[i]){
   UINT8 a=72+i*2;
   for(int j=0;j<2;j++){
    BOOLEAN w=put(a,48,0);int r=reg(a,48);
    say(L"Restore ");hex(a);say(w?L" ACK R30=":L" ERR R30=");raw(r);say(L"\r\n");
    if(r==0){dirty[i]=FALSE;break;}
   }
   if(dirty[i])ok=FALSE;
 }
 return ok;
}
static BOOLEAN event;
static BOOLEAN observe(Reading v,int tick){
 display(v);
 for(int i=0;i<2;i++){
  int x=v.r[2*i],y=v.r[2*i+1];
  if(x==0&&y==0){
   if(!zero[i])event=TRUE;
   zero[i]=TRUE;
   if(sent[i])cleared[i]=TRUE;
  }else if(x==8&&y==2&&zero[i]&&!seen[i]){
   seen[i]=event=TRUE;first[i]=tick;
   say(L" NEW@");hex(72+i*2);
  }
 }
 say(L"\r\n");
 return known(v);
}
static BOOLEAN guard(Reading v){
 return known(v)&&identity(72)&&identity(74)&&equal(v,sample())&&equal(v,sample())&&!faults;
}
static BOOLEAN start(EFI_SYSTEM_TABLE *st,Reading v){
 for(int i=0;i<2;i++){
  UINT8 a=72+2*i;
  if(!v.r[2*i]||zero[i])continue;
  if(!guard(v))return FALSE;
  say(L"R10=08 once @");hex(a);say(L"\r\n");
  if(!put(a,16,8))return FALSE;
  sent[i]=TRUE;
  for(int j=0;j<5;j++){
   if(j)st->BootServices->Stall(25000);
   say(L"check ");dec(j);v=sample();
   if(!observe(v,0))return FALSE;
   if(cleared[i])break;
  }
  if(!flush())return FALSE;
 }
 return guard(v);
}

static int adc[2],data31[2];
static Reading snapshot(EFI_SYSTEM_TABLE *st,CHAR16 *label){
 Reading v=sample();
 say(label);stamp(st,0);display(v);say(L"\r\n");
 for(int i=0;i<2;i++){
  int a=72+i*2;
  adc[i]=reg(a,48);data31[i]=reg(a,49);
  hex(a);say(L" R30=");raw(adc[i]);say(L" R31=");raw(data31[i]);
  say(L" R39=");raw(reg(a,57));say(L"\r\n");
 }
 return v;
}
static int nib(char x){return x>='0'&&x<='9'?x-'0':x>='A'&&x<='F'?x-'A'+10:-1;}
static BOOLEAN resume(EFI_FILE_PROTOCOL *f,EFI_SYSTEM_TABLE *st){
 CHAR8 tail[16];UINTN n=sizeof tail;UINT64 size;
 if(f->SetPosition(f,~(UINT64)0)||f->GetPosition(f,&size))return FALSE;
 if(size<n)return TRUE;
 if(f->SetPosition(f,size-n)||f->Read(f,&n,tail)||n!=16)return FALSE;
 // "PENDING C 4949\r\n" only after a verified clean pair
 for(int i=0;i<8;i++)if(tail[i]!="PENDING "[i])return TRUE;
 if((tail[8]!='C'&&tail[8]!='D')||tail[9]!=' '||tail[14]!=13||tail[15]!=10)return FALSE;
 for(int i=10;i<14;i++)if(nib(tail[i])<0)return FALSE;
 file=f;recording=TRUE;
 say(L"FOLLOWUP ");say(name);say(tail[8]=='C'?L" C\r\n":L" D\r\n");
 Reading v=snapshot(st,L"NEXT BOOT ");
 for(int i=0;i<2;i++){
  UINT8 before=nib(tail[10+2*i])*16+nib(tail[11+2*i]);
  hex(72+2*i);say(L" flags 00/00 -> ");raw(v.r[i*2]);say(L"/");raw(v.r[i*2+1]);
  say(L" R30 ");hex(tail[8]=='C'?144:0);say(L" -> ");raw(adc[i]);
  say(L" R31 ");hex(before);say(L" -> ");raw(data31[i]);say(L"\r\n");
 }
 dump();
 BOOLEAN ok=!faults;
 if(tail[8]=='C'&&(adc[0]==144||adc[1]==144)){
  for(int i=0;i<2;i++)expected[i]=adc[i];
  if((adc[0]!=0&&adc[0]!=144)||(adc[1]!=0&&adc[1]!=144)||!identity(72)||!identity(74)||faults)ok=FALSE;
  else{
   for(int i=0;i<2;i++)dirty[i]=adc[i]==144;
   if(!restore())ok=FALSE;
  }
  expected[0]=expected[1]=0;
 }else if(adc[0]||adc[1])ok=FALSE;
 if(!ok)say(L"Unexpected state / read error. Check R30; power off.\r\n");
 if(!flush())return FALSE;
 recording=FALSE;
 say(L"Did this reset reach v23 directly? Y=yes N=needed power off U=unsure\r\n");
 CHAR16 k=key(st);
 recording=TRUE;say(k=='Y'?L"USER DIRECT\r\n":k=='N'?L"USER POWER RECOVERY\r\n":L"USER UNKNOWN\r\n");
 recording=FALSE;
 return flush()&&ok;
}
static BOOLEAN clean(Reading v){
 return known(v)&&!v.r[0]&&!v.r[1]&&!v.r[2]&&!v.r[3];
}
static BOOLEAN prepare(EFI_SYSTEM_TABLE *st,BOOLEAN on){
 Reading v=snapshot(st,L"ENTRY ");
 dump();
 for(int i=0;i<2;i++){
  int mode=reg(72+2*i,79);say(L"R4F=");raw(mode);say(L"\r\n");
  if(mode<0||(mode&1))return FALSE;
 }
 if(!guard(v)||!flush()||!start(st,v)||!clean(sample()))return FALSE;
 if(on)for(int i=0;i<2;i++){
  if(!guard(sample())||!clean(sample()))return FALSE;
  dirty[i]=TRUE;
  if(!put(72+2*i,48,144))return FALSE;
  expected[i]=144;
 }
 if(st->BootServices->Stall(20000))return FALSE;
 v=snapshot(st,L"BASELINE ");
 return clean(v)&&guard(v)&&flush();
}
static BOOLEAN idle(EFI_SYSTEM_TABLE *st){
 say(L"No app SMBus traffic for 180s. Q stops.\r\n");
 stamp(st,0);say(L" QUIET BEGIN\r\n");
 if(!flush())return FALSE;
 int sec=0;
 for(;sec<180;){
  if(st->BootServices->Stall(1000000))return FALSE;
  sec++;
  EFI_INPUT_KEY k;
  if(!st->ConIn->ReadKeyStroke(st->ConIn,&k)&&(k.UnicodeChar=='q'||k.UnicodeChar=='Q'))break;
  if(sec%30==0){dec(sec);say(L" s\r\n");}
 }
 Reading v=snapshot(st,L"QUIET END ");
 say(L"Elapsed steps=");dec(sec);say(L"\r\n");
 for(int i=0;i<2;i++){
  hex(72+i*2);
  if(adc[i]!=expected[i])say(L" ADC state changed!");
  if(v.r[2*i]==8&&v.r[2*i+1]==2)say(sent[i]?L" RECURRENCE":L" FIRST 08/02");
  else if(!v.r[2*i]&&!v.r[2*i+1])say(L" clean at end");
  else say(L" unknown");
  say(L"\r\n");
 }
 dump();return !faults&&sec==180;
}
static BOOLEAN arm(EFI_SYSTEM_TABLE *st,CHAR16 mode){
 Reading v=snapshot(st,L"BEFORE WARM RESET ");
 if(!clean(v)||!guard(v))return FALSE;
 say(mode=='C'?L"PENDING C ":L"PENDING D ");hex(data31[0]);hex(data31[1]);say(L"\r\n");
 if(!flush())return FALSE;
 EFI_STATUS e=file->Close(file);file=NULL;
 if(e)return FALSE;
 st->RuntimeServices->ResetSystem(EfiResetWarm,EFI_SUCCESS,0,NULL);
 return FALSE;
}
EFI_STATUS EFIAPI efi_main(EFI_HANDLE image,EFI_SYSTEM_TABLE *st){
 EFI_BOOT_SERVICES *bs=st->BootServices;EFI_GUID g=EFI_SMBUS_HC_PROTOCOL_GUID;
 out=st->ConOut;out->ClearScreen(out);
 say(L"v23 SY5888 | experimental\r\n");
 if(bs->LocateProtocol(&g,NULL,(VOID**)&mSmbusHc)||!mSmbusHc||!save(bs,image,st,TRUE)){
  say(L"Follow-up, USB or SMBus error. Stop. ENTER\r\n");key(st);return EFI_ABORTED;
 }
 say(L"A = quiet 180s ADC off   B = quiet 180s ADC SWB\r\nC = WARM RESET ADC SWB   D = WARM RESET ADC off\r\nAll: clear 08/02 once if present. C restores ADC on next v23 boot.\r\nENTER = exit. Freeze possible.\r\n");
 CHAR16 c=key(st);
 if(c<'A'||c>'D')return EFI_SUCCESS;
 if(!save(bs,image,st,FALSE)){say(L"USB error. ENTER\r\n");key(st);return EFI_ABORTED;}
 recording=TRUE;say(L"V23 ");say(name);say(L" mode ");CHAR16 m[]={c,0};say(m);say(L"\r\n");
 BOOLEAN ok=FALSE;
 if(c<'C'&&bs->SetWatchdogTimer(300,0,0,NULL))say(L"Watchdog refresh unavailable\r\n");
 if(prepare(st,c=='B'||c=='C')){
  if(c<'C')ok=idle(st);
  else ok=arm(st,c);
 }
 quiet=FALSE;
 if(!ok)say(L"STOP: incomplete, guard, reset or I/O error\r\n");
 if(!restore())say(L"WARNING R30 restore failed. Power off.\r\n");
 snapshot(st,L"EXIT ");say(L"Read errors=");dec(faults);say(L"\r\n");
 recording=FALSE;
 BOOLEAN saved=FALSE;
 if(file){saved=flush();if(file->Close(file))saved=FALSE;}
 say(saved?L"Saved ":L"Check log / reset failed ");say(name);say(L"\r\nENTER to firmware\r\n");key(st);
 return EFI_SUCCESS;
}
