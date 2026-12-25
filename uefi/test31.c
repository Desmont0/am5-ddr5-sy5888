#include "ResetV31.c"
static EFI_STATUS EFIAPI output(EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *p,CHAR16 *s){return 0;}
static EFI_STATUS EFIAPI tm(EFI_TIME *t,EFI_TIME_CAPABILITIES *c){return EFI_UNSUPPORTED;}
static CHAR16 choice;static EFI_STATUS EFIAPI inkey(EFI_SIMPLE_TEXT_INPUT_PROTOCOL *p,EFI_INPUT_KEY *k){k->ScanCode=0;k->UnicodeChar=choice;return 0;}
static UINT8 disk[16384]="P31 WAIT D!\r\n";static UINTN pos,end=13;
static EFI_STATUS EFIAPI seek(EFI_FILE_PROTOCOL *p,UINT64 n){pos=n==~(UINT64)0?end:n;return 0;}
static EFI_STATUS EFIAPI tell(EFI_FILE_PROTOCOL *p,UINT64 *n){*n=pos;return 0;}
static EFI_STATUS EFIAPI rd(EFI_FILE_PROTOCOL *p,UINTN *n,VOID *d){for(int j=0;j<*n;j++)((UINT8*)d)[j]=disk[pos++];return 0;}
static EFI_STATUS EFIAPI wr(EFI_FILE_PROTOCOL *p,UINTN *n,VOID *d){for(int j=0;j<*n;j++)disk[pos++]=((UINT8*)d)[j];end=pos;return 0;}
static EFI_STATUS EFIAPI fl(EFI_FILE_PROTOCOL *p){return 0;}
static EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL o;
static EFI_SIMPLE_TEXT_INPUT_PROTOCOL in;
static EFI_BOOT_SERVICES bs;static EFI_RUNTIME_SERVICES rt;static EFI_SYSTEM_TABLE st;
static EFI_FILE_PROTOCOL f;


static int maps,exits,resets,err,bad,pressed;
static EFI_RESET_TYPE actual;
static EFI_STATUS EFIAPI getmap(UINTN*n,EFI_MEMORY_DESCRIPTOR *m,UINTN*k,UINTN*d,UINT32*v){
 if(*n!=sizeof mapbuf)bad++;
 *n=240;*k=++maps;return err==1?EFI_BUFFER_TOO_SMALL:EFI_SUCCESS;
}
static EFI_STATUS EFIAPI leave(EFI_HANDLE h,UINTN k){
 if(k!=++exits)bad++;
 if(err==2|| (err==3&&exits==1))return EFI_INVALID_PARAMETER;
 return err==4?EFI_DEVICE_ERROR:EFI_SUCCESS;
}
static VOID EFIAPI resetMock(EFI_RESET_TYPE ty,EFI_STATUS s,UINTN len,VOID *d){actual=ty;resets++;}
static EFI_STATUS EFIAPI ce(UINT32 type,EFI_TPL tpl,EFI_EVENT_NOTIFY f,VOID*d,EFI_EVENT*e){*e=(VOID*)1;return 0;}
static EFI_STATUS EFIAPI se(EFI_EVENT e,EFI_TIMER_DELAY t,UINT64 n){if(t!=TimerRelative||n!=300000000)bad++;return 0;}
static EFI_STATUS EFIAPI cl(EFI_EVENT e){return 0;}
static EFI_STATUS EFIAPI wait(UINTN n,EFI_EVENT *events,UINTN *index){*index=choice&&!pressed++;return 0;}
int test(void){
 o.OutputString=output;out=&o;in.ReadKeyStroke=inkey;in.WaitForKey=&o;bs.WaitForEvent=wait;rt.GetTime=tm;
 bs.CreateEvent=ce;bs.SetTimer=se;bs.CloseEvent=cl;bs.GetMemoryMap=getmap;bs.ExitBootServices=leave;
 st.BootServices=&bs;st.RuntimeServices=&rt;st.ConIn=&in;
 f.Write=wr;f.Flush=fl;f.Read=rd;f.SetPosition=seek;f.GetPosition=tell;
 for(int i=0;i<8;i++){
   CHAR16 mode="ABDCBACD"[i];if(sequence[i]!=mode)return 2;
   int post=mode=='B'||mode=='D';
   for(err=0;err<5;err++){
    maps=exits=resets=0;
    int r=runReset(&st,&bs,resetMock,mode);
    int expected=!post||err==0||err==3;
    if(resets!=expected||r!=expected+1)return 4+i;
    if(expected&&actual!=(mode=='A'||mode=='B'?EfiResetWarm:EfiResetCold))return 13;
    if(!post&&(maps||exits))return 14;
    if(post&&maps!=(err==2?4:err==3?2:1))return 15;
   }
   trial=i+2;disk[9]=mode;end=13;pressed=0;choice=13;cancelled=FALSE;
   if(!resume(&f,&st)||!cancelled||end!=13)return 16;
   cancelled=FALSE;pressed=0;choice=i%4?48+i%4:0;
   if(!resume(&f,&st)||end<=13||!same(disk+end-13,"P31 CLOSED!\r\n",13))return 17;
   if(!choice&&!same(disk+end-31,"AUTO UNCONFIRMED\r\n",18))return 18;
   if(choice=='2'&&!same(disk+end-29,"POWER RECOVERY\r\n",16))return 19;
   UINTN old=end;if(!resume(&f,&st)||end!=old)return 20;
 }
 trial=2;end=13;disk[9]='D';if(resume(&f,&st))return 21;
 return bad?30:0;
}
