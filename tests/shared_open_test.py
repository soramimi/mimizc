"""Run after compiling shared_open_test.cc for both architectures."""
import subprocess
from pathlib import Path
import struct
import uuid

name = uuid.uuid4().hex
x86 = "build/shared_open_x86.exe"
x64 = "build/shared_open_x64.exe"
for exe, machine in [(x86, 0x14C), (x64, 0x8664)]:
    image = Path(exe).read_bytes()
    offset = struct.unpack_from("<I", image, 60)[0]
    assert struct.unpack_from("<H", image, offset + 4)[0] == machine, exe
for owner, peer in [(x64, x86), (x86, x64)]:
    subprocess.run([peer, name, "manual"], check=True, timeout=10)
    subprocess.run([peer, name, "fallback"], check=True, timeout=10)
    with subprocess.Popen([owner, name, "hold"], stdin=subprocess.PIPE,
                          stdout=subprocess.PIPE, text=True) as process:
        try:
            assert process.stdout.readline().strip() == "ready"
            subprocess.run([peer, name, "check"], check=True, timeout=10)
            writers = [subprocess.Popen([arch, name, "write"]) for arch in (owner, peer)]
            for writer in writers:
                assert writer.wait(timeout=20) == 0
            subprocess.run([peer, name + "-other", "empty"], check=True, timeout=10)
        finally:
            process.stdin.close()
        assert process.wait(timeout=10) == 0
    subprocess.run([peer, name, "empty"], check=True, timeout=10)
with subprocess.Popen([x64, name, "owner"], stdin=subprocess.PIPE,
                      stdout=subprocess.PIPE, text=True) as owner:
    assert owner.stdout.readline().strip() == "ready"
    with subprocess.Popen([x86, name, "survivor"], stdin=subprocess.PIPE,
                          stdout=subprocess.PIPE, text=True) as peer:
        assert peer.stdout.readline().strip() == "ready"
        owner.stdin.close()
        assert owner.wait(timeout=10) == 0
        peer.stdin.close()
        assert peer.wait(timeout=10) == 0
subprocess.run([x64, name, "empty"], check=True, timeout=10)
print("PASS x86/x64 ACL fallback, initial state, concurrent updates, isolation, owner exit and last close")
