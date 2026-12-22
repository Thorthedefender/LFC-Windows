"""Test-only Windows ZIP + separately signed manifest, verified staging and rollback pointer.
No Authenticode signature, installer, network access or executable launch.
"""
from argparse import ArgumentParser
from hashlib import sha256
import json,os,re,tempfile
from pathlib import Path
from zipfile import ZipFile,ZipInfo,ZIP_STORED
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey,Ed25519PublicKey

DOMAIN=b"LFC-Windows/test-package/v1\0"
VERSION=re.compile(r"0\.1\.0-dev\.[1-9][0-9]*")
COMMIT=re.compile(r"[a-f0-9]{40}")
MAX=20*1024*1024
ROOT=Path(__file__).resolve().parents[1]
def canonical(data):return json.dumps(data,sort_keys=True,separators=(",",":"),ensure_ascii=True).encode()
def check_context(version,commit):
    if not VERSION.fullmatch(version) or not COMMIT.fullmatch(commit):raise ValueError("Exact development pin required")
def names(version):
    base=(f"lfc-windows-{version}.exe","TEST-README.txt","NAYUKI-LICENSE.txt","LLVM-LICENSE.txt")
    return base+("CURL-LICENSE.txt",) if int(version.rsplit(".",1)[1])>=14 else base
def describe(name,raw):return {"name":name,"size":len(raw),"sha256":sha256(raw).hexdigest()}
def validate_exe(raw):
    if not 64<=len(raw)<=MAX or raw[:2]!=b"MZ":raise ValueError("Native PE required")
    p=int.from_bytes(raw[60:64],"little")
    if raw[p:p+6]!=b"PE\0\0\x64\x86":raise ValueError("Expected x64 PE")
def pack(exe,version,commit,license_file,out):
    check_context(version,commit);raw=exe.read_bytes();validate_exe(raw)
    if exe.name!=names(version)[0]:raise ValueError("Unexpected EXE filename")
    if out.exists():raise ValueError("New package directory required")
    text=(ROOT/"third_party/nayuki/qrcodegen.cpp").read_text().split("*/",1)[0]+"*/\n"
    license_bytes=license_file.read_bytes()
    if not 100<len(license_bytes)<100000 or b"LLVM" not in license_bytes:raise ValueError("Toolchain license required")
    readme=b"LFC-Windows development test only. Unsigned PE, no Authenticode/installer. Verify separately supplied signed manifest and trusted public key. Use only disposable synthetic fixture. No real records.\n"
    payload=(raw,readme,text.encode(),license_bytes)
    if int(version.rsplit(".",1)[1])>=14:
        payload+=( (ROOT/"src/bench/THIRD_PARTY_CURL.txt").read_bytes(), )
    files=dict(zip(names(version),payload,strict=True))
    manifest=canonical({"schema":1,"component":"LFC-Windows","profile":"test","version":version,"source_commit":commit,"artifacts":[describe(n,files[n]) for n in names(version)]})
    key=Ed25519PrivateKey.generate();sig=key.sign(DOMAIN+manifest);pub=key.public_key().public_bytes_raw()
    out.mkdir(parents=True,exist_ok=False)
    with ZipFile(out/"candidate.zip","x") as z:
        for name in names(version):
            info=ZipInfo(name,(1980,1,1,0,0,0));info.create_system=3;info.external_attr=0o100644<<16;info.compress_type=ZIP_STORED;z.writestr(info,files[name])
    (out/"manifest.json").write_bytes(manifest);(out/"manifest.ed25519").write_bytes(sig);(out/"test-public-key.bin").write_bytes(pub)
    print("Test public key SHA-256",sha256(pub).hexdigest(),"candidate zip SHA-256",sha256((out/"candidate.zip").read_bytes()).hexdigest())
    # Ephemeral private key never saved; explicit public key trust required.
    return pub
