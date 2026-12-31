/* Read-only metadata backend. No user file contents, no writes, no path input in public ABI.
 *
 * Threads. Every bc_ function is called from the UI thread only. One worker at a time walks one
 * volume and owns that Tree, the frames and the other scan globals until bc_poll joins it. While it
 * runs the UI may read only `shared` values; bc_node and bc_name refuse that volume. Joining makes
 * the finished tree visible, so the tree itself needs no locks.
 *
 * Asking a volume for its size can hang as well. Each volume therefore gets a short-lived probe
 * thread that touches nothing but its own Probe and the shared sizes. A slot stays busy until its
 * probe is back and is neither reused nor probed again before that.
 */
#define _GNU_SOURCE
#define _WIN32_WINNT 0x0A00
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include <wchar.h>
#ifdef _WIN32
#include <windows.h>
#include <winternl.h>
#include <process.h>
#else
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>
#include <errno.h>
#include <time.h>
#include <pthread.h>
#include <signal.h>
#endif
#define NONE UINT64_MAX
#ifdef _WIN32
#define DRIVES 26
#else
#define DRIVES 64
#endif
#define DEPTH 512
/* Why something is missing from the tree. */
enum { LINK, DENIED, VOLUME, CLOUD, OTHER, REASONS };
/* While a directory is being read, first and next link its children. Once it is finished, first is
 * where they start in Tree.order (largest first) and a child's next is its own place there. */
