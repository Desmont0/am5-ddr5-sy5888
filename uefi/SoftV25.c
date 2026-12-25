// Adapted from Peter Hu's PmicTest, MIT (see LICENSE.txt), 67fc57a.
// JESD301-2 tables 122 and 126. Paired host soft stop only.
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
static CHAR16 name[]=L"P25_000.TXT";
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


static BOOLEAN identity(UINT8 a){
 int r39=reg(a,0x39);
 for(int r=4;r<=7;r++)if(reg(a,r)!=0)return FALSE;
 return (r39==0||r39==0x5a)&&reg(a,9)==0&&reg(a,11)==0&&reg(a,0x32)==0x80&&reg(a,0x30)==0&&(a==72||a==74)&&reg(a,0x3c)==0x8f&&reg(a,0x3d)==0x61&&reg(a,0x3b)==2&&
 reg(a,0x20)==0xcf&&reg(a,0x25)==0x78&&reg(a,0x21)==0x78&&reg(a,0x27)==0x78&&reg(a,0x28)==0x63&&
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

// Only 63->62 and 62->63, never alter threshold bits. No MTP commands.
static int addr(int k){return k<2?72:74;}
static int rail(int k){return (k&1)?0x26:0x22;}
static BOOLEAN setTime(int k,int val){
 if(k<0||k>3||(val!=0x62&&val!=0x63))return FALSE;
 int a=addr(k),r=rail(k);
 int prev=reg(a,r);
 if(prev!=(val^1))return FALSE;
 EFI_SMBUS_DEVICE_ADDRESS dev={0};dev.SmbusDeviceAddress=a;
 UINT8 data=val;UINTN n=1;
 EFI_STATUS e=mSmbusHc->Execute(mSmbusHc,dev,r,EfiSmbusWriteByte,FALSE,&n,&data);
 int back=reg(a,r);
 return !e&&n==1&&back==val;
}
static BOOLEAN match(int val){
 for(int i=0;i<4;i++)if(reg(addr(i),rail(i))!=val)return FALSE;
 return TRUE;
}
static BOOLEAN pair(void){return identity(72)&&identity(74);}
static BOOLEAN touched[4],warning;
static void snap(EFI_SYSTEM_TABLE *st,CHAR16 *s){
 say(s);stamp(st,0);display(sample());say(L"\r\n");
 for(int i=0;i<4;i+=2){
  hex(addr(i));say(L" R22/R26=");raw(reg(addr(i),34));say(L"/");raw(reg(addr(i),38));say(L" ");
 }
 say(L"\r\n");
}
static BOOLEAN restore(void){
 BOOLEAN ok=TRUE;
 for(int k=3;k>=0;k--)if(touched[k]){
  for(int j=0;j<2;j++){
   int v=reg(addr(k),rail(k));
   if(v==99){touched[k]=FALSE;break;}
   if(v==98&&setTime(k,99)){touched[k]=FALSE;break;}
  }
  if(touched[k])ok=FALSE;
 }
 if(!ok||!match(99)){warning=TRUE;return FALSE;}
 return TRUE;
}
static BOOLEAN recovery(void){
 if(!pair()||faults)return FALSE;
 BOOLEAN need[4];
 for(int k=0;k<4;k++){
  int v=reg(addr(k),rail(k));
  if(v!=98&&v!=99)return FALSE;
  need[k]=v==98;
 }
 for(int k=0;k<4;k++)touched[k]=need[k];
 return restore();
}
static BOOLEAN resume(EFI_FILE_PROTOCOL *f,EFI_SYSTEM_TABLE *st){
 CHAR8 tail[16];UINTN n=sizeof tail;UINT64 size;
 if(f->SetPosition(f,~(UINT64)0)||f->GetPosition(f,&size))return FALSE;
 if(size<n)return TRUE;
 if(f->SetPosition(f,size-n)||f->Read(f,&n,tail)||n!=16)return FALSE;
 for(int i=0;i<16;i++)if(tail[i]!="P25 RESET 6262\r\n"[i])return TRUE;
 file=f;recording=TRUE;
 say(L"FOLLOWUP ");say(name);say(L"\r\n");
 snap(st,L"NEXT BOOT ");
 dump();
 say(match(98)?L"All four read 62 after POST\r\n":match(99)?L"All four read 63 after POST\r\n":L"Mixed / unknown after POST\r\n");
 BOOLEAN ok=recovery();
 snap(st,L"AFTER RESTORE ");
 say(ok?L"Stock 63 verified\r\n":L"WARNING: stock not verified. Fully power off.\r\n");
 if(!flush()||!ok)return FALSE;
 recording=FALSE;
 say(L"Direct POST? Y=yes N=needed power off U=unsure\r\n");
 CHAR16 k=key(st);
 recording=TRUE;say(k=='Y'?L"USER DIRECT\r\n":k=='N'?L"USER POWER RECOVERY\r\n":L"USER UNKNOWN\r\n");
 recording=FALSE;
 return flush()&&!faults;
}
static BOOLEAN apply2(EFI_SYSTEM_TABLE *st,Reading v){
 if(!pair()||!match(99)||!equal(v,sample())||faults)return FALSE;
 for(int k=0;k<4;k++){
  touched[k]=TRUE;
  if(!setTime(k,98))return FALSE;
 }
 if(st->BootServices->Stall(50000))return FALSE;
 snap(st,L"2ms ");
 return match(98)&&pair()&&equal(v,sample())&&!faults;
}
static BOOLEAN run(EFI_SYSTEM_TABLE *st,CHAR16 c){
 snap(st,L"START ");dump();Reading v=sample();
 if(!flush())return FALSE;
 if(c=='R')return recovery();
 if(!known(v)||!pair()||!match(99)||!equal(v,sample())||faults){
  say(L"Unexpected baseline; no writes\r\n");return FALSE;
 }
 if(!apply2(st,v))return FALSE;
 if(!restore())return FALSE;
 snap(st,L"SELFTEST RESTORED ");
 if(!match(99)||!equal(v,sample())||faults)return FALSE;
 say(L"PASS 63 -> 62 -> 63 on both rails of both PMICs\r\n");
 if(!flush())return FALSE;
 if(c=='A')return TRUE;
 if(c!='B'||!apply2(st,v))return FALSE;
 say(L"BEFORE warm reset; expected R22/R26=62/62 on both\r\n");
 if(!flush())return FALSE;
 if(!match(98)||!equal(v,sample())||faults)return FALSE;
 say(L"P25 RESET 6262\r\n");
 if(!flush())return FALSE;
 EFI_STATUS e=file->Close(file);file=NULL;
 if(e)return FALSE;
 st->RuntimeServices->ResetSystem(EfiResetWarm,EFI_SUCCESS,0,NULL);
 return FALSE;
}
EFI_STATUS EFIAPI efi_main(EFI_HANDLE image,EFI_SYSTEM_TABLE *st){
 EFI_BOOT_SERVICES *bs=st->BootServices;EFI_GUID g=EFI_SMBUS_HC_PROTOCOL_GUID;
 out=st->ConOut;out->ClearScreen(out);
 say(L"v25 SY5888 | experimental | host SWA+SWB soft stop only\r\n");
 if(bs->LocateProtocol(&g,NULL,(VOID**)&mSmbusHc)||!mSmbusHc||!save(bs,image,st,TRUE)){
  say(L"USB, SMBus or recovery error. Power off fully if 62 pending.\r\n");key(st);return EFI_ABORTED;
 }
 say(L"A = test 4->2->4 ms, no reset\r\nB = same test then 2 ms + ONE warm reset. Boot v25 again to restore!\r\nR = restore 62 to 63 only. ENTER = exit.\r\nNo MTP, voltage or flag writes. POST may hang.\r\n");
 CHAR16 c=key(st);
 if(c!='A'&&c!='B'&&c!='R')return EFI_SUCCESS;
 if(!save(bs,image,st,FALSE)){say(L"USB error. ENTER\r\n");key(st);return EFI_ABORTED;}
 recording=TRUE;say(L"V25 ");say(name);say(L" mode ");CHAR16 m[]={c,0};say(m);say(L"\r\n");
 BOOLEAN ok=run(st,c);
 if(!ok){
  say(L"STOP: guard / verification / USB / reset failed\r\n");
  if(touched[0]||touched[1]||touched[2]||touched[3])restore();
  if(c=='R')warning=TRUE;
 }
 snap(st,L"END ");say(L"Read errors=");dec(faults);say(L"\r\n");
 if(warning)say(L"WARNING stock unverified. Fully power off.\r\n");
 recording=FALSE;
 BOOLEAN saved=FALSE;
 if(file){saved=flush();if(file->Close(file))saved=FALSE;}
 say(saved?L"Saved ":L"Check log / reset failed ");say(name);say(L"\r\nENTER to firmware\r\n");key(st);
 return EFI_SUCCESS;
}
