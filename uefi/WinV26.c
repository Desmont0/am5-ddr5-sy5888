// Adapted from Peter Hu's PmicTest, MIT (see LICENSE.txt), 67fc57a.
// JESD301-2 tables 122 and 126. Paired host soft stop only.
#include <Uefi.h>
#include <Protocol/DevicePath.h>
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
static CHAR16 name[]=L"P26_000.TXT";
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

// Only 60..63, never alter threshold bits. No MTP commands.
static int addr(int k){return k<2?72:74;}
static int rail(int k){return (k&1)?0x26:0x22;}
static BOOLEAN setTime(int k,int prev,int val){
 if(k<0||k>3||val<96||val>99||prev<96||prev>99)return FALSE;
 int a=addr(k),r=rail(k);
 if(reg(a,r)!=prev)return FALSE;
 if(prev==val)return TRUE;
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
static BOOLEAN touched[4];
static int initial[4],target;
static void snap(EFI_SYSTEM_TABLE *st,CHAR16 *s){
 say(s);stamp(st,0);display(sample());say(L"\r\n");
 for(int i=0;i<4;i+=2){
  hex(addr(i));say(L" R22/R26=");raw(reg(addr(i),34));say(L"/");raw(reg(addr(i),38));say(L" ");
 }
 say(L"\r\n");
}

// Resolve only the ESP of the Windows disk identified in BCD on this PC.
static const EFI_GUID esp={0x16d7c142,0x3207,0x47a7,{0xa5,0x09,0xf3,0xc2,0x1f,0x14,0xcd,0x9e}};
static const CHAR16 path[]=L"\\EFI\\Microsoft\\Boot\\bootmgfw.efi";
static UINT8 bootpath[4096];
static BOOLEAN makePath(const UINT8 *p){
 UINTN off=0;BOOLEAN found=FALSE;
 while(off+4<=sizeof(bootpath)-sizeof(path)-8){
  const UINT8 *node=p+off;
  UINTN len=node[2]+256u*node[3];
  if(len<4||off+len>sizeof(bootpath)-sizeof(path)-4)return FALSE;
  if(node[0]==END_DEVICE_PATH_TYPE){
   if(!found||node[1]!=END_ENTIRE_DEVICE_PATH_SUBTYPE||len!=4)return FALSE;
   for(UINTN i=0;i<off;i++)bootpath[i]=p[i];
   UINT8 *f=bootpath+off;
   f[0]=MEDIA_DEVICE_PATH;f[1]=MEDIA_FILEPATH_DP;f[2]=sizeof(path)+4;f[3]=0;
   for(UINTN i=0;i<sizeof(path);i++)f[4+i]=((const UINT8*)path)[i];
   f+=4+sizeof(path);f[0]=END_DEVICE_PATH_TYPE;f[1]=END_ENTIRE_DEVICE_PATH_SUBTYPE;f[2]=4;f[3]=0;
   return TRUE;
  }
  if(found)return FALSE;
  if(node[0]==MEDIA_DEVICE_PATH&&node[1]==MEDIA_HARDDRIVE_DP){
   const HARDDRIVE_DEVICE_PATH *hd=(const HARDDRIVE_DEVICE_PATH*)node;
   if(len!=sizeof(*hd)||hd->SignatureType!=SIGNATURE_TYPE_GUID||
      hd->MBRType!=MBR_TYPE_EFI_PARTITION_TABLE_HEADER||hd->PartitionNumber!=1)return FALSE;
   for(int i=0;i<16;i++)if(hd->Signature[i]!=((const UINT8*)&esp)[i])return FALSE;
   found=TRUE;
  }
  off+=len;
 }
 return FALSE;
}
static EFI_HANDLE windows(EFI_BOOT_SERVICES *bs,EFI_HANDLE image){
 EFI_GUID fs=EFI_SIMPLE_FILE_SYSTEM_PROTOCOL_GUID,dp=EFI_DEVICE_PATH_PROTOCOL_GUID;
 EFI_HANDLE *list=NULL,child=NULL;UINTN count=0,matches=0;
 if(bs->LocateHandleBuffer(ByProtocol,&fs,NULL,&count,&list))return NULL;
 for(UINTN i=0;i<count;i++){
  VOID *p=NULL;
  if(!bs->HandleProtocol(list[i],&dp,&p)&&p&&makePath(p))matches++;
 }
 bs->FreePool(list);
 if(matches!=1){say(L"Windows ESP matches: ");dec(matches);say(L"\r\n");return NULL;}
 EFI_STATUS e=bs->LoadImage(FALSE,image,(EFI_DEVICE_PATH_PROTOCOL*)bootpath,NULL,0,&child);
 if(e){
  say(L"LoadImage error ");dec(e&0xffff);say(L"\r\n");
  if(child)bs->UnloadImage(child);
  return NULL;
 }
 return child;
}
static BOOLEAN capture(void){
 if(!pair()||faults)return FALSE;
 for(int k=0;k<4;k++){
  int v=reg(addr(k),rail(k));
  if(v<96||v>99)return FALSE;
  initial[k]=v;
 }
 return TRUE;
}
static BOOLEAN rollback(void){
 BOOLEAN ok=TRUE;
 for(int k=3;k>=0;k--)if(touched[k]){
  for(int j=0;j<2;j++){
   int v=reg(addr(k),rail(k));
   if(v==initial[k]||(v==target&&setTime(k,v,initial[k]))){touched[k]=FALSE;break;}
  }
  if(touched[k])ok=FALSE;
 }
 return ok;
}
static BOOLEAN configure(EFI_SYSTEM_TABLE *st,CHAR16 c){
 if(c=='W')return TRUE;
 if(!capture())return FALSE;
 Reading v=sample();
 if(!known(v)||!equal(v,sample())||faults)return FALSE;
 target=c=='R'?99:99-(c-'A');
 if(target<96||target>99)return FALSE;
 for(int k=0;k<4;k++){
  if(initial[k]==target)continue;
  touched[k]=TRUE;
  if(!setTime(k,initial[k],target))return FALSE;
 }
 if(st->BootServices->Stall(50000)||!match(target)||!pair()||faults)return FALSE;
 snap(st,L"CHECK ");
 if(!match(target)||faults)return FALSE;
 if(c!='R'&&c!='A'&&(!equal(v,sample())||faults))return FALSE;
 say(L"Verified all four = ");hex(target);say(L"\r\n");
 return TRUE;
}
static BOOLEAN closeLog(void){
 recording=FALSE;
 BOOLEAN ok=flush();
 if(file->Close(file))ok=FALSE;
 file=NULL;
 return ok;
}
EFI_STATUS EFIAPI efi_main(EFI_HANDLE image,EFI_SYSTEM_TABLE *st){
 EFI_BOOT_SERVICES *bs=st->BootServices;EFI_GUID g=EFI_SMBUS_HC_PROTOCOL_GUID;
 out=st->ConOut;out->ClearScreen(out);
 say(L"v26 SY5888 | TEMPORARY SWA + SWB soft stop | no MTP\r\n");
 say(L"A 4ms stock | B 2ms | C 1ms | D 0.5ms\r\nA-D: set both DIMMs and start Windows without reset or restore.\r\n");
 say(L"W: log current values and start Windows without PMIC writes\r\nR: restore 4ms only, no Windows | ENTER: exit unchanged\r\nExperimental: freeze or power loss possible.\r\n");
 CHAR16 c=key(st);
 if((c<'A'||c>'D')&&c!='W'&&c!='R')return EFI_SUCCESS;
 if(bs->LocateProtocol(&g,NULL,(VOID**)&mSmbusHc)||!mSmbusHc||!save(bs,image)){
  say(L"USB log or SMBus unavailable. No writes. ENTER\r\n");key(st);return EFI_ABORTED;
 }
 recording=TRUE;say(L"V26 ");say(name);say(L" mode ");CHAR16 m[]={c,0};say(m);say(L"\r\n");
 snap(st,L"BEFORE ");dump();
 EFI_HANDLE child=NULL;
 if(c!='R'){
  child=windows(bs,image);
  if(!child){
   say(L"Windows not loaded. No PMIC writes. ENTER\r\n");closeLog();key(st);return EFI_ABORTED;
  }
  say(L"Windows Boot Manager loaded from internal ESP\r\n");
 }
 BOOLEAN ok=flush()&&configure(st,c);
 if(ok){
  snap(st,L"FINAL ");dump();
  if(c!='W'&&(faults||!match(target)))ok=FALSE;
 }
 say(L"Read errors=");dec(faults);say(L"\r\n");
 if(!ok){
  say(L"STOP: baseline, USB or verification failed.\r\n");
  if(!rollback())say(L"WARNING: rollback unverified. Fully power off.\r\n");
  snap(st,L"STOP ");closeLog();
  if(child)bs->UnloadImage(child);
  say(L"ENTER to firmware\r\n");key(st);return EFI_ABORTED;
 }
 say(child?L"Ready for StartImage; Windows boot not yet confirmed\r\n":L"Stock restored\r\n");
 BOOLEAN saved=closeLog();
 say(saved?L"Saved ":L"USB error ");say(name);say(L"\r\n");
 if(!child){say(L"4ms verified. ENTER to firmware\r\n");key(st);return EFI_SUCCESS;}
 if(!saved){
  bs->UnloadImage(child);
  say(L"Cancelled Windows start. ");
 }else{
  say(L"Starting Windows...\r\n");
  EFI_STATUS e=bs->StartImage(child,NULL,NULL);
  say(L"Windows loader returned: ");dec(e&0xffff);say(L"\r\n");
 }
 if(c>='B'&&c<='D')say(rollback()?L"Previous settings restored\r\n":L"WARNING: fully power off\r\n");
 say(L"ENTER to firmware\r\n");key(st);return EFI_ABORTED;
}
