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
static CHAR16 name[]=L"P22_000.TXT";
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
static BOOLEAN put(UINT8 a,UINT8 r,UINT8 val){
 if((a!=72&&a!=74)||!((r==16&&val==8)||(r==48&&(val==0||val==128||val==144||val==168))))return FALSE;
 EFI_SMBUS_DEVICE_ADDRESS dev={0};dev.SmbusDeviceAddress=a;
 UINTN n=1;
 return !mSmbusHc->Execute(mSmbusHc,dev,r,EfiSmbusWriteByte,FALSE,&n,&val)&&n==1;
}
static BOOLEAN dirty[2],swb[2],cleared[2],zero[2],seen[2],sent[2];
static int first[2],last[2];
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
static BOOLEAN channel(EFI_SYSTEM_TABLE *st,int code){
 say(code==128?L" SWA":code==144?L" SWB":L" VIN");
 for(int i=0;i<2;i++){
  if(code==144&&!swb[i])continue;
  UINT8 a=72+2*i;
  if(reg(a,48)!=last[i]||faults)return FALSE;
  dirty[i]=TRUE;
  if(!put(a,48,code)){say(L" R30 write failed @");hex(a);return FALSE;}
  last[i]=code;
 }
 if(st->BootServices->Stall(20000))return FALSE;
 for(int i=0;i<2;i++){
  say(L" ");
  if(code==144&&!swb[i]){say(L"na");continue;}
  UINT8 a=72+2*i;
  int r=reg(a,48);
  if(r!=code){say(L"R30 mismatch=");raw(r);return FALSE;}
  int n=reg(a,49);raw(n);say(L"/");
  if(n<=0)say(L"?");else{if(n==255)say(L">=");dec(n*(code==168?70:15));}
  if(faults)return FALSE;
 }
 return TRUE;
}
static BOOLEAN run(EFI_SYSTEM_TABLE *st,BOOLEAN adc){
 Reading v=sample();say(L"Entry");observe(v,0);
 dump();
 for(int i=0;i<2;i++){
  unsigned old=faults;
  int mode=reg(72+2*i,0x4f);
  say(L"R4F @");hex(72+2*i);say(L"=");raw(mode);
  swb[i]=mode>=0&&!(mode&1);
  if(!swb[i])say(L" SWB skipped");
  say(L"\r\n");
  faults=old; // optional phase register may be inaccessible
  if(mode>=0&&(mode&1)&&v.r[2*i]){say(L"Dual phase: cannot acknowledge SWB\r\n");return FALSE;}
 }
 say(L"RTC tick ~1s. Each channel 48 then 4A hex/mV; aux R0C/R0E/R0F/R33 raw.\r\n");
 if(!guard(v)){say(L"Preflight mismatch: no writes\r\n");return FALSE;}
 if(!flush())return FALSE;
 if(!start(st,v)){say(L"Clear stage stopped\r\n");return FALSE;}
 say(L"Monitoring ~120s. Q stops. No reset.\r\n");
 for(int t=1;t<=120;t++){
  EFI_INPUT_KEY k;
  if(!st->ConIn->ReadKeyStroke(st->ConIn,&k)&&(k.UnicodeChar=='q'||k.UnicodeChar=='Q')){
    say(L"Stopped by Q\r\n");return TRUE;
  }
  quiet=t!=1&&t%10!=0;
  event=FALSE;stamp(st,t);
  v=sample();
  if(!observe(v,t))return FALSE;
  for(int i=0;i<2;i++){
   UINT8 a=72+2*i;
   if(reg(a,9)!=0||reg(a,11)!=0||reg(a,50)!=128||faults)return FALSE;
  }
  quiet=TRUE;
  if(adc){
   if(!channel(st,128)||!channel(st,144)||!channel(st,168))return FALSE;
   for(int i=0;i<2;i++){
    UINT8 a=72+2*i;
    say(L" aux ");raw(reg(a,12));say(L"/");raw(reg(a,14));say(L"/");raw(reg(a,15));say(L"/");raw(reg(a,51));
   }
   if(faults)return FALSE;
  }else st->BootServices->Stall(60000);
  say(L" post");
  if(!observe(sample(),t))return FALSE;
  if(event){quiet=FALSE;say(L"Status change at tick ");dec(t);say(L" (see log)\r\n");}
  if(event||t%5==0||t==1)if(!flush())return FALSE;
  if(st->BootServices->Stall(940000))return FALSE;
 }
 quiet=FALSE;say(L"Completed 120 cycles\r\n");return TRUE;
}

EFI_STATUS EFIAPI efi_main(EFI_HANDLE image,EFI_SYSTEM_TABLE *st){
 EFI_BOOT_SERVICES *bs=st->BootServices;EFI_GUID g=EFI_SMBUS_HC_PROTOCOL_GUID;
 out=st->ConOut;out->ClearScreen(out);
 say(L"v22 | SY5888 | no reboot | experimental, freeze possible\r\nA = R10 clear 08/02 once + R30 ADC (SWA/SWB/VIN)\r\nC = same clear + status only, ADC off\r\nENTER = exit without test\r\n");
 CHAR16 c=key(st);
 if(c!='A'&&c!='C')return EFI_SUCCESS;
 if(bs->LocateProtocol(&g,NULL,(VOID**)&mSmbusHc)||!mSmbusHc||!save(bs,image)){
  say(L"No SMBus or USB log. ENTER\r\n");key(st);return EFI_ABORTED;
 }
 recording=TRUE;say(L"V22 ");say(name);say(c=='A'?L" ADC\r\n":L" CONTROL\r\n");
 BOOLEAN ok=run(st,c=='A');
 quiet=FALSE;
 if(!ok)say(L"\r\nABORT: guard, SMBus or USB failure\r\n");
 BOOLEAN restored=restore();
 if(!restored)say(L"WARNING R30 restore unverified. Power off.\r\n");
 say(L"Final (121 = exit marker) ");stamp(st,121);observe(sample(),121);
 dump();
 for(int i=0;i<2;i++){
  hex(72+i*2);say(sent[i]?(cleared[i]?L" clear confirmed":L" clear NOT confirmed"):L" no clear sent");
  if(seen[i]){say(sent[i]?L" RECURRENCE tick ":L" FIRST 08/02 tick ");dec(first[i]);}
  else say(zero[i]?L" no new 08/02 observed":L" no clean baseline");
  say(L"\r\n");
 }
 say(L"Read errors=");dec(faults);say(L"\r\n");
 recording=FALSE;
 BOOLEAN saved=flush();if(file->Close(file))saved=FALSE;
 say(saved?L"Saved ":L"USB ERROR, partial log ");say(name);say(L"\r\nENTER to firmware\r\n");key(st);
 return EFI_SUCCESS;
}
