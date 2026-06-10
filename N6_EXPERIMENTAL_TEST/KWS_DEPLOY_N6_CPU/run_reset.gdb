set pagination off
set confirm off
target extended-remote 127.0.0.1:61234
file ./AppliNonSecure/Debug/KWS_N6_FINAL_AppliNonSecure.elf
monitor reset
continue