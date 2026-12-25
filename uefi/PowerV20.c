// Adapted from Peter Hu's PmicTest, MIT (see LICENSE.txt), 67fc57a.
// Read-only SY5888 observations. No unlock, acknowledgement, reset or PMIC writes.
#include <Uefi.h>
#include <Protocol/SmbusHc.h>
static EFI_SMBUS_HC_PROTOCOL *mSmbusHc;
static EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *out;

#include <Protocol/LoadedImage.h>
#include <Protocol/SimpleFileSystem.h>
static CHAR8 logbuf[65536];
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
static CHAR16 name[]=L"P20_000.TXT";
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

static void stamp(EFI_SYSTEM_TABLE *st,UINTN tick){
 EFI_TIME t;
 say(L"tick=");dec(tick);
 if(!st->RuntimeServices->GetTime(&t,NULL)){
   say(L" RTC=");dec(t.Hour);say(L":");dec(t.Minute);say(L":");dec(t.Second);
 }
}

static int base[2][112],snap[2][112];
static unsigned hits[2],valid[2],changes[2];
static int last[2];
static void nl(void){say(L"\r\n");}
static void poll(EFI_SYSTEM_TABLE *st,UINTN tick){
 int v[2][11];UINT8 ids[]={57,58,8,10,11,50,47,4,5,6,7};
 for(int j=0;j<11;j++)for(int i=0;i<2;i++)v[i][j]=reg(72+2*i,ids[j]);
 BOOLEAN show=tick<2||tick%15==0;
 for(int i=0;i<2;i++){
   int x=v[i][0];
   if(x<0)continue;
   if(valid[i]&&last[i]!=x){changes[i]++;show=TRUE;}
   valid[i]++;if(x==90)hits[i]++;last[i]=x;
 }
 quiet=!show;stamp(st,tick);
 for(int i=0;i<2;i++){
   say(i?L" 4A:":L" 48:");
   for(int j=0;j<11;j++){if(j)say(L"/");raw(v[i][j]);}
 }
 nl();quiet=FALSE;
}
static void summary(void){
 for(int i=0;i<2;i++){
   hex(72+2*i);say(L" R39 last valid=");raw(valid[i]?last[i]:-1);
   say(L" 5A/valid=");dec(hits[i]);say(L"/");dec(valid[i]);say(L" changes=");dec(changes[i]);nl();
 }
 say(L"SMBus read errors (incl. vendor area): ");dec(faults);nl();
}
static void rails(int x){
 say((x&64)?L"A":L"-");say((x&16)?L"B":L"-");say((x&8)?L"C":L"-");
}
static void seq(int *r,int start){
 say(start==64?L"ON R40-42":L"OFF R58-5A");
 int any=0;
 for(int k=0;k<3;k++){
   int x=r[start+k];
   if(x<0){say(L" unknown (read error)");nl();return;}
   any|=x;
 }
 if(!any){say(L" all zero: order unknown");nl();return;}
 for(int k=0;k<3;k++){
   int x=r[start+k];say(L" #");dec(k);
   if(!(x&128)){say(L" skip");continue;}
   say(L" ");rails(x);say(L" idle=");int n=x&7;
   dec(start==64?(n==7?24:2*n):n);say(L"ms");
 }
 nl();
}
static void decode(int i){
 int *r=snap[i];
 say(L"PMIC ");hex(72+2*i);say(L" JEDEC fields (post-POST, not measured timings)\r\n");
 for(int j=0;j<3;j++){
   int v=r[j?35+2*j:33],q=r[j?36+2*j:34],t=r[j?45:44];
   say(j==0?L"A":j==1?L"B":L"C");
   if(v<0||q<0||t<0){say(L" fields unavailable\r\n");continue;}
   int start=(t>>(j==2?1:5))&7;
   say(L" start=");dec(start?start*2:1);say(L"ms stop=");
   if(j==2)dec(1<<(q&3));else if(q&3)dec(1<<((q&3)-1));else say(L"0.5");
   say(L"ms PG=");say(v&1?L"-7.5%":L"-5%");
   say((q>>6)==0?L"/+5%":(q>>6)==1?L"/+7.5%":(q>>6)==2?L"/+10%":L"/reserved");
   nl();
 }
 if(r[47]>=0){say(L"Rail enable fields=");rails(r[47]);nl();}
 if(r[50]>=0){
   say(r[50]&128?L"VR enabled":L"VR disabled");say(r[50]&32?L" PG bidirectional":L" PG output");
   say(!(r[50]&16)?L" auto":r[50]&8?L" float":L" low");nl();
 }
 say(L"Error log R04-07: ");for(int k=4;k<=7;k++){raw(r[k]);say(L" ");}nl();
 if(r[5]>=0&&r[6]>=0&&r[8]>=0&&r[11]>=0){
   say(L"B POR not-good/UVLO/OV, event not-good/current: ");
   dec((r[5]>>4)&1);dec((r[6]>>5)&1);dec((r[6]>>1)&1);
   say(L" ");dec((r[8]>>3)&1);dec((r[11]>>5)&1);nl();
 }
 seq(r,64);seq(r,88);
}
static void snapshot(BOOLEAN first){
 quiet=TRUE;
 for(int i=0;i<2;i++){
   say(i?L"PMIC 4A":L"PMIC 48");say(L" xx skipped -- read error\r\n");
   unsigned nz=0,ok=0;
   for(int r=0;r<112;r++){
     if(!(r%16)){say(L"R");hex(r);say(L" ");}
     int x=(r==55||r==56)?-2:reg(72+2*i,r);
     snap[i][r]=x;if(first)base[i][r]=x;
     if(r>=64&&x>=0){ok++;if(x)nz++;}
     if(x==-2)say(L"xx");else raw(x);
     say(r%16==15?L"\r\n":L" ");
   }
   quiet=FALSE;hex(72+2*i);say(L" R40-6F readable=");dec(ok);say(L"/48 nonzero=");dec(nz);nl();decode(i);quiet=TRUE;
 }
 for(int j=0;j<(first?1:3);j++){
   int *a=j?base[j-1]:snap[0],*b=j?snap[j-1]:snap[1];
   say(j==0?L"Diff 48 vs 4A":j==1?L"Change 48":L"Change 4A");
   UINTN n=0;
   for(int r=0;r<112;r++)if(a[r]!=b[r]){
     n++;say(L" R");hex(r);say(L"=");raw(a[r]);say(L">");raw(b[r]);
   }
   say(L" count=");dec(n);nl();
 }
 quiet=FALSE;
}
static BOOLEAN checkpoint(EFI_SYSTEM_TABLE *st,EFI_HANDLE image){
 recording=FALSE;
 if(used>=sizeof(logbuf)||!save(st->BootServices,image)){
   say(L"Log save failed. Check USB and PMIC.LOG.\r\n");return FALSE;
 }
 say(L"Saved ");say(name);nl();recording=TRUE;return TRUE;
}
EFI_STATUS EFIAPI efi_main(EFI_HANDLE image,EFI_SYSTEM_TABLE *st){
 EFI_BOOT_SERVICES *bs=st->BootServices;EFI_GUID g=EFI_SMBUS_HC_PROTOCOL_GUID;
 out=st->ConOut;out->ClearScreen(out);recording=TRUE;quiet=FALSE;used=faults=0;
 for(int i=0;i<2;i++)hits[i]=valid[i]=changes[i]=0;
 say(L"v20 SY5888 | SMBus READ ONLY | R39/R3A/R08/R0A/R0B/R32/R2F/R04/R05/R06/R07\r\n");
 if(bs->LocateProtocol(&g,NULL,(VOID**)&mSmbusHc)||!mSmbusHc){say(L"No SMBus.\r\n");goto done;}
 poll(st,0);
 BOOLEAN match=TRUE;
 for(int a=72;a<=74;a+=2){
   int l=reg(a,60),h=reg(a,61),rev=reg(a,59);
   hex(a);say(L" ID ");raw(l);raw(h);say(L" rev ");raw(rev);nl();
   if(l!=143||h!=97||rev!=2)match=FALSE;
 }
 if(!match){say(L"Unexpected ID. No extended reads.\r\n");checkpoint(st,image);goto done;}
 snapshot(TRUE);poll(st,1);summary();
 if(!checkpoint(st,image))goto done;
 recording=FALSE;
 say(L"60s monitor: classify THIS boot (estimated pause)\r\n");
 say(L"B button ~5s | S shorter | L longer | F mains off | W restart | U unknown\r\nENTER exits with snapshot only.\r\n");
 CHAR16 k=key(st);
 if(k!='S'&&k!='L'&&k!='B'&&k!='F'&&k!='W'&&k!='U')return EFI_SUCCESS;
 recording=TRUE;
 say(L"Boot: ");say(k=='B'?L"button ~5s":k=='S'?L"button short":k=='L'?L"button long":k=='F'?L"mains off":k=='W'?L"restart":L"unknown");
 say(L" | cumulative logs | ENTER stops early\r\n");
 poll(st,2);if(!checkpoint(st,image))goto done;
 for(int j=1;j<=60;j++){
   if(bs->Stall(1000000)){say(L"Timer error\r\n");break;}
   poll(st,j+2);
   EFI_INPUT_KEY input;
   if(!st->ConIn->ReadKeyStroke(st->ConIn,&input)&&input.UnicodeChar==13){say(L"Early stop\r\n");break;}
   if(j==20||j==40){summary();if(!checkpoint(st,image))goto done;}
 }
 say(L"Final snapshot\r\n");snapshot(FALSE);summary();checkpoint(st,image);
done:
 recording=FALSE;say(L"ENTER: exit to firmware.\r\n");key(st);return EFI_SUCCESS;
}

