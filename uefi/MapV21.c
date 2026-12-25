// Adapted from Peter Hu's PmicTest, MIT (see LICENSE.txt), 67fc57a.
// Read-only PMIC; SPD hub MR11 temporary page selection only. No unlock, acknowledgement, reset or PMIC writes.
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
static CHAR16 name[]=L"P21_000.TXT";
static CHAR8 prior[10]; static void compareFirst(void);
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
   if(!EFI_ERROR(e)){
     if(!prior[0]){
       CHAR8 h[10];UINTN n=10;
       if(f->Read(f,&n,h)){f->Close(f);break;}
       if(n==10&&h[0]=='V'&&h[1]=='2'&&h[2]=='1'&&(h[3]=='A'||h[3]=='B')&&h[8]==13&&h[9]==10)
         for(int k=0;k<10;k++)prior[k]=h[k];
     }
     f->Close(f);continue;
   }
   if(e!=EFI_NOT_FOUND)break;
   if(EFI_ERROR(root->Open(root,&f,name,EFI_FILE_MODE_READ|EFI_FILE_MODE_WRITE|EFI_FILE_MODE_CREATE,0)))break;
   compareFirst(); UINTN n=used;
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
static void compareFirst(void){
 if(logbuf[3]=='-')return;
 recording=TRUE;
 if(!prior[0])say(L"First valid v21 map (baseline)\r\n");
 else{
   say(prior[3]==logbuf[3]?L"Same positions as first v21 map":L"SWAPPED vs first v21 map");
   say(L". Entry R39 per serial, first -> now:\r\n");
   for(int j=0;j<2;j++){
     say(j?L"00000002 ":L"00000001 ");
     for(int k=0;k<2;k++){
       CHAR8 *p=k?logbuf:prior;int n=4+2*((p[3]=='B')^j);
       CHAR16 buf[]={p[n],p[n+1],0};say(buf);say(k?L"\r\n":L" -> ");
     }
   }
 }
 recording=FALSE;
}
static BOOLEAN page(UINT8 a,int p){
 if((a!=80&&a!=82)||p<0||p>7)return FALSE;
 EFI_SMBUS_DEVICE_ADDRESS dev={0};dev.SmbusDeviceAddress=a;
 UINTN n=1;UINT8 data=p;
 return !mSmbusHc->Execute(mSmbusHc,dev,11,EfiSmbusWriteByte,FALSE,&n,&data)&&n==1&&reg(a,11)==p;
}
static UINT8 dataSPD[1024];
static int readModule(UINT8 a){
 say(L"SPD ");hex(a);say(L" ");
 if(reg(a,0)!=0x51||reg(a,1)!=0x18){say(L"Unknown hub\r\n");return 0;}
 int orig=reg(a,11);if(orig<0||orig>7){say(L"MR11 unsupported\r\n");return 0;}
 BOOLEAN good=FALSE;
 for(int pass=0;pass<2;pass++)for(int p=0;p<8;p++){
   if(!page(a,p))goto restore;
   for(int j=0;j<128;j++){
     int idx=128*p+j,x=reg(a,128+j);
     if(x<0||(pass&&dataSPD[idx]!=x)||(idx==2&&x!=0x12))goto restore;
     dataSPD[idx]=(UINT8)x;
   }
   if(reg(a,11)!=p)goto restore;
 }
 good=TRUE;
restore:
 if(!page(a,orig)&&!page(a,orig)){say(L"MR11 RESTORE FAILED. Power off.\r\n");return 0;}
 say(L"MR11 restored. ");
 if(!good){say(L"Read or repeat failed\r\n");return 0;}
 UINT32 crc=0xffffffff,sn=0;UINT16 c=0;
 for(int i=0;i<1024;i++){
   crc^=dataSPD[i];for(int j=0;j<8;j++)crc=(crc>>1)^((crc&1)?0xedb88320u:0);
   if(i<510){c^=(UINT16)dataSPD[i]<<8;for(int j=0;j<8;j++)c=(UINT16)((c<<1)^((c&0x8000)?0x1021:0));}
 }
 crc=~crc;
 say(L"SN=");for(int i=517;i<=520;i++){hex(dataSPD[i]);sn=(sn<<8)|dataSPD[i];}
 say(L" CRC32=");for(int i=3;i>=0;i--)hex((UINT8)(crc>>(8*i)));
 say(L" SPD CRC16=");hex(c>>8);hex((UINT8)c);
 if(c!=(dataSPD[510]+256*dataSPD[511])){say(L" FAILED\r\n");return 0;}
 say(L" OK\r\nJEDEC ID=");hex(dataSPD[512]);hex(dataSPD[513]);say(L" Part=");
 for(int i=521;i<551&&dataSPD[i];i++){CHAR16 ch[]={dataSPD[i]>=32&&dataSPD[i]<127?dataSPD[i]:'?',0};say(ch);}nl();
 if(sn==0x00000001&&crc==0xd43904e6)return 'A';
 if(sn==0x00000002&&crc==0xc0681bc1)return 'B';
 say(L"No exact reference match\r\n");return 0;
}
EFI_STATUS EFIAPI efi_main(EFI_HANDLE image,EFI_SYSTEM_TABLE *st){
 EFI_BOOT_SERVICES *bs=st->BootServices;EFI_GUID g=EFI_SMBUS_HC_PROTOCOL_GUID;
 out=st->ConOut;out->ClearScreen(out);recording=TRUE;quiet=FALSE;used=faults=0;prior[0]=0;
 for(int i=0;i<2;i++)hits[i]=valid[i]=changes[i]=0;
 say(L"V21-----\r\nv21 | PMIC read only | R39/R3A/R08/R0A/R0B/R32/R2F/R04/R05/R06/R07\r\n");
 if(bs->LocateProtocol(&g,NULL,(VOID**)&mSmbusHc)||!mSmbusHc){say(L"No SMBus.\r\n");goto done;}
 poll(st,0);
 for(int i=0;i<2;i++){
   int a=72+2*i;
   if(!valid[i]||reg(a,60)!=143||reg(a,61)!=97||reg(a,59)!=2){say(L"PMIC check failed\r\n");goto finish;}
   int x=last[i];logbuf[4+i*2]="0123456789ABCDEF"[x>>4];logbuf[5+i*2]="0123456789ABCDEF"[x&15];
 }
 snapshot(TRUE);
 if(!checkpoint(st,image))goto done;
 say(L"M: map modules (temporary SPD MR11 page select + restore) | ENTER: exit\r\n");
 if(key(st)!='M')return EFI_SUCCESS;
 recording=TRUE;
 int a=readModule(80);if(!a)goto finish;
 int b=readModule(82);if(!b||a==b){say(L"Pair not verified\r\n");goto finish;}
 logbuf[3]=(CHAR8)a;
 poll(st,1);
 say(L"30s observation. Address pairing inferred from slot IDs.\r\n");
 for(int i=1;i<=30;i++){if(bs->Stall(1000000)){say(L"Timer error\r\n");break;}poll(st,i+1);}
 snapshot(FALSE);summary();
 say(a=='A'?L"50/48 SN 00000001 | 52/4A SN 00000002\r\n":L"50/48 SN 00000002 | 52/4A SN 00000001\r\n");
finish:
 checkpoint(st,image);
done:
 recording=FALSE;say(L"ENTER: exit to firmware.\r\n");key(st);return EFI_SUCCESS;
}
