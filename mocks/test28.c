#define TEST_V28
#include "../uefi/ResetV28.c"
static UINT8 facp[]={70,65,67,80,20,1,0,0,6,66,65,76,65,83,75,65,65,32,77,32,73,32,0,0,9,32,7,1,65,77,73,32,19,0,1,0,0,128,204,115,0,112,203,113,0,1,9,0,178,0,0,0,160,161,0,0,0,8,0,0,0,0,0,0,4,8,0,0,0,0,0,0,180,0,0,0,8,8,0,0,32,8,0,0,0,0,0,0,4,2,1,4,8,0,0,0,101,0,233,3,0,4,16,0,1,3,13,0,50,1,0,0,165,197,3,0,1,8,0,0,178,0,0,0,0,0,0,0,190,0,0,5,0,0,0,0,0,0,0,0,0,112,203,113,0,0,0,0,1,32,0,2,0,8,0,0,0,0,0,0,1,0,0,2,0,0,0,0,0,0,0,0,1,16,0,2,4,8,0,0,0,0,0,0,1,0,0,2,0,0,0,0,0,0,0,0,1,8,0,1,180,0,0,0,0,0,0,0,1,32,0,3,8,8,0,0,0,0,0,0,1,64,0,1,32,8,0,0,0,0,0,0,1,0,0,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0};
static int count,codes[4];
static void output8(UINT16 port,UINT8 data){codes[count++]=(port<<8)|data;}
static VOID EFIAPI reset(EFI_RESET_TYPE ty,EFI_STATUS s,UINTN len,VOID *d){codes[count++]=ty;}
static EFI_STATUS EFIAPI output(EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *p,CHAR16 *s){return 0;}
static EFI_STATUS EFIAPI tm(EFI_TIME *t,EFI_TIME_CAPABILITIES *c){return EFI_UNSUPPORTED;}
static CHAR16 choice;static EFI_STATUS EFIAPI inkey(EFI_SIMPLE_TEXT_INPUT_PROTOCOL *p,EFI_INPUT_KEY *k){k->UnicodeChar=choice;return 0;}
static EFI_STATUS EFIAPI wait(UINTN n,EFI_EVENT *events,UINTN *index){*index=0;return 0;}
static UINT8 disk[1000]="P28 WAIT D!\r\n";static UINTN pos,end=13;
static EFI_STATUS EFIAPI seek(EFI_FILE_PROTOCOL *p,UINT64 n){pos=n==~(UINT64)0?end:n;return 0;}
static EFI_STATUS EFIAPI tell(EFI_FILE_PROTOCOL *p,UINT64 *n){*n=pos;return 0;}
static EFI_STATUS EFIAPI rd(EFI_FILE_PROTOCOL *p,UINTN *n,VOID *d){for(int j=0;j<*n;j++)((UINT8*)d)[j]=disk[pos++];return 0;}
static EFI_STATUS EFIAPI wr(EFI_FILE_PROTOCOL *p,UINTN *n,VOID *d){for(int j=0;j<*n;j++)disk[pos++]=((UINT8*)d)[j];end=pos;return 0;}
static EFI_STATUS EFIAPI fl(EFI_FILE_PROTOCOL *p){return 0;}
static EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL o;
static EFI_SIMPLE_TEXT_INPUT_PROTOCOL in;
static EFI_BOOT_SERVICES bs;static EFI_RUNTIME_SERVICES rt;static EFI_SYSTEM_TABLE st;
static EFI_FILE_PROTOCOL f;
static UINT8 rsdp[36]="RSD PTR ",xsdt[44]="XSDT";
static EFI_CONFIGURATION_TABLE tab={EFI_ACPI_TABLE_GUID,rsdp};
static void fix(UINT8 *t,int n,int k){for(int j=0;j<n;j++)if(j!=k)t[k]-=t[j];}
int test(void){
 o.OutputString=output;out=&o;in.ReadKeyStroke=inkey;in.WaitForKey=&o;bs.WaitForEvent=wait;rt.GetTime=tm;rt.ResetSystem=reset;
 st.BootServices=&bs;st.RuntimeServices=&rt;st.ConIn=&in;
 st.ConfigurationTable=&tab;st.NumberOfTableEntries=1;
 rsdp[15]=2;rsdp[20]=36;xsdt[4]=44;
 for(int i=0;i<8;i++){rsdp[24+i]=(UINTN)xsdt>>(8*i);xsdt[36+i]=(UINTN)facp>>(8*i);}
 fix(rsdp,20,8);fix(rsdp,36,32);fix(xsdt,44,9);
 if(!acpi(&st))return 1;
 facp[128]--;if(acpi(&st))return 2;
 facp[9]++;if(acpi(&st))return 3;

 f.Write=wr;f.Flush=fl;f.Read=rd;f.SetPosition=seek;f.GetPosition=tell;
 for(int i=0;i<6;i++){
  int mode="DDEEDE"[i];
  if(sequence[i]!=mode)return 4;
  count=0;trigger(mode,0,1);trigger(mode,1,0);trigger('C',1,1);if(count)return 5;
  trigger(mode,1,1);
  if(count!=(mode=='D'?1:2)||codes[count-1]!=0xcf906||(mode=='E'&&codes[0]!=0xcf902))return 6+i;
  disk[9]=mode;end=13;trial=i+2;choice=13;
  if(!resume(&f,&st)||trial!=0||end!=13)return 15;
  trial=i+2;choice="YN312U"[i];
  if(!resume(&f,&st)||end<=13||!same(disk+end-13,"P28 CLOSED!\r\n",13))return 16;
  if((i==0||i==3)&&!same(disk+end-21,"DIRECT\r\n",8))return 17;
  if((i==1||i==4)&&!same(disk+end-29,"POWER RECOVERY\r\n",16))return 18;
  UINTN old=end;if(!resume(&f,&st)||end!=old)return 19;
 }
 trial=2;end=13;disk[9]='E';if(resume(&f,&st))return 20;
 disk[9]='D';returned=TRUE;if(!resume(&f,&st)||end==13)return 21;
 return 0;
}
