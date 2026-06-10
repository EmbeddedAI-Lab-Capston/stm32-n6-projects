set pagination off
set confirm off
target extended-remote 127.0.0.1:61234
file ./AppliNonSecure/Debug/KWS_N6_FINAL_AppliNonSecure.elf
load ./FSBL/Debug/KWS_N6_FINAL_FSBL.elf
load ./AppliSecure/Debug/KWS_N6_FINAL_AppliSecure.elf
load ./AppliNonSecure/Debug/KWS_N6_FINAL_AppliNonSecure.elf
continue