typedef struct { uint64_t parent,first,next,size,allocated,hue; char *name; uint32_t dir,items; } Node;
#ifdef _WIN32
typedef volatile LONG64 shared;
static uint64_t get(shared*p){return (uint64_t)InterlockedCompareExchange64(p,0,0);}
static void put(shared*p,uint64_t v){InterlockedExchange64(p,(LONG64)v);}
static void pause_ms(void){Sleep(1);}
static HANDLE worker;
#else
typedef uint64_t shared;
static uint64_t get(shared*p){return __atomic_load_n(p,__ATOMIC_ACQUIRE);}
static void put(shared*p,uint64_t v){__atomic_store_n(p,v,__ATOMIC_RELEASE);}
static void pause_ms(void){struct timespec t={0,1000000};nanosleep(&t,NULL);}
static pthread_t worker;
#endif
enum { RUNNING=1, DONE=2, CANCELLED=3, FAILED=4 };
enum { KEEP_PARTIAL=1, ABANDON=2 };
/* UI to worker: a stop request. Worker to UI: progress and, last of all, the outcome. */
static shared stop,outcome,live_count,live_skipped,live_duplicates;
typedef struct { Node *nodes; uint32_t *order; size_t count,cap,placed; uint64_t *seen; size_t seen_cap,seen_count; uint64_t skipped,reasons[REASONS],duplicates; shared total,used; uint64_t used_then,serial; unsigned present,status; } Tree;
#ifdef _WIN32
typedef struct { HANDLE h; unsigned char *buf; FILE_ID_BOTH_DIR_INFO *entry; uint64_t node; int restart; } Frame;
static DWORD volume;
typedef NTSTATUS (NTAPI *NtOpenFn)(PHANDLE,ACCESS_MASK,POBJECT_ATTRIBUTES,PIO_STATUS_BLOCK,PLARGE_INTEGER,ULONG,ULONG,ULONG,ULONG,PVOID,ULONG);
static NtOpenFn nt_open;
#else
typedef struct { DIR *dir; uint64_t node; } Frame;
static dev_t volume;
#ifdef __linux__
static uint64_t mount_id;
static int mount_of(int fd,const char *name,int flags,uint64_t*out){struct statx s;if(statx(fd,name,flags,STATX_MNT_ID,&s)||!(s.stx_mask&STATX_MNT_ID))return 0;*out=s.stx_mnt_id;return 1;}
#endif
#endif
static Tree trees[DRIVES];
static Frame frames[DEPTH];
static size_t depth;
static int active=-1; /* UI thread only */
enum { UNKNOWN, LOCAL, FOREIGN };
/* The probe writes kind and serial first and clears busy last. */
typedef struct { shared busy,kind,serial; } Probe;
static Probe probes[DRIVES];
static uint64_t missed; /* volumes beyond the last slot */
/* The volume behind this slot is gone or another one took its place. */
static void forget(unsigned d);
static void skip(Tree*t,int why){t->skipped++;t->reasons[why]++;}
static uint64_t sat(uint64_t a,uint64_t b){return UINT64_MAX-a<b?UINT64_MAX:a+b;}
static void clear_tree(Tree *t){for(size_t i=0;i<t->count;i++)free(t->nodes[i].name);free(t->nodes);free(t->order);free(t->seen);t->nodes=NULL;t->order=NULL;t->seen=NULL;t->count=t->cap=t->placed=t->seen_cap=t->seen_count=0;t->skipped=t->duplicates=0;memset(t->reasons,0,sizeof(t->reasons));}
static uint64_t add(Tree *t,uint64_t p,const char *name,unsigned dir,uint64_t size,uint64_t allocated){
    if(t->count==t->cap){size_t nc=t->cap?t->cap*2:256;if(nc<t->cap||nc>SIZE_MAX/sizeof(Node))return NONE;Node *v=realloc(t->nodes,nc*sizeof(Node));if(!v)return NONE;t->nodes=v;uint32_t*o=realloc(t->order,nc*sizeof(*o));if(!o)return NONE;t->order=o;t->cap=nc;}
    if(t->count>=UINT32_MAX)return NONE;
    size_t len=strlen(name)+1;char *copy=malloc(len);if(!copy)return NONE;memcpy(copy,name,len);
    uint64_t i=t->count++;Node n={p,NONE,NONE,size,allocated,0,copy,dir,0};
    if(p!=i){n.next=t->nodes[p].first;t->nodes[p].first=i;}t->nodes[i]=n;return i;
}
static uint64_t hash(uint64_t x){x^=x>>30;x*=UINT64_C(0xbf58476d1ce4e5b9);x^=x>>27;x*=UINT64_C(0x94d049bb133111eb);return x^(x>>31);}
static int remember(Tree*t,uint64_t id){
    if(!id)return -1;
    if(!t->seen_cap||t->seen_count>=t->seen_cap/2){size_t n=t->seen_cap?t->seen_cap*2:1024;if(n<t->seen_cap||n>SIZE_MAX/sizeof(uint64_t))return -1;uint64_t*v=calloc(n,sizeof(*v));if(!v)return -1;for(size_t i=0;i<t->seen_cap;i++){uint64_t k=t->seen[i];if(k){size_t j=hash(k)&(n-1);while(v[j])j=(j+1)&(n-1);v[j]=k;}}free(t->seen);t->seen=v;t->seen_cap=n;}
    size_t i=hash(id)&(t->seen_cap-1);while(t->seen[i]&&t->seen[i]!=id)i=(i+1)&(t->seen_cap-1);if(t->seen[i])return 0;t->seen[i]=id;t->seen_count++;return 1;
}
static void close_frame(Frame*f){
#ifdef _WIN32
    CloseHandle(f->h);free(f->buf);
#else
    closedir(f->dir);
#endif
}
static Tree *sorting;
/* Allocated size first: a sparse file must not outrank files that really occupy the disk. */
static int compare(const void*a,const void*b){const Node*x=&sorting->nodes[*(const uint32_t*)a],*y=&sorting->nodes[*(const uint32_t*)b];if(x->allocated!=y->allocated)return x->allocated>y->allocated?-1:1;if(x->size!=y->size)return x->size>y->size?-1:1;return strcmp(x->name,y->name);}
static void finish_dir(Tree*t,uint64_t n){
    Node*p=&t->nodes[n];size_t start=t->placed,end=start;
    for(uint64_t i=p->first;i!=NONE;i=t->nodes[i].next){p->size=sat(p->size,t->nodes[i].size);p->allocated=sat(p->allocated,t->nodes[i].allocated);t->order[end++]=(uint32_t)i;}
    sorting=t;if(end-start>1)qsort(t->order+start,end-start,sizeof(*t->order),compare);
    for(size_t j=start;j<end;j++)t->nodes[t->order[j]].next=j;
    p->first=start;p->items=(uint32_t)(end-start);t->placed=end;
}
/* Colours follow the sorted top level, so neighbours differ; descendants inherit.
 * A parent always has a smaller index than its children, so one pass is enough. */
static void color_tree(Tree*t){
    if(!t->count)return;
    const Node*root=&t->nodes[0];
    for(uint32_t k=0;k<root->items;k++)t->nodes[t->order[root->first+k]].hue=k&&k%6==0&&k+1==root->items?3:k%6;
    for(size_t i=1;i<t->count;i++)if(t->nodes[i].parent)t->nodes[i].hue=t->nodes[t->nodes[i].parent].hue;
}
#ifdef _WIN32
static void root_path(unsigned d,wchar_t*p){p[0]=(wchar_t)('A'+d);p[1]=L':';p[2]=L'\\';p[3]=0;}
/* A tag with this bit names another place: a symbolic link, a junction, a mounted volume. */
#define SURROGATE(tag) (((tag)&0x20000000u)!=0)
#define CLOUD_TAG(tag) (((tag)&0xffff0fffu)==0x9000001au)
/* Listing such a folder would make the sync client fetch it. */
#define RECALL (FILE_ATTRIBUTE_OFFLINE|0x00040000u|0x00400000u)
/* Files are only described by their directory entry and never opened, so any tag that does not
 * lead elsewhere is fine. A folder has to be opened and must be an ordinary or a filled cloud one. */
