// Adapted from Peter Hu's PmicTest, MIT (see LICENSE.txt), 67fc57a.
// ASUS PRIME B650M-R 4016. Warm and cold, before and after ExitBootServices.
#include <Uefi.h>
#include <Protocol/Smbios.h>
#include <Protocol/GraphicsOutput.h>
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
static CHAR16 name[]=L"P31_000.TXT";
static EFI_FILE_PROTOCOL *file;
static UINTN trial=1;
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
     trial=i;
     if(i==1){ok=TRUE;break;}
     i--;name[4]='0'+i/100;name[5]='0'+i/10%10;name[6]='0'+i%10;
     if(root->Open(root,&f,name,EFI_FILE_MODE_READ|EFI_FILE_MODE_WRITE,0))break;
     ok=resume(f,st);
     if(f->Close(f))ok=FALSE;
     file=NULL;break;
   }
   if(i!=trial)break;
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
static void stamp(EFI_SYSTEM_TABLE *st,UINTN tick){
 EFI_TIME t;
 say(L"tick=");dec(tick);
 if(!st->RuntimeServices->GetTime(&t,NULL)){
   say(L" RTC=");dec(t.Hour);say(L":");dec(t.Minute);say(L":");dec(t.Second);
 }
}

static BOOLEAN flush(void){
 UINTN n=used;
 if(!file||n>=sizeof(logbuf)||file->Write(file,&n,logbuf)||n!=used||file->Flush(file))return FALSE;
 used=0;return TRUE;
}


static BOOLEAN same(const VOID *x,const VOID *y,UINTN n){
 for(UINTN i=0;i<n;i++)if(((UINT8*)x)[i]!=((UINT8*)y)[i])return FALSE;
 return TRUE;
}
static BOOLEAN field(EFI_SMBIOS_PROTOCOL *s,EFI_SMBIOS_TYPE type,const char *want){
 EFI_SMBIOS_HANDLE h=0xfffe;EFI_SMBIOS_TABLE_HEADER *hdr=NULL;
 if(s->GetNext(s,&h,&type,&hdr,NULL)||!hdr||hdr->Length<6)return FALSE;
 UINT8 idx=((UINT8*)hdr)[5];if(!idx)return FALSE;
 char *p=(char*)hdr+hdr->Length;
 for(int k=1;k<idx;k++){
  if(!*p)return FALSE;
  while(*p)p++;
  p++;
 }
 while(*want)if(*p++!=*want++)return FALSE;
 while(*p==' ')p++;
 return !*p;
}
static BOOLEAN board(EFI_BOOT_SERVICES *bs){
 EFI_SMBIOS_PROTOCOL *s=NULL;EFI_GUID g=EFI_SMBIOS_PROTOCOL_GUID;
 return !bs->LocateProtocol(&g,NULL,(VOID**)&s)&&s&&field(s,0,"4016")&&field(s,2,"PRIME B650M-R");
}