def verify(directory,key_file,version,commit):
    check_context(version,commit);raw=(directory/"manifest.json").read_bytes()
    if len(raw)>8192:raise ValueError("Oversized manifest")
    key=key_file.read_bytes();sig=(directory/"manifest.ed25519").read_bytes()
    if len(key)!=32 or len(sig)!=64:raise ValueError("Invalid public key/signature")
    Ed25519PublicKey.from_public_bytes(key).verify(sig,DOMAIN+raw)
    manifest=json.loads(raw)
    if canonical(manifest)!=raw or set(manifest)!={"schema","component","profile","version","source_commit","artifacts"} or (manifest["schema"],manifest["component"],manifest["profile"],manifest["version"],manifest["source_commit"])!=(1,"LFC-Windows","test",version,commit):raise ValueError("Wrong package pin")
    with ZipFile(directory/"candidate.zip") as z:
        if tuple(z.namelist())!=names(version):raise ValueError("Unexpected package members")
        files={}
        for info in z.infolist():
            if info.compress_type!=ZIP_STORED or not 0<info.file_size<=MAX:raise ValueError("Invalid member")
            files[info.filename]=z.read(info)
        validate_exe(files[names(version)[0]])
    if [describe(n,files[n]) for n in names(version)]!=manifest["artifacts"]:raise ValueError("Artifact integrity failed")
    return files,manifest
def stage(directory,key_file,version,commit,root):
    files,manifest=verify(directory,key_file,version,commit)
    root=root.absolute();root.mkdir(parents=True,exist_ok=True)
    target=root/(version+"-"+commit)
    if target.exists():raise ValueError("Already staged")
    with tempfile.TemporaryDirectory(dir=root,prefix="stage-") as d:
        work=Path(d)/"version";work.mkdir()
        for name,raw in files.items():(work/name).write_bytes(raw)
        (work/"manifest.json").write_bytes(canonical(manifest))
        (work/"manifest.ed25519").write_bytes((directory/"manifest.ed25519").read_bytes())
        os.rename(work,target)
    return target
def select(root,key_file,version,commit):
    check_context(version,commit);root=root.absolute();target=root/(version+"-"+commit)
    if not target.is_dir() or target.is_symlink():raise ValueError("No staged package")
    raw=(target/"manifest.json").read_bytes();key=key_file.read_bytes();sig=(target/"manifest.ed25519").read_bytes()
    Ed25519PublicKey.from_public_bytes(key).verify(sig,DOMAIN+raw)
    manifest=json.loads(raw)
    if canonical(manifest)!=raw or (manifest["component"],manifest["profile"],manifest["version"],manifest["source_commit"])!=("LFC-Windows","test",version,commit):raise ValueError("Wrong staged pin")
    metadata=[]
    for name in names(version):
        p=target/name
        if not p.is_file() or p.is_symlink() or p.stat().st_size>MAX:raise ValueError("Invalid staged component")
        metadata.append(describe(name,p.read_bytes()))
    if metadata!=manifest["artifacts"]:raise ValueError("Staged integrity denied")
    fd,tmp=tempfile.mkstemp(prefix="current-",dir=root)
    try:
        with os.fdopen(fd,"wb") as f:f.write(canonical({"profile":"test","version":version,"source_commit":commit,"directory":target.name}));f.flush();os.fsync(f.fileno())
        os.replace(tmp,root/"current.json")
    finally:
        if os.path.exists(tmp):os.unlink(tmp)
    print("Selected verified test version",version,commit,"(not launched)")
    return target
if __name__=="__main__":
    p=ArgumentParser(description=__doc__);sub=p.add_subparsers(dest="action",required=True)
    for name in ("pack","verify","stage","select"):
        q=sub.add_parser(name);q.add_argument("--version",required=True);q.add_argument("--commit",required=True)
        if name=="pack":q.add_argument("--exe",type=Path,required=True);q.add_argument("--llvm-license",type=Path,required=True);q.add_argument("--out",type=Path,required=True)
        else:
            q.add_argument("--trusted-public-key",type=Path,required=True)
            if name!="select":q.add_argument("--package",type=Path,required=True)
            if name in ("stage","select"):q.add_argument("--root",type=Path,required=True)
    a=p.parse_args()
    if a.action=="pack":pack(a.exe,a.version,a.commit,a.llvm_license,a.out)
    elif a.action=="verify":verify(a.package,a.trusted_public_key,a.version,a.commit);print("Verified exact test package")
    elif a.action=="stage":stage(a.package,a.trusted_public_key,a.version,a.commit,a.root)
    else:select(a.root,a.trusted_public_key,a.version,a.commit)
