// The record TrustZone leaves in its listener buffer: command 0x102 (RPMB read), 1 sector, 0x200 bytes, data at 0x18.
// 2 = whole header, 1 = header without the first 8 bytes (Windows had written there already), 0 = something else.
#define M52_HEAD 0x220
static int M52Match(const unsigned int* d)
{
    if (d[2] != 0x200 || d[3] != 0x18 || d[4] || d[5]) return 0;
    return d[0] == 0x102 && d[1] == 1 ? 2 : 1;
}
