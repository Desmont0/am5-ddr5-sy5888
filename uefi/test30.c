#include "ResetV30.c"
static EFI_STATUS EFIAPI output(EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *p,CHAR16 *s){return 0;}
static EFI_STATUS EFIAPI tm(EFI_TIME *t,EFI_TIME_CAPABILITIES *c){return EFI_UNSUPPORTED;}
static CHAR16 choice;static EFI_STATUS EFIAPI inkey(EFI_SIMPLE_TEXT_INPUT_PROTOCOL *p,EFI_INPUT_KEY *k){k->UnicodeChar=choice;return 0;}
static UINT8 disk[16384]="P30 WAIT D!\r\n";static UINTN pos,end=13;
static EFI_STATUS EFIAPI seek(EFI_FILE_PROTOCOL *p,UINT64 n){pos=n==~(UINT64)0?end:n;return 0;}
static EFI_STATUS EFIAPI tell(EFI_FILE_PROTOCOL *p,UINT64 *n){*n=pos;return 0;}
static EFI_STATUS EFIAPI rd(EFI_FILE_PROTOCOL *p,UINTN *n,VOID *d){for(int j=0;j<*n;j++)((UINT8*)d)[j]=disk[pos++];return 0;}
static EFI_STATUS EFIAPI wr(EFI_FILE_PROTOCOL *p,UINTN *n,VOID *d){for(int j=0;j<*n;j++)disk[pos++]=((UINT8*)d)[j];end=pos;return 0;}
static EFI_STATUS EFIAPI fl(EFI_FILE_PROTOCOL *p){return 0;}
static EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL o;
static EFI_SIMPLE_TEXT_INPUT_PROTOCOL in;
static EFI_BOOT_SERVICES bs;static EFI_RUNTIME_SERVICES rt;static EFI_SYSTEM_TABLE st;
static EFI_FILE_PROTOCOL f;

static int calls,locates,bad,err,created;
static UINT64 now,period,deadline;
static EFI_STATUS EFIAPI sm(const EFI_SMBUS_HC_PROTOCOL *p, EFI_SMBUS_DEVICE_ADDRESS a,EFI_SMBUS_DEVICE_COMMAND c, EFI_SMBUS_OPERATION op,BOOLEAN pec,UINTN *len, VOID *data){
 if(op!=EfiSmbusReadByte||*len!=1||a.SmbusDeviceAddress!=(calls%4<2?72:74)||c!=(calls%2?10:8))bad++;
 *(UINT8*)data=calls%4==2?8:calls%4==3?2:0;calls++;
 return err==1?EFI_DEVICE_ERROR:0;
}
static EFI_SMBUS_HC_PROTOCOL bus={.Execute=sm};
static EFI_STATUS EFIAPI locate(EFI_GUID*g,VOID*r,VOID**p){locates++;*p=&bus;return 0;}
static EFI_STATUS EFIAPI ce(UINT32 type,EFI_TPL tpl,EFI_EVENT_NOTIFY f,VOID*d,EFI_EVENT*e){*e=(VOID*)(UINTN)++created;return 0;}
static EFI_STATUS EFIAPI se(EFI_EVENT e,EFI_TIMER_DELAY t,UINT64 n){if(t==TimerPeriodic)period=n;else deadline=n;return err==2?EFI_DEVICE_ERROR:0;}
static EFI_STATUS EFIAPI cl(EFI_EVENT e){return 0;}
static EFI_STATUS EFIAPI wait(UINTN n,EFI_EVENT *events,UINTN *index){
 *index=0;if(n==1)return 0;
 if(err==3){*index=1;return 0;}
 if(n==3&&(now+=period)<deadline)*index=2;
 return 0;
}
int test(void){
 o.OutputString=output;out=&o;in.ReadKeyStroke=inkey;in.WaitForKey=&o;bs.WaitForEvent=wait;rt.GetTime=tm;
 bs.CreateEvent=ce;bs.SetTimer=se;bs.CloseEvent=cl;bs.LocateProtocol=locate;
 st.BootServices=&bs;st.RuntimeServices=&rt;st.ConIn=&in;
 f.Write=wr;f.Flush=fl;f.Read=rd;f.SetPosition=seek;f.GetPosition=tell;
 for(int i=0;i<8;i++){
  int mode="ACBDBDAC"[i];if(sequence[i]!=mode)return 2;
  now=period=calls=locates=created=used=0;
  recording=TRUE;if(!window(&st,mode))return 3;
  int exp=mode=='C'?120:mode=='D'?3000:0;
  if(deadline!=(mode=='A'?10000000:300000000)||locates!=!!exp||samples!=exp||calls!=4*exp||hits[1]!=exp||hits[0]||bad)return 4+i;
  disk[9]=mode;end=13;trial=i+2;choice=13;
  if(!resume(&f,&st)||trial!=0||end!=13)return 15;
  trial=i+2;choice="YN312U12"[i];
  if(!resume(&f,&st)||end<=13||!same(disk+end-13,"P30 CLOSED!\r\n",13))return 16;
  if((i==0||i==3)&&!same(disk+end-21,"DIRECT\r\n",8))return 17;
  if((i==1||i==4)&&!same(disk+end-29,"POWER RECOVERY\r\n",16))return 18;
  UINTN old=end;if(!resume(&f,&st)||end!=old)return 19;
 }
 trial=2;end=13;disk[9]='E';if(resume(&f,&st))return 20;
 disk[9]='A';returned=TRUE;if(!resume(&f,&st)||end==13)return 21;
 for(err=1;err<=3;err++){calls=created=0;if(window(&st,'D'))return 22+err;}
 return bad?30:0;
}
