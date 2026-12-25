// Adapted from Peter Hu's PmicTest, MIT (see LICENSE.txt), 67fc57a.
// JESD301-2 7.2.3 only. No programming or reset. SY5888 hardware unverified.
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
static CHAR16 name[]=L"P24_000.TXT";
static EFI_FILE_PROTOCOL *file;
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

static BOOLEAN identity(UINT8 a){
 int r39=reg(a,0x39);
 for(int r=4;r<=7;r++)if(reg(a,r)!=0)return FALSE;
 return (r39==0||r39==0x5a)&&reg(a,9)==0&&reg(a,11)==0&&reg(a,0x32)==0x80&&reg(a,0x30)==0&&(a==72||a==74)&&reg(a,0x3c)==0x8f&&reg(a,0x3d)==0x61&&reg(a,0x3b)==2&&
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

// The only supported bus writes. No caller-supplied register or data.
enum Step { LSB, MSB, OPEN_VENDOR, CLOSE_VENDOR };
static BOOLEAN command(UINT8 a,enum Step op){
 static const UINT8 addr[]={0x37,0x38,0x39,0x39};
 static const UINT8 value[]={0x73,0x94,0x40,0x00};
 if((a!=0x48&&a!=0x4a)||(unsigned)op>CLOSE_VENDOR)return FALSE;
 EFI_SMBUS_DEVICE_ADDRESS dev={0};dev.SmbusDeviceAddress=a;
 UINTN n=1;UINT8 data=value[op];
 return mSmbusHc->Execute(mSmbusHc,dev,addr[op],EfiSmbusWriteByte,FALSE,&n,&data)==EFI_SUCCESS&&n==1;
}
typedef struct {UINT8 b[48];int count;} Page;
static Page before[2],first[2],second[2],after[2];
static BOOLEAN valid[2],unsafe;
static BOOLEAN readPage(UINT8 a,Page *p){
 p->count=0;
 for(int i=0;i<48;i++){
  int x=reg(a,64+i);if(x<0)return FALSE;
  p->b[i]=x;p->count++;
 }
 return TRUE;
}
static BOOLEAN uniform(Page *p,int x){
 if(p->count!=48)return FALSE;
 for(int i=0;i<48;i++)if(p->b[i]!=x)return FALSE;
 return TRUE;
}
static int diff(Page *p,Page *q){
 int n=0;
 for(int i=0;i<48;i++)if(p->b[i]!=q->b[i])n++;
 return n;
}
static void printPage(CHAR16 *tag,UINT8 a,Page *p){
 quiet=TRUE;say(tag);say(L" @");hex(a);say(L" n=");dec(p->count);say(L"\r\n");
 for(int i=0;i<48;i++){
  if(i%16==0){say(L"R");hex(64+i);say(L" ");}
  raw(i<p->count?p->b[i]:-1);say(i%16==15?L"\r\n":L" ");
 }
 quiet=FALSE;
}
static BOOLEAN pairOK(void){
 Reading v=sample();
 return known(v)&&identity(72)&&identity(74)&&equal(v,sample())&&!faults;
}
static BOOLEAN trial(int i){
 UINT8 a=72+2*i;
 if(!pairOK()){say(L"Guard failed. Stop.\r\n");return FALSE;}
 say(L"PMIC ");hex(a);say(L" one JEDEC default access attempt\r\n");
 if(!flush())return FALSE;
 // Never wait for console, USB or keyboard while access may be open.
 int step=0;
 if(command(a,LSB)){
  step=1;
  if(command(a,MSB)){
   step=2;
   if(command(a,OPEN_VENDOR)){
    step=3;
    if(readPage(a,&first[i]))readPage(a,&second[i]);
   }
  }
 }
 // Also close after a transport failure: an unacknowledged transfer might have arrived.
 BOOLEAN ack=command(a,CLOSE_VENDOR);
 BOOLEAN masked=ack&&readPage(a,&after[i])&&uniform(&after[i],0);
 BOOLEAN retry=!masked;
 if(retry){
  ack=command(a,CLOSE_VENDOR);
  masked=ack&&readPage(a,&after[i])&&uniform(&after[i],0);
 }
 unsafe=!ack||!masked;
 if(retry)say(L"First lock check failed; retried LOCK only\r\n");
 say(L"Access steps ACK=");dec(step);say(ack?L" close ACK":L" close ERROR");
 say(masked?L" post-read all zero\r\n":L" post-read NOT masked or incomplete\r\n");
 printPage(L"READ1",a,&first[i]);printPage(L"READ2",a,&second[i]);printPage(L"POST",a,&after[i]);
 if(unsafe){say(L"WARNING lock unverified. Power down fully.\r\n");return FALSE;}
 if(step!=3||faults||first[i].count!=48||second[i].count!=48){
  say(L"Transport error; inconclusive. Stop.\r\n");return FALSE;
 }
 int d=diff(&first[i],&second[i]);
 if(d){say(L"UNSTABLE bytes=");dec(d);say(L"\r\n");}
 else if(uniform(&first[i],0))say(L"ALL ZERO - access not demonstrated\r\n");
 else if(uniform(&first[i],255))say(L"ALL FF - inconclusive\r\n");
 else{valid[i]=TRUE;say(L"STABLE DATA - access likely\r\n");}
 return flush();
}
static BOOLEAN run(void){
 say(L"PRE host");display(sample());say(L"\r\n");dump();
 if(!pairOK()){say(L"Pair mismatch / read failure. No writes.\r\n");return FALSE;}
 for(int i=0;i<2;i++){
  int a=72+i*2;
  BOOLEAN ok=readPage(a,&before[i]);
  printPage(L"BEFORE",a,&before[i]);
  if(!ok||!uniform(&before[i],0)){say(L"Unexpected initial access or read failure. No writes.\r\n");return FALSE;}
 }
 if(!flush()||!trial(0)||!trial(1))return FALSE;
 if(valid[0]&&valid[1]){
  say(L"48 vs 4A different bytes=");dec(diff(&first[0],&first[1]));say(L"\r\n");
  quiet=TRUE;
  for(int j=0;j<48;j++)if(first[0].b[j]!=first[1].b[j]){
   say(L"DIFF R");hex(64+j);say(L" ");hex(first[0].b[j]);say(L" ");hex(first[1].b[j]);say(L"\r\n");
  }
  quiet=FALSE;
 }
 return TRUE;
}
EFI_STATUS EFIAPI efi_main(EFI_HANDLE image,EFI_SYSTEM_TABLE *st){
 EFI_BOOT_SERVICES *bs=st->BootServices;EFI_GUID g=EFI_SMBUS_HC_PROTOCOL_GUID;
 out=st->ConOut;out->ClearScreen(out);
 say(L"v24 SY5888 | experimental | no reboot\r\nA = one JEDEC default attempt per PMIC, read 40-6F twice and lock\r\nOnly R37/R38/R39 access commands. No MTP programming.\r\nFreeze possible. ENTER = exit without test\r\n");
 if(key(st)!='A')return EFI_SUCCESS;
 if(bs->LocateProtocol(&g,NULL,(VOID**)&mSmbusHc)||!mSmbusHc||!save(bs,image)){
  say(L"No SMBus or USB log. ENTER\r\n");key(st);return EFI_ABORTED;
 }
 recording=TRUE;say(L"V24 ");say(name);say(L" ");stamp(st,0);say(L"\r\n");
 BOOLEAN ok=run();
 if(!unsafe){say(L"POST host");display(sample());say(L"\r\n");dump();}
 say(ok?L"Scan finished. ":L"Stopped early. ");say(L"Read errors=");dec(faults);say(L"\r\n");
 recording=FALSE;
 BOOLEAN saved=flush();if(file->Close(file))saved=FALSE;
 say(saved?L"Saved ":L"USB ERROR - check ");say(name);
 if(unsafe)say(L"\r\nWARNING: lock unverified. Power off, remove AC power.");
 else {say(L"\r\nENTER to firmware\r\n");key(st);}
 if(unsafe)key(st);
 return EFI_SUCCESS;
}