static int refused(DWORD a,DWORD tag){
    if(!(a&FILE_ATTRIBUTE_REPARSE_POINT))tag=0;
    if(SURROGATE(tag))return LINK;
    if(!(a&FILE_ATTRIBUTE_DIRECTORY))return -1;
    if(a&RECALL)return CLOUD;
    return !tag||CLOUD_TAG(tag)?-1:OTHER;
}
static int push(HANDLE h,uint64_t n){if(depth>=DEPTH){CloseHandle(h);return 0;}unsigned char*b=malloc(65536);if(!b){CloseHandle(h);return 0;}frames[depth++]=(Frame){h,b,NULL,n,1};return 1;}
static HANDLE child_handle(Frame*f,FILE_ID_BOTH_DIR_INFO*e,int*why){
    *why=OTHER;
    if(!nt_open||!e->FileNameLength||e->FileNameLength>USHRT_MAX)return INVALID_HANDLE_VALUE;
    UNICODE_STRING name={.Length=(USHORT)e->FileNameLength,.MaximumLength=(USHORT)e->FileNameLength,.Buffer=e->FileName};
    OBJECT_ATTRIBUTES oa={.Length=sizeof(oa),.RootDirectory=f->h,.ObjectName=&name,.Attributes=0x40};IO_STATUS_BLOCK ios;HANDLE h=NULL;
    /* FILE_OPEN; FILE_DIRECTORY_FILE | FILE_SYNCHRONOUS_IO_NONALERT | FILE_OPEN_REPARSE_POINT */
    NTSTATUS s=nt_open(&h,FILE_LIST_DIRECTORY|FILE_READ_ATTRIBUTES|SYNCHRONIZE,&oa,&ios,NULL,0,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,1,0x00200021,NULL,0);
    if(s<0){if((unsigned long)s==0xC0000022ul)*why=DENIED;return INVALID_HANDLE_VALUE;}
    BY_HANDLE_FILE_INFORMATION info;FILE_ATTRIBUTE_TAG_INFO tag={0,0};
    if(GetFileInformationByHandle(h,&info)&&(!(info.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT)||GetFileInformationByHandleEx(h,FileAttributeTagInfo,&tag,sizeof(tag)))
       &&refused(info.dwFileAttributes,tag.ReparseTag)<0&&(info.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)&&info.dwVolumeSerialNumber==volume
       &&(((uint64_t)info.nFileIndexHigh<<32)|info.nFileIndexLow)==(uint64_t)e->FileId.QuadPart)return h;
    CloseHandle(h);return INVALID_HANDLE_VALUE;
}
/* Ask for real tags on this thread: Windows can disguise cloud placeholders as plain files. */
static void expose_placeholders(void){typedef CHAR (NTAPI*Fn)(CHAR);Fn f=(Fn)(void*)GetProcAddress(GetModuleHandleW(L"ntdll.dll"),"RtlSetThreadPlaceholderCompatibilityMode");if(f)f(2);}
static void measure(Tree*t,unsigned d){wchar_t path[4];root_path(d,path);ULARGE_INTEGER free,total;if(GetDiskFreeSpaceExW(path,NULL,&total,&free)){put(&t->total,total.QuadPart);put(&t->used,total.QuadPart>=free.QuadPart?total.QuadPart-free.QuadPart:0);}}
static void probe(unsigned d){
    Probe*p=&probes[d];wchar_t path[4];root_path(d,path);DWORD serial=0,old;
    /* No "insert a disk" box for an empty card reader. */
    SetThreadErrorMode(SEM_FAILCRITICALERRORS,&old);
    UINT type=GetDriveTypeW(path);int local=type==DRIVE_FIXED||type==DRIVE_REMOVABLE;
    if(local){if(!GetVolumeInformationW(path,NULL,0,&serial,NULL,NULL,NULL,0))serial=0;measure(&trees[d],d);}
    put(&p->serial,serial);put(&p->kind,local?LOCAL:FOREIGN);put(&p->busy,0);
}
static unsigned __stdcall probe_entry(void*d){probe((unsigned)(uintptr_t)d);return 0;}
static void start_probe(unsigned d){
    put(&probes[d].busy,1);HANDLE h=(HANDLE)_beginthreadex(NULL,0,probe_entry,(void*)(uintptr_t)d,0,NULL);
    if(h)CloseHandle(h);else put(&probes[d].busy,0);
}
/* Letters come from memory; whatever needs the disk itself is left to the probes. */
static void find_volumes(void){
    DWORD mask=GetLogicalDrives();
    for(unsigned d=0;d<DRIVES;d++){
        if(!(mask>>d&1)){forget(d);trees[d].present=0;if(!get(&probes[d].busy))put(&probes[d].kind,UNKNOWN);}
        else if(!get(&probes[d].busy))start_probe(d);
    }
}
/* Take over what the probes have found. The volume being scanned belongs to the worker. */
static void settle(void){
    for(unsigned d=0;d<DRIVES;d++){
        if(get(&probes[d].busy)||(int)d==active)continue;
        trees[d].present=get(&probes[d].kind)==LOCAL;
        if(trees[d].status&&(!trees[d].present||trees[d].serial!=get(&probes[d].serial)))forget(d);
    }
}
static int open_root(Tree*t,const wchar_t*path,const char*label){wchar_t fs[32];
    nt_open=(NtOpenFn)(void*)GetProcAddress(GetModuleHandleW(L"ntdll.dll"),"NtCreateFile");if(!nt_open)return 0;
    expose_placeholders();
    HANDLE h=CreateFileW(path,FILE_LIST_DIRECTORY|FILE_READ_ATTRIBUTES|SYNCHRONIZE,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,NULL,OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS|FILE_FLAG_OPEN_REPARSE_POINT,NULL);if(h==INVALID_HANDLE_VALUE)return 0;
    BY_HANDLE_FILE_INFORMATION info;if(!GetVolumeInformationByHandleW(h,NULL,0,NULL,NULL,NULL,fs,32)||wcscmp(fs,L"NTFS")||!GetFileInformationByHandle(h,&info)||(info.dwFileAttributes&(FILE_ATTRIBUTE_REPARSE_POINT|RECALL))||!(info.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)){CloseHandle(h);return 0;}volume=info.dwVolumeSerialNumber;t->serial=volume;
    if(add(t,0,label,1,0,0)==NONE){CloseHandle(h);return 0;}return push(h,0);
}
static int start_root(Tree*t,unsigned d){wchar_t path[4];root_path(d,path);char label[4]={(char)('A'+d),':','\\',0};return open_root(t,path,label);}
static int next_entry(Tree*t){
    Frame*f=&frames[depth-1];
    if(!f->entry){if(!GetFileInformationByHandleEx(f->h,f->restart?FileIdBothDirectoryRestartInfo:FileIdBothDirectoryInfo,f->buf,65536)){if(GetLastError()!=ERROR_NO_MORE_FILES)skip(t,OTHER);return 0;}f->restart=0;f->entry=(FILE_ID_BOTH_DIR_INFO*)f->buf;}
    FILE_ID_BOTH_DIR_INFO*e=f->entry;size_t off=(unsigned char*)e-f->buf;size_t hdr=offsetof(FILE_ID_BOTH_DIR_INFO,FileName);
    if(off>65536-hdr||e->FileNameLength>65536-off-hdr||!e->FileNameLength||e->FileNameLength%2){skip(t,OTHER);return 0;}
    if(e->NextEntryOffset){if(e->NextEntryOffset<hdr+e->FileNameLength||e->NextEntryOffset>65536-off-hdr||e->NextEntryOffset%8){skip(t,OTHER);return 0;}f->entry=(FILE_ID_BOTH_DIR_INFO*)((unsigned char*)e+e->NextEntryOffset);}else f->entry=NULL;
    int len=(int)e->FileNameLength/2;if((len==1&&e->FileName[0]==L'.')||(len==2&&e->FileName[0]==L'.'&&e->FileName[1]==L'.'))return 1;
    /* For a reparse point EaSize holds its tag. */
    int why=refused(e->FileAttributes,e->EaSize);if(why>=0){skip(t,why);return 1;}
    for(int i=0;i<len;i++)if(e->FileName[i]==L'\\'||e->FileName[i]==L'/'||e->FileName[i]==L':'||!e->FileName[i]){skip(t,OTHER);return 1;}
    char name[1024];int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,e->FileName,len,name,sizeof(name)-1,NULL,NULL);if(n<=0){skip(t,OTHER);return 1;}name[n]=0;
    unsigned dir=(e->FileAttributes&FILE_ATTRIBUTE_DIRECTORY)!=0;
    if(e->EndOfFile.QuadPart<0||e->AllocationSize.QuadPart<0){skip(t,OTHER);return 1;}
    if(!dir){int r=remember(t,(uint64_t)e->FileId.QuadPart);if(r<=0){if(!r)t->duplicates++;else skip(t,OTHER);return 1;}}
    uint64_t i=add(t,f->node,name,dir,dir?0:(uint64_t)e->EndOfFile.QuadPart,dir?0:(uint64_t)e->AllocationSize.QuadPart);if(i==NONE)return -1;
    if(dir){HANDLE h=child_handle(f,e,&why);if(h==INVALID_HANDLE_VALUE)skip(t,why);else if(!push(h,i))skip(t,OTHER);}return 1;
}
#else
/* Volumes come from the kernel's own table of mounts. Listing them opens no user file. */
typedef struct { char*target; uint64_t id; unsigned major,minor,shared,pooled; } Mount;
static Mount mounts[DRIVES];
static void measure_path(Tree*t,const char*path){struct statvfs s;if(path&&!statvfs(path,&s)){put(&t->total,(uint64_t)s.f_blocks*s.f_frsize);put(&t->used,(uint64_t)(s.f_blocks-s.f_bfree)*s.f_frsize);}}
static void measure(Tree*t,unsigned d){measure_path(t,mounts[d].target);}
typedef struct { char*root,*target,*type,*options; uint64_t id; unsigned major,minor; int drop; } Line;
static int listed(const char*const*list,const char*s){for(;*list;list++)if(!strcmp(*list,s))return 1;return 0;}
/* The kernel writes space, tab, newline and backslash in paths as \040 and so on. */
static void unescape(char*s){char*o=s;while(*s){if(s[0]=='\\'&&s[1]>='0'&&s[1]<='3'&&s[2]>='0'&&s[2]<='7'&&s[3]>='0'&&s[3]<='7'){*o++=(char)((s[1]-'0')*64+(s[2]-'0')*8+(s[3]-'0'));s+=4;}else *o++=*s++;}*o=0;}
static int number(char**s,uint64_t*out){char*p=*s;uint64_t v=0;if(*p<'0'||*p>'9')return 0;while(*p>='0'&&*p<='9'){if(v>UINT32_MAX)return 0;v=v*10+(uint64_t)(*p++-'0');}*s=p;*out=v;return 1;}
static char*word(char**s){char*p=*s;if(!p||!*p)return NULL;char*e=strchr(p,' ');if(e){*e=0;*s=e+1;}else *s=p+strlen(p);return p;}
/* id parent major:minor root target options [optional...] - type source super-options */
static int parse_line(char*s,Line*m){
    uint64_t v,major,minor;if(!number(&s,&m->id)||*s++!=' '||!number(&s,&v)||*s++!=' '||!number(&s,&major)||*s++!=':'||!number(&s,&minor)||*s++!=' ')return 0;
    m->major=(unsigned)major;m->minor=(unsigned)minor;m->drop=0;
    m->root=word(&s);m->target=word(&s);if(!m->root||!m->target)return 0;
    char*w;do w=word(&s);while(w&&strcmp(w,"-"));
    m->type=word(&s);if(!w||!m->type||!word(&s))return 0;m->options=s;
    unescape(m->root);unescape(m->target);unescape(m->options);return m->target[0]=='/';
}
/* A mount shows the whole file system, or a whole btrfs subvolume, and not a folder of it. */
static int whole(const Line*m){
    if(strcmp(m->type,"btrfs"))return !strcmp(m->root,"/");
    const char*o=strstr(m->options,"subvol=");if(!o)return 1;
    o+=7;size_t n=strlen(m->root);return !strncmp(o,m->root,n)&&(o[n]==0||o[n]==',');
}
/* A volume keeps its slot, and with it its tree, for as long as it stays mounted. */
static int same_mount(const Mount*m,const Line*l){return m->target&&m->id==l->id&&m->major==l->major&&m->minor==l->minor&&!strcmp(m->target,l->target);}
static uint64_t choose_mounts(char*text){
    static const char*const local[]={"ext2","ext3","ext4","btrfs","xfs","f2fs","jfs","reiserfs","bcachefs","zfs","nilfs2","vfat","exfat","ntfs","ntfs3","fuseblk","hfs","hfsplus",NULL};
    static const char*const pooled[]={"btrfs","zfs","bcachefs",NULL};
    missed=0;
    size_t cap=1,n=0;for(const char*c=text;*c;c++)cap+=*c=='\n';
    Line*l=calloc(cap,sizeof(*l));if(!l)return 0;
    for(char*s=text;s&&*s;){char*e=strchr(s,'\n');if(e)*e=0;if(parse_line(s,&l[n])&&(!strcmp(l[n].target,"/")||listed(local,l[n].type)))n++;s=e?e+1:NULL;}
    for(size_t i=0;i<n;i++)for(size_t j=0;j<n;j++){
        if(i==j)continue;
        /* The last mount on a path hides the earlier ones. */
        if(i<j&&!strcmp(l[i].target,l[j].target))l[i].drop=1;
        int same=l[i].major==l[j].major&&l[i].minor==l[j].minor;
        if(!same||!strcmp(l[i].target,"/"))continue;
        /* Bind mounts repeat what another volume already shows. */
        if(!whole(&l[i])&&(whole(&l[j])||!strcmp(l[j].target,"/")))l[i].drop=1;
        if(!strcmp(l[i].root,l[j].root)&&(j<i||!strcmp(l[j].target,"/"))&&!l[j].drop)l[i].drop=1;
    }
    for(unsigned d=0;d<DRIVES;d++){
        size_t i=0;while(i<n&&(l[i].drop||!same_mount(&mounts[d],&l[i])))i++;
        if(i<n){l[i].drop=1;mounts[d].pooled=(unsigned)listed(pooled,l[i].type);continue;}
        forget(d);free(mounts[d].target);mounts[d]=(Mount){0};
    }
    for(int first=1;first>=0;first--)for(size_t i=0;i<n;i++){
        if(l[i].drop||(strcmp(l[i].target,"/")==0)!=first)continue;
        unsigned d=0;while(d<DRIVES&&(mounts[d].target||get(&probes[d].busy)))d++;
        if(d==DRIVES){missed++;continue;}
        size_t len=strlen(l[i].target)+1;char*copy=malloc(len);if(!copy)continue;memcpy(copy,l[i].target,len);
        mounts[d]=(Mount){copy,l[i].id,l[i].major,l[i].minor,0,(unsigned)listed(pooled,l[i].type)};put(&trees[d].total,0);put(&trees[d].used,0);
    }
    uint64_t mask=0;
    for(unsigned i=0;i<DRIVES;i++){
        if(!mounts[i].target)continue;
        mask|=UINT64_C(1)<<i;mounts[i].shared=mounts[i].pooled;
        for(unsigned j=0;j<DRIVES;j++)if(i!=j&&mounts[j].target&&mounts[i].major==mounts[j].major&&mounts[i].minor==mounts[j].minor)mounts[i].shared=1;
    }
    free(l);return mask;
}
static char*read_mounts(void){
    int fd=open("/proc/self/mountinfo",O_RDONLY|O_CLOEXEC);if(fd<0)return NULL;
    size_t cap=65536,len=0;char*b=malloc(cap);
    while(b){ssize_t r=read(fd,b+len,cap-len-1);if(r<0&&errno==EINTR)continue;if(r<=0){b[len]=0;break;}len+=(size_t)r;
        if(cap-len<4096){char*v=cap<(size_t)16<<20?realloc(b,cap*2):NULL;if(!v){free(b);b=NULL;}else{b=v;cap*=2;}}}
    close(fd);return b;
}
typedef struct { unsigned d; char path[]; } Errand;
static void*probe_entry(void*arg){Errand*e=arg;unsigned d=e->d;measure_path(&trees[d],e->path);free(e);put(&probes[d].busy,0);return NULL;}
static int spawn_thread(pthread_t*,void*(*)(void*),void*,int);
static void start_probe(unsigned d){
    size_t len=strlen(mounts[d].target)+1;Errand*e=malloc(sizeof(*e)+len);if(!e)return;e->d=d;memcpy(e->path,mounts[d].target,len);
    pthread_t thread;put(&probes[d].busy,1);if(!spawn_thread(&thread,probe_entry,e,1)){put(&probes[d].busy,0);free(e);}
}
/* The table comes from the kernel's memory; sizes need the disks and are left to the probes. */
static void use_table(char*text){
    uint64_t mask=choose_mounts(text);
    for(unsigned d=0;d<DRIVES;d++){trees[d].present=(mask>>d)&1;if(trees[d].present&&!get(&probes[d].busy))start_probe(d);}
}
static void find_volumes(void){char*text=read_mounts();if(text)use_table(text);free(text);}
static void settle(void){}
static int push(int fd,uint64_t n){if(depth>=DEPTH){close(fd);return 0;}DIR*d=fdopendir(fd);if(!d){close(fd);return 0;}frames[depth++]=(Frame){d,n};return 1;}
static int start_path(Tree*t,const char*path){int fd=open(path,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);if(fd<0)return 0;struct stat s;if(fstat(fd,&s)){close(fd);return 0;}
#ifdef __linux__
    if(!mount_of(fd,"",AT_EMPTY_PATH,&mount_id)){close(fd);return 0;}
#endif
    volume=s.st_dev;if(add(t,0,path,1,0,0)==NONE){close(fd);return 0;}return push(fd,0);}
