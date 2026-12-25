#include "../uefi/PmicRO.c"
static int count,bad,absent;
static EFI_STATUS EFIAPI mock(const EFI_SMBUS_HC_PROTOCOL *p, EFI_SMBUS_DEVICE_ADDRESS a,EFI_SMBUS_DEVICE_COMMAND c, EFI_SMBUS_OPERATION op,BOOLEAN pec,UINTN *len, VOID *data){
 if(op!=EfiSmbusReadByte || *len!=1 || (a.SmbusDeviceAddress!=0x48 && a.SmbusDeviceAddress!=0x4a) || c>63 || c==55 || c==56 || absent)bad++;
 count++; *(UINT8*)data=1;return EFI_SUCCESS;
}
static EFI_SMBUS_HC_PROTOCOL bus={.Execute=mock};
static EFI_STATUS EFIAPI locate(EFI_GUID*g,VOID*r,VOID**p){if(absent)return EFI_NOT_FOUND;*p=&bus;return 0;}
static EFI_STATUS EFIAPI msg(EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL*p,CHAR16*s){return 0;}
static EFI_STATUS EFIAPI clear(EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL*p){return 0;}
static EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL o={.OutputString=msg,.ClearScreen=clear};
static EFI_BOOT_SERVICES b={.LocateProtocol=locate};
static EFI_SYSTEM_TABLE st={.ConOut=&o,.BootServices=&b};
int test(void){efi_main(0,&st);absent=1;efi_main(0,&st);return bad||count!=124;}
