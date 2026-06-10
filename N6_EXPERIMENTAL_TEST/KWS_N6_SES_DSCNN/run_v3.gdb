set pagination off
set confirm off
target extended-remote localhost:61234
monitor reset hardware
file ./AppliNonSecure/Debug/KWS_N6_FINAL_AppliNonSecure.elf
load ./FSBL/Debug/KWS_N6_FINAL_FSBL.elf
load ./AppliSecure/Debug/KWS_N6_FINAL_AppliSecure.elf
load ./AppliNonSecure/Debug/KWS_N6_FINAL_AppliNonSecure.elf
# Skip monitor reset (it triggers bootrom). Set PC manually to FSBL Reset_Handler.
set $sp = *(unsigned int*)0x34181500
set $pc = 0x34181571
continue