/* The path has to lead to the very mount that was listed; it may be gone or covered by now. */
static int start_root(Tree*t,unsigned d){
    if(!mounts[d].target||!start_path(t,mounts[d].target))return 0;
#ifdef __linux__
    if(mount_id!=mounts[d].id){close_frame(&frames[--depth]);return 0;}
#endif
    return 1;
}
static int next_entry(Tree*t){
    Frame*f=&frames[depth-1];errno=0;struct dirent*e=readdir(f->dir);if(!e){if(errno)skip(t,OTHER);return 0;}
    const char*name=e->d_name;if(!strcmp(name,".")||!strcmp(name,".."))return 1;
    struct stat s;int fd=dirfd(f->dir);if(fstatat(fd,name,&s,AT_SYMLINK_NOFOLLOW)){skip(t,errno==EACCES||errno==EPERM?DENIED:OTHER);return 1;}
    if(S_ISLNK(s.st_mode)){skip(t,LINK);return 1;}
    if(s.st_dev!=volume){skip(t,VOLUME);return 1;}
    if(!S_ISDIR(s.st_mode)&&!S_ISREG(s.st_mode)){skip(t,OTHER);return 1;}
#ifdef __linux__
    uint64_t m;if(!mount_of(fd,name,AT_SYMLINK_NOFOLLOW,&m)){skip(t,OTHER);return 1;}if(m!=mount_id){skip(t,VOLUME);return 1;}
#endif
    unsigned dir=S_ISDIR(s.st_mode);if(!dir&&s.st_nlink>1){int r=remember(t,s.st_ino);if(r<=0){if(!r)t->duplicates++;else skip(t,OTHER);return 1;}}
    uint64_t i=add(t,f->node,name,dir,dir?0:(uint64_t)s.st_size,dir?0:(uint64_t)s.st_blocks*512);if(i==NONE)return -1;
    if(!dir)return 1;
    int h=openat(fd,name,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);if(h<0){skip(t,errno==EACCES||errno==EPERM?DENIED:OTHER);return 1;}
    struct stat a;if(fstat(h,&a)||a.st_dev!=s.st_dev||a.st_ino!=s.st_ino){close(h);skip(t,OTHER);return 1;}
#ifdef __linux__
    if(!mount_of(h,"",AT_EMPTY_PATH,&m)||m!=mount_id){close(h);skip(t,VOLUME);return 1;}
#endif
    if(!push(h,i))skip(t,OTHER);
    return 1;
}
#endif
static void forget(unsigned d){clear_tree(&trees[d]);trees[d].status=0;}
static void publish(const Tree*t){put(&live_count,t->count);put(&live_skipped,t->skipped);put(&live_duplicates,t->duplicates);}
static unsigned job;
#ifdef BC_TEST
/* Test-only: a synthetic directory instead of a volume, and a place to hold the worker still. */
#ifdef _WIN32
static const wchar_t*test_path;
#else
static const char*test_path;
#endif
static shared hold;
static int open_job(Tree*t){
#ifdef _WIN32
    if(test_path)return open_root(t,test_path,"test");
#else
    if(test_path)return start_path(t,test_path);
#endif
    return start_root(t,job);
}
static void test_hold(uint64_t k){uint64_t h=get(&hold);while(h&&k>=h&&!get(&stop)){pause_ms();h=get(&hold);}}
#else
static int open_job(Tree*t){return start_root(t,job);}
#define test_hold(k) ((void)(k))
#endif
static void scan(void){
    Tree*t=&trees[job];unsigned result=DONE;
    clear_tree(t);measure(t,job);t->used_then=get(&t->used);
    if(!open_job(t)){clear_tree(t);result=FAILED;}
    for(uint64_t k=1;depth;k++){
        if(get(&stop)){result=CANCELLED;break;}
        int r=next_entry(t);if(r<0){result=FAILED;break;}
        if(!r){Frame*f=&frames[--depth];close_frame(f);finish_dir(t,f->node);}
        if(k%32==0)publish(t);
        test_hold(k);
    }
    /* A partial tree still has to add up. Nobody will look at an abandoned one. */
    int keep=get(&stop)!=ABANDON;
    while(depth){Frame*f=&frames[--depth];close_frame(f);if(keep)finish_dir(t,f->node);}
    if(keep)color_tree(t);
    free(t->seen);t->seen=NULL;t->seen_cap=t->seen_count=0;
    publish(t);put(&outcome,result);
}
#ifdef _WIN32
static unsigned __stdcall entry(void*unused){(void)unused;scan();return 0;}
static int spawn(void){worker=(HANDLE)_beginthreadex(NULL,0,entry,NULL,0,NULL);return worker!=NULL;}
static void join(void){WaitForSingleObject(worker,INFINITE);CloseHandle(worker);worker=NULL;}
#else
static void*entry(void*unused){(void)unused;scan();return NULL;}
/* Signals belong to the host's threads, never to these. */
static int spawn_thread(pthread_t*t,void*(*f)(void*),void*arg,int detached){
    sigset_t all,old;sigfillset(&all);if(pthread_sigmask(SIG_SETMASK,&all,&old))return 0;
    int r=pthread_create(t,NULL,f,arg);if(!r&&detached)pthread_detach(*t);
    pthread_sigmask(SIG_SETMASK,&old,NULL);return !r;
}
static int spawn(void){return spawn_thread(&worker,entry,NULL,0);}
static void join(void){pthread_join(worker,NULL);}
#endif
static int launch(unsigned d){
    if(active>=0)return 0;
    job=d;put(&stop,0);put(&outcome,0);put(&live_count,0);put(&live_skipped,0);put(&live_duplicates,0);
    active=(int)d;trees[d].status=RUNNING;
    if(spawn())return 1;
    active=-1;clear_tree(&trees[d]);trees[d].status=FAILED;return 0;
}
/* Look for volumes again. Returns at once; finished trees of volumes still there are kept. */
uint64_t bc_discover(void){if(active>=0)return 0;find_volumes();return 1;}
/* Bit sets: 0 volumes to show, 1 volumes that have not answered yet. 2 counts those without a slot. */
uint64_t bc_volumes(uint64_t what){
    if(what==2)return missed;
    if(what>2)return 0;
    settle();uint64_t mask=0;
    for(unsigned d=0;d<DRIVES;d++)if(what?get(&probes[d].busy)!=0:trees[d].present!=0)mask|=UINT64_C(1)<<d;
    return mask;
}
/* Returns at once; a slow or missing volume shows up as the outcome. One scan at a time. */
uint64_t bc_start(uint64_t d){if(d>=DRIVES||!trees[d].present)return 0;return (uint64_t)launch((unsigned)d);}
/* 1 while the worker runs. The first 0 hands the finished tree to the UI. */
uint64_t bc_poll(void){
    if(active<0)return 0;
    uint64_t result=get(&outcome);if(!result)return 1;
    join();trees[active].status=(unsigned)result;active=-1;return 0;
}
/* Only asks: the worker stops after the system call it is in, and bc_poll reports it. */
uint64_t bc_cancel(void){if(active>=0)put(&stop,KEEP_PARTIAL);return 0;}
/* For exit only. If a system call hangs, memory is left to the OS: freeing it here would pull it
 * from under the worker. Returns 1 in that case. */
