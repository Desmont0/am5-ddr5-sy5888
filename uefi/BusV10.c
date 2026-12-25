// Adapted from Peter Hu's PmicTest, MIT (see LICENSE.txt), 67fc57a.
// Confirmed host status clear only. No transactions to DIMMs.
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
static CHAR16 name[]=L"AB10000.TXT";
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
   !bs->LocateProtocol(&io,NULL,(VOID**)&cpu)&&cpu&&cpu->Io.Read&&cpu->Io.Write&&
   !cpu->Mem.Read(cpu,EfiCpuIoWidthUint8,0xfed80300,1,&lo)&&lo==0xf7 &&
   !cpu->Mem.Read(cpu,EfiCpuIoWidthUint8,0xfed80301,1,&hi)&&hi==11;
}
static BOOLEAN readStatus(UINT8 *v){
 return cpu->Io.Read(cpu,EfiCpuIoWidthUint8,0xb00,1,v)==EFI_SUCCESS;
}

// Same read sequence in A/B. No DIMM transactions. Only accept v9 baseline 06.
EFI_STATUS EFIAPI efi_main(EFI_HANDLE image,EFI_SYSTEM_TABLE *st){
 EFI_BOOT_SERVICES *bs=st->BootServices;
 UINT8 initial=255,a=255,b=255,after=255,last=255;
 out=st->ConOut;out->ClearScreen(out);recording=TRUE;used=0;
 say(L"AMD SMBus v10 | 1022:790B rev71 | hex | no SPD/PMIC access\r\n");
 if(!match(bs)||!readStatus(&initial)){say(L"Unsupported hardware or read failure.\r\n");goto stop;}
 say(L"Port 0B00 initial: ");hex(initial);say(L"\r\n");
 if(initial!=6){say(L"Expected 06. No write or reset.\r\n");goto stop;}
 recording=FALSE;
 say(L"A: keep 06 + warm reset\r\nB: clear 06 + warm reset\r\nC: clear 06 only\r\nENTER: exit\r\n");
 CHAR16 c=key(st);
 if(c!='A'&&c!='B'&&c!='C')return EFI_SUCCESS;
 recording=TRUE;
 say(c=='A'?L"Mode A | control | warm\r\n":c=='B'?L"Mode B | clear   | warm\r\n":L"Mode C | clear   | stay\r\n");
 recording=FALSE;
 say(L"Y confirms. Other key exits.\r\n");
 if(key(st)!='Y')return EFI_SUCCESS;
 if(!save(bs,image)){say(L"Baseline save failed. Cancelled.\r\n");goto exit;}
 say(L"Baseline: ");say(name);say(L"\r\n");recording=TRUE;
 if(!match(bs)||!readStatus(&a)||bs->Stall(1000)||!readStatus(&b)||a!=6||b!=6){
   say(L"Hardware or status changed. No write.\r\n");goto stop;
 }
 UINT8 expected=c=='A'?6:0;
 if(c!='A'&&cpu->Io.Write(cpu,EfiCpuIoWidthUint8,0xb00,1,&b)!=EFI_SUCCESS){
   say(L"Status write error.\r\n");goto stop;
 }
 BOOLEAN ok=readStatus(&after);
 say(c=='A'?L"Write: no  | Readback: ":L"Write: yes | Readback: ");
 if(ok)hex(after);else say(L"??");
 say(L"\r\n");
 if(!ok||after!=expected){say(L"Unexpected readback.\r\n");goto stop;}
 say(c=='C'?L"Clear only. No reset.\r\n":L"Ready for warm reset pending final check.\r\n");
 recording=FALSE;
 if(!save(bs,image)){say(L"Report save failed. No reset.\r\n");goto exit;}
 say(L"Report: ");say(name);say(L"\r\n");
 if(!readStatus(&last)||last!=expected){
   recording=TRUE;say(L"Final check failed or changed.\r\n");goto stop;
 }
 if(c=='C')goto exit;
 st->RuntimeServices->ResetSystem(EfiResetWarm,EFI_SUCCESS,0,NULL);
 recording=TRUE;say(L"Reset returned unexpectedly.\r\n");
stop:
 say(L"Experiment stopped.\r\n");recording=FALSE;
 if(save(bs,image)){say(L"Saved: ");say(name);}else say(L"Save failed.");
exit:
 say(L"\r\nENTER to exit.\r\n");key(st);return EFI_SUCCESS;
}
