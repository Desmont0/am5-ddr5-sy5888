// Adapted from Peter Hu's PmicTest, MIT (see LICENSE.txt), 67fc57a.
// Read-only SPD5118 and PMIC monitoring. No host status clear.
#include <Uefi.h>
#include <Protocol/SmbusHc.h>
static EFI_SMBUS_HC_PROTOCOL *mSmbusHc;
static EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *out;

#include <Protocol/LoadedImage.h>
#include <Protocol/SimpleFileSystem.h>
static CHAR8 logbuf[4096];
static UINTN used;
static BOOLEAN recording;
static void say(CHAR16 *s){
 out->OutputString(out,s);
 if(recording)while(*s && used<sizeof(logbuf))logbuf[used++]=(CHAR8)*s++;
}
static void hex(UINT8 x){
 CHAR16 *digits=L"0123456789ABCDEF";
 CHAR16 buf[]={digits[x>>4],digits[x&15],0}; say(buf);
}
static CHAR16 name[]=L"SEQ_000.TXT";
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



#include <Protocol/PciIo.h>
#include <Protocol/CpuIo2.h>
static EFI_CPU_IO2_PROTOCOL *cpu;
static BOOLEAN match(EFI_BOOT_SERVICES *bs){
 EFI_GUID sm=EFI_SMBUS_HC_PROTOCOL_GUID,pci=EFI_PCI_IO_PROTOCOL_GUID,io=EFI_CPU_IO2_PROTOCOL_GUID;
 EFI_HANDLE *h=NULL;UINTN n=0,s,b,d,f;EFI_PCI_IO_PROTOCOL *dev=NULL;
 if(bs->LocateHandleBuffer(ByProtocol,&sm,NULL,&n,&h)!=EFI_SUCCESS)return FALSE;
 BOOLEAN found=n==1 && bs->HandleProtocol(h[0],&pci,(VOID**)&dev)==EFI_SUCCESS && dev;
 bs->FreePool(h);
 if(!found)return FALSE;
 UINT32 id=0;UINT8 rev=0,lo=0,hi=0;
 return !dev->GetLocation(dev,&s,&b,&d,&f)&& !s&&!b&&d==20&&!f &&
   !dev->Pci.Read(dev,EfiPciIoWidthUint32,0,1,&id)&&id==0x790b1022 &&
   !dev->Pci.Read(dev,EfiPciIoWidthUint8,8,1,&rev)&&rev==0x71 &&
   !bs->LocateProtocol(&io,NULL,(VOID**)&cpu)&&cpu&&cpu->Io.Read&&
   !cpu->Mem.Read(cpu,EfiCpuIoWidthUint8,0xfed80300,1,&lo)&&lo==0xf7 &&
   !cpu->Mem.Read(cpu,EfiCpuIoWidthUint8,0xfed80301,1,&hi)&&hi==11;
}
static BOOLEAN readStatus(UINT8 *v){
 return cpu->Io.Read(cpu,EfiCpuIoWidthUint8,0xb00,1,v)==EFI_SUCCESS;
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
static void temp(UINT8 a){
 say(L"Hub ");hex(a);say(L" ");
 if(reg(a,0)!=0x51||reg(a,1)!=0x18){say(L"ID unavailable\r\n");return;}
 int cfg=reg(a,26);say(L"MR26=");raw(cfg);
 if(cfg<0||cfg&1){say(cfg<0?L" error\r\n":L" disabled\r\n");return;}
 for(int j=0;j<3;j++){
   int hi=reg(a,50),lo=reg(a,49),check=reg(a,50);
   if(hi<0||lo<0||hi!=check)continue;
   say(L" MR50:49=");hex(hi);hex(lo);
   // Linux spd5118_temp_from_reg: signed 11-bit quarter degrees.
   int q=((hi*256+lo)>>2)&2047;if(q>=1024)q-=2048;
   say(L" T=");if(q<0){say(L"-");q=-q;}
   dec(q/4);say(q%4==0?L".00":q%4==1?L".25":q%4==2?L".50":L".75");
   say(L" C\r\n");return;
 }
 say(L" read error\r\n");
}
static BOOLEAN host;
static void sts(void){
 UINT8 v;
 if(host&&readStatus(&v))hex(v);else say(L"--");
}
static CHAR16 selected;
static void group(BOOLEAN pm){
 if(pm){
   for(UINT8 a=72;a<=74;a+=2){
     say(L"PMIC ");hex(a);say(L" R08/R0A=");raw(reg(a,8));say(L"/");raw(reg(a,10));say(L"  ");
   }
 }else{temp(80);temp(82);}
 say(pm?L"Post-P STS=":L"Post-T STS=");sts();say(L"\r\n");
}
static void sample(CHAR16 *label){
 say(label);say(L" STS=");sts();say(L"\r\n");
 switch(selected){
 case 'A':group(TRUE);break;
 case 'B':group(FALSE);break;
 case 'C':group(TRUE);group(FALSE);break;
 case 'D':group(FALSE);group(TRUE);break;
 case 'E':say(L"No DIMM transactions\r\n");break;
 }
}
static int clockSec(EFI_SYSTEM_TABLE *st){
 EFI_TIME t;if(st->RuntimeServices->GetTime(&t,NULL))return -1;
 return t.Hour*3600+t.Minute*60+t.Second;
}
static BOOLEAN waitDelay(EFI_SYSTEM_TABLE *st,UINTN secs){
 EFI_BOOT_SERVICES *bs=st->BootServices;
 EFI_EVENT ev[2];UINTN idx;
 if(!st->ConIn||!st->ConIn->WaitForKey||bs->CreateEvent(EVT_TIMER,0,NULL,NULL,&ev[0]))return FALSE;
 ev[1]=st->ConIn->WaitForKey;
 EFI_STATUS e=bs->SetTimer(ev[0],TimerRelative,secs*10000000ULL);
 if(!e)e=bs->WaitForEvent(2,ev,&idx);
 bs->CloseEvent(ev[0]);
 if(e)return FALSE;
 if(idx){EFI_INPUT_KEY k;st->ConIn->ReadKeyStroke(st->ConIn,&k);return FALSE;}
 return TRUE;
}
EFI_STATUS EFIAPI efi_main(EFI_HANDLE image,EFI_SYSTEM_TABLE *st){
 EFI_BOOT_SERVICES *bs=st->BootServices;EFI_GUID g=EFI_SMBUS_HC_PROTOCOL_GUID;
 out=st->ConOut;out->ClearScreen(out);recording=FALSE;used=0;
 say(L"DDR5 v12 | A PMIC  B Temp  C PMIC->Temp  D Temp->PMIC  E No DIMM\r\n1s between samples | ENTER exit\r\n");
 CHAR16 c=key(st);if(c<'A'||c>'E')return EFI_SUCCESS;
 selected=c;UINTN secs=1;
 CHAR16 choice[]={c,0};
 recording=TRUE;say(L"DDR5 v12 mode ");say(choice);say(L" wait seconds=");dec(secs);say(L"\r\n");
 recording=FALSE;say(L"Y: start and warm reboot. Other key exits. During wait ANY key cancels.\r\n");
 if(key(st)!='Y')return EFI_SUCCESS;
 if(bs->LocateProtocol(&g,NULL,(VOID**)&mSmbusHc)||!mSmbusHc){say(L"No SMBus host.\r\n");goto done;}
 host=match(bs);recording=TRUE;sample(L"START");recording=FALSE;
 if(!save(bs,image)){say(L"USB save failed.\r\n");goto done;}
 say(L"Start file: ");say(name);say(L"  Waiting...\r\n");
 int start=clockSec(st);
 BOOLEAN ok=waitDelay(st,secs);
 int end=clockSec(st);
 recording=TRUE;
 say(L"RTC wait seconds=");if(start<0||end<0)say(L"unknown");else dec((end-start+86400)%86400);
 say(L"\r\n");
 if(ok){sample(L"END");say(L"Warm reset requested after USB flush.\r\n");}
 else say(L"Cancelled or timer failed.\r\n");
 recording=FALSE;
 if(!save(bs,image)){say(L"USB save failed.\r\n");goto done;}
 say(L"Report: ");say(name);say(L"\r\n");
 if(ok)st->RuntimeServices->ResetSystem(EfiResetWarm,EFI_SUCCESS,0,NULL);
done:
 say(L"No reboot. ENTER to exit.\r\n");key(st);return EFI_SUCCESS;
}

