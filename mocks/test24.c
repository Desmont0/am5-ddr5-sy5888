#include "../uefi/MtpV24.c"
static int mode,bad,stage[2],opened[2],closes[2],reads[2];
static EFI_STATUS EFIAPI mock(const EFI_SMBUS_HC_PROTOCOL *p, EFI_SMBUS_DEVICE_ADDRESS a,EFI_SMBUS_DEVICE_COMMAND c, EFI_SMBUS_OPERATION op,BOOLEAN pec,UINTN *len, VOID *data){
 int i=a.SmbusDeviceAddress==74;UINT8 *v=data;
 if(a.SmbusDeviceAddress!=72+2*i||*len!=1||pec||c>=112)bad++;
 if(op==EfiSmbusReadByte){
  *v=0;
  if(c>=64){
   if(mode==5&&i==1)*v=3;
   if(opened[i]){
    reads[i]++;
    if(mode==3&&reads[i]==14)return EFI_DEVICE_ERROR;
    if(mode!=1&&!(mode==2&&!i))*v=c+i+(mode==6&&reads[i]>48);
   }
  }else switch(c){
   case 8:*v=i?8:0;break;case 10:*v=i?2:0;break;
   case 60:*v=143;break; case 61:*v=97;break;case 59:*v=2;break;
   case 32:*v=207;break;case 37:*v=mode==7?180:120;break;case 38:*v=99;break;
   case 47:*v=94;break;case 21:*v=44;break;case 57:*v=i?90:0;break;case 50:*v=128;break;
  }
  return 0;
 }
 if(op!=EfiSmbusWriteByte||opened[1-i])bad++;
 if(c==57&&!*v){
  closes[i]++;
  if(mode==4||(mode==8&&closes[i]==1))return EFI_DEVICE_ERROR;
  opened[i]=0;return 0;
 }
 int j=stage[i]++;
 if(j>=3||c!=55+j||*v!=(j==0?0x73:j==1?0x94:0x40))bad++;
 if(j==2)opened[i]=1;
 return mode==9&&j==2?EFI_DEVICE_ERROR:0;
}
static EFI_STATUS EFIAPI output(EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *p,CHAR16 *s){if(opened[0]&&mode!=4&&mode!=8)bad++;return 0;}
static EFI_STATUS EFIAPI wr(EFI_FILE_PROTOCOL *p,UINTN *n,VOID *d){if(opened[0]||opened[1])bad++;return mode==10?EFI_DEVICE_ERROR:0;}
static EFI_STATUS EFIAPI fl(EFI_FILE_PROTOCOL *p){return 0;}
static EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL o;static EFI_SMBUS_HC_PROTOCOL bus;static EFI_FILE_PROTOCOL f;
int test(void){
 o.OutputString=output;out=&o;file=&f;f.Write=wr;f.Flush=fl;bus.Execute=mock;mSmbusHc=&bus;recording=TRUE;
 for(mode=0;mode<=10;mode++){
  faults=used=unsafe=0;
  for(int i=0;i<2;i++)valid[i]=stage[i]=opened[i]=closes[i]=reads[i]=first[i].count=second[i].count=0;
  int ok=run();
  if(bad||ok!=(mode<=2||mode==6||mode==8))return 10+mode;
  if(unsafe!=(mode==4))return 30+mode;
  if(mode!=4&&(opened[0]||opened[1]))return 50+mode;
  if(!ok&&stage[1])return 70+mode;
  if((mode==5||mode==7||mode==10)&&stage[0])return 90+mode;
  if(ok&&(stage[0]!=3||stage[1]!=3||reads[0]!=96||reads[1]!=96))return 110+mode;
  if(ok&&(valid[0]!=(mode==0||mode==8)||valid[1]!=(mode==0||mode==2||mode==8)))return 130+mode;
  if((mode==3||mode==9)&&closes[0]!=1)return 150+mode;
 }
 return 0;
}
