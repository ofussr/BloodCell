"""Linux synthetic integration test; only this harness writes temporary fixture files."""
import ctypes as C, os, pathlib, subprocess, tempfile
base=pathlib.Path(__file__).resolve().parents[1]
U=C.c_uint64
NONE=(1<<64)-1
with tempfile.TemporaryDirectory(prefix="bloodcell-test-") as td:
    p=pathlib.Path(td)
    lib=p/"scanner.so"
    subprocess.run(["cc","-std=c17","-Wall","-Wextra","-Werror","-fPIC","-shared","-DBC_TEST",str(base/"scanner/readonly.c"),str(base/"tests/syscall_guard.c"),"-Wl,--wrap=open,--wrap=openat,--wrap=fstatat,--wrap=statx","-o",str(lib)],check=True)
    obj=p/"scanner.o"
    subprocess.run(["cc","-std=c17","-Wall","-Wextra","-Werror","-c",str(base/"scanner/readonly.c"),"-o",str(obj)],check=True)
    imports={line.split()[-1] for line in subprocess.check_output(["nm","-u",str(obj)],text=True).splitlines()}
    assert imports <= {"__errno_location","calloc","close","closedir","dirfd","fdopendir","free","fstat","fstatat","malloc","memcpy","open","openat","qsort","readdir","realloc","statvfs","statx","strcmp","strlen","_GLOBAL_OFFSET_TABLE_"}
    c=C.CDLL(str(lib))
    for fn,args in {"bc_test_start":[C.c_char_p],"bc_step":[],"bc_cancel":[],"bc_dispose":[],"bc_info":[U,U],"bc_node":[U,U,U],"bc_name":[U,U,C.c_void_p,U]}.items():
        f=getattr(c,fn);f.argtypes=args;f.restype=U
    root=p/"fixture";root.mkdir()
    outside=p/"outside";outside.mkdir();(outside/"secret").write_bytes(b"x"*333)
    d=root/"данные";d.mkdir();(d/"one").write_bytes(b"x"*31)
    os.link(d/"one",root/"hardlink")
    with (root/"sparse").open("wb") as f:f.truncate(8_000_000)
    (root/"outside").symlink_to(outside,target_is_directory=True)
    (d/"cycle").symlink_to(root,target_is_directory=True)
    for k in range(1200): (root/f"f{k:04d}").write_bytes(b"x")
    (root/"blocked").mkdir();(root/"blocked"/"hidden").write_bytes(b"z"*77);(root/"blocked").chmod(0)
    try:
        before={str(q.relative_to(root)):(q.lstat().st_mode,q.lstat().st_size,q.lstat().st_mtime_ns) for q in root.rglob("*")}
        fd_before=len(os.listdir("/proc/self/fd"))
        assert c.bc_test_start(os.fsencode(root))==1
        assert c.bc_step()==1
        while c.bc_step():pass
        assert c.bc_info(0,0)==2
        assert c.bc_info(0,1)>1200
        assert c.bc_info(0,2)>=3
        assert c.bc_info(0,3)==1
        assert c.bc_node(0,0,3)==8_001_231
        assert c.bc_node(0,0,4)<8_001_231
        names=[]
        i=c.bc_node(0,0,1);last=NONE
        while i!=NONE:
            size=c.bc_node(0,i,3);assert size<=last;last=size
            buf=C.create_string_buffer(1024);n=c.bc_name(0,i,buf,1024);names.append(buf.raw[:n].decode("utf-8"))
            assert c.bc_node(0,i,0)==0
            i=c.bc_node(0,i,2)
        assert "данные" in names and "outside" not in names and names[0]=="sparse"
        assert len(os.listdir("/proc/self/fd"))==fd_before
        assert c.bc_test_start(os.fsencode(root))==1
        assert c.bc_step()==1
        c.bc_cancel()
        assert c.bc_info(0,0)==3
        assert len(os.listdir("/proc/self/fd"))==fd_before
        assert c.bc_test_start(os.fsencode(root/"outside"))==0
        assert c.bc_info(0,0)==4
        c.bc_dispose()
        assert c.bc_info(0,1)==0
        after={str(q.relative_to(root)):(q.lstat().st_mode,q.lstat().st_size,q.lstat().st_mtime_ns) for q in root.rglob("*")}
        assert before==after
        print("PASS: dynamic tree, >1200 objects, exact logical bytes, allocated bytes, hard links, sparse file, symlinks, blocked directory, Unicode, descending sizes, cancellation, descriptor cleanup, unchanged fixture, read-only open flags, restricted object imports")
    finally:
        (root/"blocked").chmod(0o700)