static const CHAR8 sequence[]="ABDCBACD";
static BOOLEAN waited,cancelled;
static CHAR16 answer;
static BOOLEAN after(CHAR16 m){return m=='B'||m=='D';}
static EFI_RESET_TYPE kind(CHAR16 m){return m=='A'||m=='B'?EfiResetWarm:EfiResetCold;}
static void show(CHAR16 m){
 CHAR16 s[]={m,0};say(s);
 say(kind(m)==EfiResetWarm?L" WARM ":L" COLD ");
 say(after(m)?L"after ExitBootServices":L"before ExitBootServices");
}
static BOOLEAN countdown(EFI_SYSTEM_TABLE *st,BOOLEAN pending){
 EFI_BOOT_SERVICES *bs=st->BootServices;
 EFI_EVENT ev[2]={NULL,st->ConIn->WaitForKey};
 BOOLEAN ok=FALSE;
 waited=TRUE;answer=0;
 if(trial<=8){
  say(L"Next ");dec(trial);say(L"/8 ");show(sequence[trial-1]);
  say(L"\r\nAUTOMATIC RESET in 30 seconds. ENTER cancels.\r\n");
 }else say(L"Final result only. 30 seconds. No further resets.\r\n");
 if(pending)say(L"Previous reset: 2 = needed power button, 3 = unsure, 1 = direct.\r\nNo key = AUTO (unconfirmed). Last selection wins.\r\n");
 if(!ev[1]||bs->CreateEvent(EVT_TIMER,TPL_APPLICATION,NULL,NULL,&ev[0]))return FALSE;
 if(bs->SetTimer(ev[0],TimerRelative,300000000))goto done;
 for(;;){
   UINTN idx;
   if(bs->WaitForEvent(2,ev,&idx))goto done;
   if(!idx){ok=TRUE;break;}
   EFI_INPUT_KEY k;
   if(st->ConIn->ReadKeyStroke(st->ConIn,&k))continue;
   if(k.UnicodeChar==13||k.ScanCode==0x17){cancelled=TRUE;ok=TRUE;break;}
   if(pending&&k.UnicodeChar>='1'&&k.UnicodeChar<='3'){
    answer=k.UnicodeChar;
    say(answer=='2'?L"Selected POWER RECOVERY\r\n":answer=='1'?L"Selected DIRECT\r\n":L"Selected UNKNOWN\r\n");
   }
 }
done:
 if(bs->CloseEvent(ev[0]))ok=FALSE;
 return ok;
}
static BOOLEAN resume(EFI_FILE_PROTOCOL *f,EFI_SYSTEM_TABLE *st){
 CHAR8 tail[13];UINTN n=sizeof tail;UINT64 size;
 if(f->SetPosition(f,~(UINT64)0)||f->GetPosition(f,&size)||size<n||
    f->SetPosition(f,size-n)||f->Read(f,&n,tail)||n!=sizeof tail)return FALSE;
 if(same(tail,"P31 CLOSED!\r\n",13))return TRUE;
 if(trial<2||trial>9||!same(tail,"P31 WAIT ",9)||!same(tail+10,"!\r\n",3)||tail[9]!=sequence[trial-2])return FALSE;
 file=f;CHAR16 m[]={tail[9],0};
 recording=TRUE;quiet=TRUE;say(L"NEXT BOOT ");stamp(st,1);say(L"\r\n");quiet=recording=FALSE;
 say(L"Previous ");say(name);say(L" ");show(m[0]);say(L"\r\n");
 if(!countdown(st,TRUE))return FALSE;
 if(cancelled&&!answer){used=0;return TRUE;}
 recording=TRUE;say(L"FOLLOWUP ");say(m);
 say(answer=='2'?L" POWER RECOVERY\r\n":answer=='1'?L" DIRECT\r\n":answer=='3'?L" UNKNOWN\r\n":L" AUTO UNCONFIRMED\r\n");
 say(L"P31 CLOSED!\r\n");recording=FALSE;
 return flush();
}
// Only a diagnostic marker on failure. Never call console or file services after EBS.
static volatile UINT32 *pixels;
static UINTN stride;
static void captureDisplay(EFI_SYSTEM_TABLE *st){
 EFI_GUID guid=EFI_GRAPHICS_OUTPUT_PROTOCOL_GUID;EFI_GRAPHICS_OUTPUT_PROTOCOL *g=NULL;
 if(st->BootServices->HandleProtocol(st->ConsoleOutHandle,&guid,(VOID**)&g)||!g||!g->Mode||!g->Mode->Info)return;
 EFI_GRAPHICS_OUTPUT_MODE_INFORMATION *i=g->Mode->Info;
 if(i->PixelFormat>PixelBlueGreenRedReserved8BitPerColor||i->HorizontalResolution<320||i->VerticalResolution<40||
    i->PixelsPerScanLine<320||i->PixelsPerScanLine>32768||!g->Mode->FrameBufferBase||
    g->Mode->FrameBufferSize<(UINTN)i->PixelsPerScanLine*40*4)return;
 stride=i->PixelsPerScanLine;pixels=(volatile UINT32*)(UINTN)g->Mode->FrameBufferBase;
}
static EFI_MEMORY_DESCRIPTOR mapbuf[16384];
static int runReset(EFI_HANDLE image,EFI_BOOT_SERVICES *bs,EFI_RESET_SYSTEM reset,CHAR16 mode){
 if(after(mode)){
   for(int i=0;i<4;i++){
     UINTN n=sizeof mapbuf,mapkey,ds;UINT32 ver;
     if(bs->GetMemoryMap(&n,mapbuf,&mapkey,&ds,&ver))return 1;
     EFI_STATUS r=bs->ExitBootServices(image,mapkey);
     if(r==EFI_SUCCESS)break;
     if(r!=EFI_INVALID_PARAMETER||i==3)return 1;
   }
 }
 reset(kind(mode),EFI_SUCCESS,0,NULL);
 return 2;
}
EFI_STATUS EFIAPI efi_main(EFI_HANDLE image,EFI_SYSTEM_TABLE *st){
 EFI_BOOT_SERVICES *bs=st->BootServices;
 EFI_RESET_SYSTEM reset=st->RuntimeServices->ResetSystem;
 out=st->ConOut;out->ClearScreen(out);quiet=recording=waited=cancelled=FALSE;used=0;trial=1;
 say(L"v31 | Auto | 8 resets | NO PMIC access | ENTER stops\r\n");
 if(!reset||!st->ConIn||!board(bs)){say(L"Unsupported board or firmware. No reset.\r\n");return EFI_UNSUPPORTED;}
 captureDisplay(st);
 if(!save(bs,image,st,TRUE))goto fail;
 if(cancelled)return EFI_SUCCESS;
 if(trial>8){say(L"All 8 recorded. Finished. No more resets.\r\n");bs->Stall(2500000);return EFI_SUCCESS;}
 if(!waited&&!countdown(st,FALSE))goto fail;
 if(cancelled)return EFI_SUCCESS;
 CHAR16 m[]={sequence[trial-1],0};
 if(!save(bs,image,st,FALSE))goto fail;
 recording=TRUE;say(L"v31 trial ");dec(trial);say(L" ");show(m[0]);say(L"\r\n");
 say(L"ARMED ");stamp(st,0);say(L"\r\nP31 WAIT ");say(m);say(L"!\r\n");recording=FALSE;
 BOOLEAN ok=flush();
 if(file->Close(file)||!ok)goto fail;
 say(L"Reset requested. If magenta bar appears, report 3 next boot.\r\n");
 int failure=runReset(image,bs,reset,m[0]);
 // No fallback reset and no return to the boot manager after an attempted exit.
 if(pixels)for(UINTN y=0;y<40;y++)for(UINTN x=0;x<160*(UINTN)failure;x++)pixels[y*stride+x]=0x00ff00ff;
 for(;;)__asm__ volatile ("pause");
fail:
 recording=quiet=FALSE;
 say(L"USB, timer or history error. No reset. ENTER to exit.\r\n");key(st);return EFI_ABORTED;
}