uint64_t bc_dispose(void){
    if(active>=0){put(&stop,ABANDON);for(int i=0;i<1000&&!get(&outcome);i++)pause_ms();if(bc_poll())return 1;}
    for(int i=0;i<DRIVES;i++){clear_tree(&trees[i]);trees[i].status=0;}
    return 0;
}
uint64_t bc_info(uint64_t d,uint64_t field){if(d>=DRIVES)return 0;
#ifdef _WIN32
    if(field==6)return 1;
#endif
    Tree*t=&trees[d];int running=(int)d==active;
    switch(field){
        case 0:return t->status;
        case 1:return running?get(&live_count):t->count;
        case 2:return running?get(&live_skipped):t->skipped;
        case 3:return running?get(&live_duplicates):t->duplicates;
        case 4:return get(&t->used);
        case 5:return get(&t->total);
#ifndef _WIN32
        case 7:return mounts[d].shared;
#endif
        case 8:case 9:case 10:case 11:case 12:return running?0:t->reasons[field-8];
        case 13:return running?0:t->used_then;
        default:return 0;
    }
}
static const Node*visible(uint64_t d,uint64_t i){return d>=DRIVES||(int)d==active||i>=trees[d].count?NULL:&trees[d].nodes[i];}
/* The k-th child of a finished directory, largest first. */
uint64_t bc_child(uint64_t d,uint64_t i,uint64_t k){const Node*n=visible(d,i);return n&&k<n->items?trees[d].order[n->first+k]:NONE;}
uint64_t bc_node(uint64_t d,uint64_t i,uint64_t field){
    const Node*n=visible(d,i);if(!n)return NONE;
    switch(field){
        case 0:return n->parent;
        case 1:return bc_child(d,i,0);
        case 2:return i?bc_child(d,n->parent,n->next-trees[d].nodes[n->parent].first+1):NONE;
        case 3:return n->size;
        case 4:return n->allocated;
        case 5:return n->hue;
        case 6:return n->dir;
        case 7:return n->items;
        default:return NONE;
    }
}
static uint64_t copy_text(const char*s,uint8_t*out,uint64_t cap){if(!out||!s)return 0;size_t len=strlen(s);if(len>cap)len=(size_t)cap;memcpy(out,s,len);return len;}
uint64_t bc_name(uint64_t d,uint64_t i,uint8_t*out,uint64_t cap){const Node*n=visible(d,i);return n?copy_text(n->name,out,cap):0;}
uint64_t bc_volume(uint64_t d,uint8_t*out,uint64_t cap){
    if(d>=DRIVES||(!trees[d].present&&!get(&probes[d].busy)))return 0;
#ifdef _WIN32
    char label[3]={(char)('A'+d),':',0};return copy_text(label,out,cap);
#else
    return copy_text(mounts[d].target,out,cap);
#endif
}
#if defined(BC_TEST) && defined(_WIN32)
uint64_t bc_test_start(const wchar_t*path){if(active>=0)return 0;test_path=path;return (uint64_t)launch(0);}
#elif defined(BC_TEST)
uint64_t bc_test_start(const char*path){if(active>=0)return 0;test_path=path;return (uint64_t)launch(0);}
/* The same choice of volumes from a given table. */
uint64_t bc_test_mounts(char*text){if(active>=0)return 0;use_table(text);return bc_volumes(0);}
/* The worker waits after this many entries until released with zero or stopped. */
uint64_t bc_test_hold(uint64_t entries){put(&hold,entries);return 0;}
#endif
