// Adapted from Peter Hu's PmicTest, MIT (see LICENSE.txt), 67fc57a.
// ASUS PRIME B650M-R 4016. Fixed reset methods only. No SMBus.
#include <Uefi.h>
#include <Guid/Acpi.h>
#include <Protocol/Smbios.h>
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
static CHAR16 name[]=L"P27_000.TXT";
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
static UINTN le(UINT8 *p,int count){
 UINTN v=0;while(count)v=v*256+p[--count];return v;
}
static BOOLEAN sumOK(UINT8 *p,UINTN n){
 UINT8 s=0;for(UINTN i=0;i<n;i++)s+=p[i];return !s;
}
static BOOLEAN fadt(UINT8 *p){
 static const UINT8 desc[]={1,8,0,0,0xb2,0,0,0,0,0,0,0,0xbe};
 return p&&same(p,"FACP",4)&&le(p+4,4)==276&&sumOK(p,276)&&
 same(p+10,"ALASKA",6)&&(p[113]&4)&&same(p+116,desc,13)&&le(p+48,4)==0xb2;
}
static BOOLEAN acpi(EFI_SYSTEM_TABLE *st){
 EFI_GUID guid=EFI_ACPI_TABLE_GUID;
 for(UINTN i=0;i<st->NumberOfTableEntries;i++){
  EFI_CONFIGURATION_TABLE *t=&st->ConfigurationTable[i];
  if(!same(&t->VendorGuid,&guid,16))continue;
  UINT8 *r=t->VendorTable;
  if(!r||!same(r,"RSD PTR ",8)||r[15]<2||le(r+20,4)!=36||!sumOK(r,20)||!sumOK(r,36))continue;
  UINT8 *x=(UINT8*)le(r+24,8);
  if(!x||!same(x,"XSDT",4))continue;
  UINTN n=le(x+4,4);
  if(n<44||n>65536||(n-36)%8||!sumOK(x,n))continue;
  for(UINTN j=36;j<n;j+=8){
   UINT8 *p=(UINT8*)le(x+j,8);
   if(p&&same(p,"FACP",4))return fadt(p);
  }
 }
 return FALSE;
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
static BOOLEAN returned;
static BOOLEAN resume(EFI_FILE_PROTOCOL *f,EFI_SYSTEM_TABLE *st){
 CHAR8 tail[13];UINTN n=sizeof tail;UINT64 size;
 if(f->SetPosition(f,~(UINT64)0)||f->GetPosition(f,&size))return FALSE;
 if(size<n)return TRUE;
 if(f->SetPosition(f,size-n)||f->Read(f,&n,tail)||n!=sizeof tail)return FALSE;
 // "P27 WAIT X!\r\n"
 if(!same(tail,"P27 WAIT ",9)||!same(tail+10,"!\r\n",3)||tail[9]<'A'||tail[9]>'E')return TRUE;
 file=f;CHAR16 m[]={tail[9],0};
 if(returned){recording=TRUE;say(L"RESET RETURNED (no automatic fallback)\r\n");recording=FALSE;return flush();}
 recording=TRUE;say(L"NEXT BOOT ");stamp(st,1);say(L"\r\n");recording=FALSE;
 say(L"Previous ");say(name);say(L" mode ");say(m);
 say(L"\r\nY = direct POST   N = hung, needed power off   U = unsure\r\n");
 CHAR16 k=key(st);
 recording=TRUE;say(L"FOLLOWUP ");say(m);
 say(k=='Y'?L" DIRECT\r\n":k=='N'?L" POWER RECOVERY\r\n":L" UNKNOWN\r\n");
 recording=FALSE;return flush();
}
#ifndef TEST_V27
static void output8(UINT16 port,UINT8 data){
 __asm__ volatile ("outb %0, %1"::"a"(data),"d"(port):"memory");
}
#else
static void output8(UINT16 port,UINT8 data);
#endif
static void trigger(EFI_SYSTEM_TABLE *st,CHAR16 c,BOOLEAN boardOK,BOOLEAN acpiOK){
 if(!boardOK)return;
 switch(c){
 case 'A':st->RuntimeServices->ResetSystem(EfiResetWarm,EFI_SUCCESS,0,NULL);break;
 case 'B':st->RuntimeServices->ResetSystem(EfiResetCold,EFI_SUCCESS,0,NULL);break;
 case 'C':if(acpiOK)output8(0xb2,0xbe);break;
 case 'D':if(acpiOK)output8(0xcf9,6);break;
 case 'E':if(acpiOK){output8(0xcf9,2);output8(0xcf9,6);}break;
 }
}
EFI_STATUS EFIAPI efi_main(EFI_HANDLE image,EFI_SYSTEM_TABLE *st){
 EFI_BOOT_SERVICES *bs=st->BootServices;
 out=st->ConOut;out->ClearScreen(out);
 say(L"v27 | PRIME B650M-R 4016 | reset test | no SMBus\r\n");
 if(!save(bs,image,st,TRUE)){say(L"USB / followup error. ENTER\r\n");key(st);return EFI_ABORTED;}
 BOOLEAN b=board(bs),a=acpi(st);
 if(!b){say(L"SMBIOS board/BIOS mismatch. No reset. ENTER\r\n");key(st);return EFI_ABORTED;}
 say(L"A UEFI warm   B UEFI cold\r\n");
 say(a?L"C ACPI B2:BE   D CF9:06   E CF9:02,06\r\n":L"FADT mismatch. C/D/E disabled.\r\n");
 say(L"Select ONE method. POST may hang. ENTER exits.\r\n");
 CHAR16 c=key(st);
 if(c<'A'||c>'E'||(!a&&c>'B'))return EFI_SUCCESS;
 CHAR16 m[]={c,0};
 say(L"Selected ");say(m);say(L". Press R to reset now, any other key cancels.\r\n");
 if(key(st)!='R')return EFI_SUCCESS;
 if(!save(bs,image,st,FALSE)){say(L"No USB log. ENTER\r\n");key(st);return EFI_ABORTED;}
 recording=TRUE;say(L"V27 ");say(name);say(L" mode ");say(m);say(L" ");stamp(st,0);
 say(L"\r\nPRIME B650M-R BIOS 4016; FADT ");
 say(a?L"validated B2:BE\r\n":L"not matched\r\n");
 say(L"P27 WAIT ");say(m);say(L"!\r\n");
 recording=FALSE;
 BOOLEAN ok=flush();if(file->Close(file))ok=FALSE;file=NULL;
 if(!ok){say(L"Log error, cancelled. ENTER\r\n");key(st);return EFI_ABORTED;}
 trigger(st,c,b,a);
 bs->Stall(3000000);
 returned=TRUE;
 if(!save(bs,image,st,TRUE))say(L"Could not log return.\r\n");
 say(L"Reset did not complete. ENTER exits.\r\n");key(st);return EFI_ABORTED;
}
