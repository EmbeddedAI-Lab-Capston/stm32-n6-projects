set pagination off
set confirm off
set remotetimeout 30
target extended-remote localhost:61234
monitor reset
file AppliNonSecure/Debug/KWS_N6_FINAL_AppliNonSecure.elf
load FSBL/Debug/KWS_N6_FINAL_FSBL.elf
load AppliSecure/Debug/KWS_N6_FINAL_AppliSecure.elf
load AppliNonSecure/Debug/KWS_N6_FINAL_AppliNonSecure.elf
monitor reset
continue
