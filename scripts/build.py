"""Prepare exact verified Foundation header, compile portable test or native Win32."""
import argparse
import hashlib
import json
from io import BytesIO
from pathlib import Path
import shutil
import subprocess
import tempfile
from zipfile import ZipFile
from consume_pin import parse_pin,verify_pin
from update_fixture import cpp_source
from update_source_pin import verify_update_sources

ROOT=Path(__file__).resolve().parents[1]


def compile_build(candidate,out,mode,compiler=None,test_update=None):
    pin=parse_pin((ROOT/"config/foundation-pin.json").read_bytes(),"LFC-Windows")
    artifacts=verify_pin(candidate.absolute(),pin)
    verify_update_sources(ROOT)
    out=out.absolute();out.mkdir(parents=True,exist_ok=True)
    target=out/("lfc-windows-0.1.0-dev.13.exe" if mode=="windows" else "lfc-windows-portable-0.1.0-dev.13")
    if target.exists():raise ValueError("Use empty output directory")
    with tempfile.TemporaryDirectory(prefix="lfc-windows-build-") as temp:
        work=Path(temp);header=work/"foundation/presentation.hpp";header.parent.mkdir()
        with ZipFile(BytesIO(artifacts[pin["artifacts"][1]["name"]])) as archive:
            header.write_bytes(archive.read("native/windows/presentation.hpp"))
        sources=[str(ROOT/"src/application.cpp"),str(ROOT/("src/windows_main.cpp" if mode=="windows" else "src/portable_main.cpp"))]
        if mode=="windows":
            (work/"fixture_update_config.hpp").write_text(cpp_source(test_update,"staff-windows"))
            sources.extend(str(ROOT/"src/update"/f"update_{name}.cpp") for name in ("receipt","source","cng","winhttp"))
            manifest=(ROOT/"config/staff-console-v1.json").read_text()
            (work/"fixture_contract.hpp").write_text('inline constexpr char fixture_console_contract[] = R"LFC('+manifest+')LFC";\n')
            qr=json.loads((ROOT/"config/qr-encoder-pin.json").read_text())
            for name,digest in qr["files"].items():
                if hashlib.sha256((ROOT/"third_party/nayuki"/name).read_bytes()).hexdigest()!=digest:raise ValueError("QR encoder pin mismatch")
        if mode=="windows":sources.extend(str(ROOT/f) for f in ("src/win32/window.cpp","src/win32/secure_transport.cpp","src/win32/credential_vault.cpp","src/api/json.cpp","src/api/session.cpp","src/api/session_controller.cpp","src/api/transport_common.cpp","src/api/console.cpp","src/api/operations.cpp","src/api/desk.cpp","src/api/program.cpp","src/api/finance.cpp","src/api/safety.cpp","src/api/workspace_actions.cpp","src/offline/gateway.cpp","src/offline/queue.cpp","src/offline/file_storage.cpp","src/win32/dpapi_crypto.cpp","src/win32/fixture_workspace.cpp","src/hardware/badge.cpp","src/win32/badge_printer.cpp","third_party/nayuki/qrcodegen.cpp"))
        if mode=="portable":
            if test_update is not None:raise ValueError("Portable requires runtime fixture")
            compiler=compiler or shutil.which("g++")
            if not compiler:raise ValueError("C++20 compiler unavailable")
            command=[compiler,"-std=c++20","-Wall","-Wextra","-Werror","-O2","-I",str(work),*sources,"-o",str(target)]
        else:
            compiler=compiler or shutil.which("cl") or shutil.which("x86_64-w64-mingw32-g++")
            if not compiler:raise ValueError("Windows SDK/MSVC or MinGW target compiler unavailable")
            if Path(compiler).name.lower() in ("cl","cl.exe"):
                command=[compiler,"/nologo","/std:c++20","/EHsc","/W4","/WX","/O2","/utf-8","/Brepro","/D_WIN32_WINNT=0x0A00","/DWINVER=0x0A00",
                         "/I"+str(work),"/I"+str(ROOT/"src/update"),*sources,"/Fe:"+str(target),"user32.lib","winhttp.lib","advapi32.lib","comdlg32.lib","gdi32.lib","crypt32.lib","bcrypt.lib","ole32.lib","/link","/INCREMENTAL:NO"]
            else:
                command=[compiler,"-std=c++20","-Wall","-Wextra","-Werror","-O2","-D_WIN32_WINNT=0x0A00","-DWINVER=0x0A00","-ffile-prefix-map="+str(ROOT)+"=.","-ffile-prefix-map="+str(work)+"=.","-I",str(work),"-I",str(ROOT/"src/update"),*sources,"-o",str(target),
                         "-static","-luser32","-lwinhttp","-ladvapi32","-lcomdlg32","-lgdi32","-lcrypt32","-lbcrypt","-lole32","-Wl,--no-insert-timestamp"]
        subprocess.run(command,check=True,cwd=work,timeout=120)
    if mode=="windows" and target.read_bytes()[:2]!=b"MZ":raise ValueError("Not a Windows executable")
    digest=hashlib.sha256(target.read_bytes()).hexdigest()
    print(digest,target)
    return target,digest


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--candidate",required=True,type=Path);p.add_argument("--output-dir",required=True,type=Path)
    p.add_argument("--mode",choices=("portable","windows"),required=True);p.add_argument("--compiler");p.add_argument("--test-update-config",type=Path)
    a=p.parse_args();compile_build(a.candidate,a.output_dir,a.mode,a.compiler,a.test_update_config)
