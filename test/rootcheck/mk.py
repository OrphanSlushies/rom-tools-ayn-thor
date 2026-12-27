import sys; R='/home/user/rom-tools-ayn-thor'; sys.path.insert(0,R+'/tools')
import mkapk
mkapk.PKG='com.romtools.rootcheck'
src=mkapk.axml
def ax(t):
    def f(n): return (n[0],[(a[0],a[1],a[2],'ROM Tools Root Check' if a[3]=='ROM Tools' else a[3]) for a in n[1]],[f(k) for k in n[2] if not(k[0]=='uses-permission')])
    return src(f(t))
mkapk.axml=ax
lk=mkapk.load_key; mkapk.load_key=lambda d: lk('/tmp/probe/keys')
mkapk.main('/tmp/probe/libromtools.so',R+'/build/icon','/tmp/probe/romtools-root-check.apk','1',1)
