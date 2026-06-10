set pagination off
set confirm off
target extended-remote localhost:61234
monitor reset hardware
file ./AppliNonSecure/Debug/KWS_N6_FINAL_AppliNonSecure.elf
load ./FSBL/Debug/KWS_N6_FINAL_FSBL.elf
load ./AppliSecure/Debug/KWS_N6_FINAL_AppliSecure.elf
load ./AppliNonSecure/Debug/KWS_N6_FINAL_AppliNonSecure.elf
# Halt without reset, then set PC to FSBL Reset_Handler (Reset_Handler sets SP from vector table itself)
monitor halt
set $pc = 0x34181571
info registers pc sp
continue
