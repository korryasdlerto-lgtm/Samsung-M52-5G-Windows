# M52 Windows port: map every module of the reference device (KodiakPkg/Device/qcom-qrd7325/Binaries/**.inf) to the module with
# the same FILE_GUID in the dumped M52 xbl volume; print the files to use and whether they are byte-identical.
import glob, hashlib, os, re, sys
REF = sys.argv[1]; DUMP = sys.argv[2]
m52 = {}; byname = {}
for d in glob.glob(os.path.join(DUMP, '**', 'file-*'), recursive=True):
    if os.path.isdir(d):
        m52[os.path.basename(d)[5:].upper()] = d
        for ui in glob.glob(os.path.join(d, '*.ui')):
            byname[open(ui, 'rb').read().decode('utf-16-le', 'ignore').strip('\0')] = d
md5 = lambda p: hashlib.md5(open(p, 'rb').read()).hexdigest()
for inf in sorted(glob.glob(os.path.join(REF, 'Binaries', '**', '*.inf'), recursive=True)):
    t = open(inf, errors='ignore').read()
    bn = re.search(r'BASE_NAME\s*=\s*(\S+)', t).group(1); guid = re.search(r'FILE_GUID\s*=\s*(\S+)', t).group(1).upper()
    bins = re.findall(r'^\s*(\w+)\|([^|\s]+)', t, re.M)
    d = m52.get(guid); how = 'guid'
    if not d and bn in byname:
        d = byname[bn]; how = 'name'
    if not d:
        print('MISSING', bn, guid); continue
    for kind, fn in bins:
        ref = os.path.join(os.path.dirname(inf), fn)
        pat = {'PE32': '*.pe', 'TE': '*.te', 'DXE_DEPEX': '*.depex', 'PEI_DEPEX': '*.depex', 'RAW': '*.raw', 'BIN': '*.raw'}.get(kind, '*.raw')
        src = sorted(glob.glob(os.path.join(d, pat)))
        if not src:
            print('NOFILE ', bn, kind, fn); continue
        same = os.path.exists(ref) and md5(ref) == md5(src[0])
        print('%-7s %-4s %-28s %-9s %-34s %s' % ('SAME' if same else 'DIFF', how, bn, kind, fn, os.path.relpath(src[0], DUMP)))
