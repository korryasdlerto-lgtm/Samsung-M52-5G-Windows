# Read the crash reason of the modem, ADSP and WPSS

No second PC with Windows is needed: `kd.exe` (ARM64, from Microsoft's WinDbg package) runs on the phone over SSH. Kernel debugging must be enabled in the BCD.

```
printf '%s\n' '!dd 80901000 LC000' 'q' | ssh <phone> 'cd /d C:\m52tcm\kd && kd.exe -kl -y C:\m52tcm\kd' > smem.txt
python3 parse_smem.py smem.txt
```

- Items: 421 modem, 423 ADSP, 626 WPSS. `SFR Init: wdog or kernel error suspected.` is the initial text: no crash reason was recorded.
- Pass the commands on stdin. With `-c`, an error in one command leaves `kd` waiting at its prompt.
- Run `.reload` before using a module name such as `qcremotefs7280+2f5e0`.
