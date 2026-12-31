"""Linux synthetic integration test; only this harness writes temporary fixture files."""
import ctypes as C, os, pathlib, subprocess, tempfile, time
base=pathlib.Path(__file__).resolve().parents[1]
U=C.c_uint64
NONE=(1<<64)-1
with tempfile.TemporaryDirectory(prefix="bloodcell-test-") as td:
    p=pathlib.Path(td)
    lib=p/"scanner.so"
    subprocess.run(["cc","-std=c17","-Wall","-Wextra","-Werror","-fPIC","-shared","-DBC_TEST",str(base/"scanner/readonly.c"),str(base/"tests/syscall_guard.c"),"-Wl,--wrap=open,--wrap=openat,--wrap=fstatat,--wrap=statx,--wrap=statvfs","-o",str(lib)],check=True)
    obj=p/"scanner.o"
    subprocess.run(["cc","-std=c17","-Wall","-Wextra","-Werror","-c",str(base/"scanner/readonly.c"),"-o",str(obj)],check=True)
    imports={line.split()[-1] for line in subprocess.check_output(["nm","-u",str(obj)],text=True).splitlines()}
    assert imports <= {"__errno_location","__stack_chk_fail","calloc","close","closedir","dirfd","fdopendir","free","fstat","fstatat","malloc","memcpy","memset","nanosleep","open","openat","pthread_create","pthread_detach","pthread_join","pthread_sigmask","qsort","read","readdir","realloc","sigfillset","statvfs","statx","strchr","strcmp","strlen","strncmp","strstr","_GLOBAL_OFFSET_TABLE_"}
    c=C.CDLL(str(lib))
    for fn,args in {"bc_test_start":[C.c_char_p],"bc_test_mounts":[C.c_char_p],"bc_volume":[U,C.c_void_p,U],"bc_child":[U,U,U],"bc_test_hold":[U],"bc_start":[U],"bc_poll":[],"bc_discover":[],"bc_volumes":[U],"bc_cancel":[],"bc_dispose":[],"bc_info":[U,U],"bc_node":[U,U,U],"bc_name":[U,U,C.c_void_p,U]}.items():
        f=getattr(c,fn);f.argtypes=args;f.restype=U
    def finish(limit=30):
        end=time.monotonic()+limit
        while c.bc_poll():
            assert time.monotonic()<end,"the worker did not stop"
            time.sleep(.001)
    def answered(but=0):
        end=time.monotonic()+30
        while c.bc_volumes(1)!=but:
            assert time.monotonic()<end,"a volume did not answer"
            time.sleep(.001)
    def reach(count):
        end=time.monotonic()+30
        while c.bc_info(0,1)<count:
            assert c.bc_poll()==1 and time.monotonic()<end
            time.sleep(.001)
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
        finish()
        assert c.bc_info(0,0)==2
        assert c.bc_info(0,1)>1200
        assert c.bc_info(0,2)>=3
        assert c.bc_info(0,3)==1
        assert c.bc_node(0,0,3)==8_001_231
        assert c.bc_node(0,0,4)<8_001_231
        names=[]
        i=c.bc_node(0,0,1);last=(NONE,NONE);hues=[]
        while i!=NONE:
            size=(c.bc_node(0,i,4),c.bc_node(0,i,3));assert size<=last;last=size;hues.append(c.bc_node(0,i,5))
            buf=C.create_string_buffer(1024);n=c.bc_name(0,i,buf,1024);names.append(buf.raw[:n].decode("utf-8"))
            assert c.bc_node(0,i,0)==0
            i=c.bc_node(0,i,2)
        by_number=[c.bc_child(0,0,k) for k in range(len(names))]
        walked=[];i=c.bc_node(0,0,1)
        while i!=NONE:walked.append(i);i=c.bc_node(0,i,2)
        assert by_number==walked and c.bc_child(0,0,len(names))==NONE
        # Reasons: 0 links, 1 no access, 2 other volumes, 3 cloud, 4 other.
        reasons=[c.bc_info(0,8+k) for k in range(5)]
        assert reasons==[2,1,0,0,0] and sum(reasons)==c.bc_info(0,2)
        assert "данные" in names and "outside" not in names
        # An empty 8 MB sparse file occupies nothing, so it must not lead the list.
        assert names[0]!="sparse" and names.index("sparse")>names.index("f1199")
        # Neighbours differ in colour, also where the last sector meets the first one.
        assert all(a!=b for a,b in zip(hues,hues[1:]+hues[:1]))
        def child(parent,name):
            i=c.bc_node(0,parent,1)
            while i!=NONE:
                buf=C.create_string_buffer(1024);n=c.bc_name(0,i,buf,1024)
                if buf.raw[:n].decode("utf-8")==name:return i
                i=c.bc_node(0,i,2)
        folder=child(0,"данные");inner=c.bc_node(0,folder,1)
        assert c.bc_node(0,0,7)==len(names)
        assert inner==NONE or c.bc_node(0,inner,5)==c.bc_node(0,folder,5)
        assert len(os.listdir("/proc/self/fd"))==fd_before
        # Hold the worker in the middle: the UI side stays responsive and sees counters, not the tree.
        c.bc_test_hold(320);held=os.fsencode(root)
        assert c.bc_test_start(held)==1
        reach(200)
        assert c.bc_info(0,0)==1 and c.bc_node(0,0,0)==NONE
        assert c.bc_name(0,0,C.create_string_buffer(8),8)==0
        assert c.bc_test_start(held)==0 and c.bc_start(0)==0
        begin=time.monotonic();c.bc_cancel();assert time.monotonic()-begin<.05
        finish(2)
        assert c.bc_info(0,0)==3 and 200<=c.bc_info(0,1)<1200
        assert c.bc_node(0,0,0)==0
        c.bc_test_hold(0)
        assert len(os.listdir("/proc/self/fd"))==fd_before
        assert c.bc_test_start(os.fsencode(root/"outside"))==1
        finish()
        assert c.bc_info(0,0)==4 and c.bc_info(0,1)==0
        # Volumes: local file systems once each, no network, images, bind mounts or covered mounts.
        table=r"""60 1 0:32 /root / rw - btrfs /dev/sda3 rw,subvolid=257,subvol=/root
61 60 0:32 /home /home rw shared:2 - btrfs /dev/sda3 rw,subvolid=256,subvol=/home
62 60 8:2 / /boot rw shared:3 master:1 - ext4 /dev/sda2 rw
63 62 8:1 / /boot/efi rw - vfat /dev/sda1 rw
64 60 0:40 / /proc rw - proc proc rw
65 60 7:1 / /snap/core/1 ro - squashfs /dev/loop1 ro
66 60 0:50 / /mnt/nas rw - nfs4 nas:/x rw
67 60 8:17 / /run/media/m/My\040USB rw - exfat /dev/sdb1 rw
68 60 8:2 /grub2 /mnt/bind rw - ext4 /dev/sda2 rw
69 60 0:32 /home/m/x /srv/x rw - btrfs /dev/sda3 rw,subvolid=256,subvol=/home
70 60 8:2 / /boot2 rw - ext4 /dev/sda2 rw
71 67 8:33 / /run/media/m/My\040USB rw - ext4 /dev/sdc1 rw
broken line
72 60 9999999999999999999999:1 / /bad rw - ext4 x rw
"""
        def volumes():
            out=[]
            for d in range(64):
                buf=C.create_string_buffer(4096);n=c.bc_volume(d,buf,4096)
                if n:out.append((os.fsdecode(buf.raw[:n]),c.bc_info(d,7)))
            return out
        assert c.bc_test_mounts(C.create_string_buffer(os.fsencode(table)))==0b11111
        assert volumes()==[("/",1),("/home",1),("/boot",0),("/boot/efi",0),("/run/media/m/My USB",0)],volumes()
        assert c.bc_test_mounts(C.create_string_buffer(b""))==0 and volumes()==[]
        many="".join(f"{100+k} 1 9:{k} / /m{k} rw - ext4 /dev/x{k} rw\n" for k in range(70))
        answered()
        assert c.bc_test_mounts(C.create_string_buffer(many.encode()))==(1<<64)-1 and c.bc_volumes(2)==6
        answered()
        # A disk that hangs delays neither the call nor the others, and its place stays taken.
        def mounts(*rows):return c.bc_test_mounts(C.create_string_buffer("".join(f"{i} 1 9:{i} / {t} rw - ext4 /dev/x rw\n" for i,t in rows).encode()))
        a,b,e=str(p),str(root),str(outside)
        c.guard_hang(os.fsencode(b));begin=time.monotonic()
        assert mounts((1,"/"),(2,b),(3,a))==0b111 and c.bc_volumes(2)==0 and time.monotonic()-begin<.5
        answered(0b010)
        # Some file systems report no size at all, so compare with what the system says.
        def sizes(d,path):
            v=os.statvfs(path);return (c.bc_info(d,5)>0)==(v.f_blocks>0)
        assert sizes(0,"/") and c.bc_info(1,5)==0 and sizes(2,a)
        assert mounts((1,"/"),(3,a),(4,e))==0b1101,"the place of a hanging disk was reused"
        answered(0b010)
        c.guard_hang(None);answered()
        assert [n for n,_ in volumes()]==["/",a,e]
        # A finished tree survives a new look at the volumes, but not a new disk on the same path.
        assert c.bc_test_start(os.fsencode(root))==1 and c.bc_discover()==0
        finish();n=c.bc_info(0,1);assert n>1200
        assert mounts((1,"/"),(3,a))==0b101 and c.bc_info(0,1)==n and c.bc_info(0,0)==2 and (c.bc_info(0,13)>0)==(os.statvfs("/").f_blocks>os.statvfs("/").f_bfree)
        answered();assert mounts((9,"/"),(3,a))==0b101 and c.bc_info(0,1)==0 and c.bc_info(0,0)==0
        answered()
        # Starting again measures the volume again instead of keeping the launch value.
        assert c.bc_discover()==1;mask=c.bc_volumes(0);answered();real=volumes();assert mask&1 and real[0][0]=="/" and sizes(0,"/")
        filler=p/"filler";before_used=c.bc_info(0,4)
        same_volume=os.stat(p).st_dev==os.stat("/").st_dev
        if same_volume:
            with filler.open("wb") as f:f.write(os.urandom(32_000_000));f.flush();os.fsync(f.fileno())
            assert c.bc_info(0,4)==before_used
            assert c.bc_test_start(held)==1
            finish()
            assert c.bc_info(0,4)>=before_used+16_000_000
            filler.unlink()
        # Closing during a scan must neither wait for the whole tree nor leak a descriptor.
        c.bc_test_hold(320)
        assert c.bc_test_start(held)==1
        reach(200)
        begin=time.monotonic();assert c.bc_dispose()==0;assert time.monotonic()-begin<.5
        assert len(os.listdir("/proc/self/fd"))==fd_before
        assert c.bc_info(0,1)==0
        after={str(q.relative_to(root)):(q.lstat().st_mode,q.lstat().st_size,q.lstat().st_mtime_ns) for q in root.rglob("*")}
        assert before==after
        print("PASS: dynamic tree, >1200 objects, exact logical bytes, allocated bytes, hard links, sparse file, order by allocated size, children by number, skip reasons, choice of volumes, more than 64 volumes, hanging volume, kept and replaced volumes, neighbour colours, child counts, closed running tree, cancel and exit during a scan, "+("refreshed capacity, " if same_volume else "")+"symlinks, blocked directory, Unicode, descending sizes, cancellation, descriptor cleanup, unchanged fixture, read-only open flags, restricted object imports")
    finally:
        (root/"blocked").chmod(0o700)
