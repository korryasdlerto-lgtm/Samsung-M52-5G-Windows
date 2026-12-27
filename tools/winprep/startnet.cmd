@echo off
wpeinit
rem M52XQ: find the M52 install script on any drive and run it (Windows PE in QEMU, no keyboard needed)
for %%d in (C D E F G H I J K L M N O P Q R T U V Y Z) do if exist %%d:\m52\install.cmd call %%d:\m52\install.cmd %%d:
cmd
