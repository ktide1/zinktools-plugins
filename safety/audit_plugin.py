# Check a ZinkTools Windows plug-in yourself.
#
#   pip install pefile
#   python audit_plugin.py firestudio.zip            (the ZIP from zinktools.com/dl/)
#   python audit_plugin.py ZT_FireStudio.aex         (or an installed .aex)
#
# Prints the SHA-256 (compare with SHA256SUMS.txt), every DLL the plug-in loads,
# and flags any function that could reach the internet, start another program,
# change the registry, watch the keyboard or encrypt files. It also lists any
# web address written inside the file.
import sys, re, zipfile, hashlib, pefile

RISK = {
    'internet':          r'^(WSA|socket|connect|send|recv|getaddrinfo|gethostbyname|Internet|Http|WinHttp|URLDownload)',
    'starts programs':   r'^(CreateProcess|ShellExecute|WinExec|CreateRemoteThread|VirtualAllocEx|WriteProcessMemory|OpenProcess)',
    'changes registry':  r'^Reg(Set|Create|Delete)',
    'watches keyboard':  r'^(SetWindowsHookEx|GetAsyncKeyState|RegisterRawInputDevices)',
    'encrypts':          r'^(Crypt|BCrypt)',
}
NET_DLLS = {'ws2_32.dll', 'wininet.dll', 'winhttp.dll', 'urlmon.dll', 'wsock32.dll'}


def plugins(path):
    if path.lower().endswith('.zip'):
        z = zipfile.ZipFile(path)
        for n in z.namelist():
            if n.lower().endswith('.aex'):
                yield n, z.read(n)
    else:
        yield path, open(path, 'rb').read()


for arg in sys.argv[1:]:
    if arg.lower().endswith('.zip'):
        print('%s  SHA-256 %s' % (arg, hashlib.sha256(open(arg, 'rb').read()).hexdigest()))
    for name, data in plugins(arg):
        pe = pefile.PE(data=data)
        dlls = {e.dll.decode().lower(): [i.name.decode() for i in e.imports if i.name]
                for e in getattr(pe, 'DIRECTORY_ENTRY_IMPORT', [])}
        funcs = [f for fs in dlls.values() for f in fs]
        urls = set(m.decode('latin1') for m in re.findall(rb'https?://[\x21-\x7e]{4,120}', data))
        urls |= set(m.decode('utf-16le', 'ignore') for m in
                    re.findall(rb'h\x00t\x00t\x00p\x00s?\x00:\x00/\x00/\x00(?:[\x21-\x7e]\x00){4,120}', data))
        print('\n' + name)
        print('  SHA-256  ', hashlib.sha256(data).hexdigest())
        print('  DLLs     ', ', '.join(sorted(dlls)))
        print('  internet DLLs', sorted(set(dlls) & NET_DLLS) or 'none')
        for label, pat in RISK.items():
            hits = sorted(f for f in funcs if re.match(pat, f))
            print('  %-17s %s' % (label, ', '.join(hits) if hits else 'none'))
        print('  web addresses', sorted(urls) or 'none')
