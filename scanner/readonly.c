/* Read-only metadata backend. No user file contents, no writes, no path input in public ABI.
 * UI calls are serialized. DFS yields after each batch; directory handles remain pinned.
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
#else
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>
#include <errno.h>
#endif
#define NONE UINT64_MAX
#define DRIVES 26
#define DEPTH 512
typedef struct { uint64_t parent,first,next,size,allocated,hue; char *name; unsigned dir; } Node;
typedef struct { Node *nodes; size_t count,cap; uint64_t *seen; size_t seen_cap,seen_count; uint64_t skipped,duplicates,total,used; unsigned present,status; } Tree;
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
static int active=-1;
static uint64_t sat(uint64_t a,uint64_t b){return UINT64_MAX-a<b?UINT64_MAX:a+b;}
static void clear_tree(Tree *t){for(size_t i=0;i<t->count;i++)free(t->nodes[i].name);free(t->nodes);free(t->seen);t->nodes=NULL;t->seen=NULL;t->count=t->cap=t->seen_cap=t->seen_count=0;t->skipped=t->duplicates=0;t->status=0;}
static uint64_t add(Tree *t,uint64_t p,const char *name,unsigned dir,uint64_t size,uint64_t allocated){
    if(t->count==t->cap){size_t nc=t->cap?t->cap*2:256;if(nc<t->cap||nc>SIZE_MAX/sizeof(Node))return NONE;Node *v=realloc(t->nodes,nc*sizeof(Node));if(!v)return NONE;t->nodes=v;t->cap=nc;}
    size_t len=strlen(name)+1;char *copy=malloc(len);if(!copy)return NONE;memcpy(copy,name,len);
    uint64_t i=t->count++;Node n={p,NONE,NONE,size,allocated,i%6,copy,dir};
    if(p!=i){n.next=t->nodes[p].first;t->nodes[p].first=i;n.hue=p==0?i%6:t->nodes[p].hue;}t->nodes[i]=n;return i;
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
static int compare(const void*a,const void*b){uint64_t x=*(const uint64_t*)a,y=*(const uint64_t*)b;uint64_t sx=sorting->nodes[x].size,sy=sorting->nodes[y].size;if(sx!=sy)return sx>sy?-1:1;return strcmp(sorting->nodes[x].name,sorting->nodes[y].name);}
static void finish_dir(Tree*t,uint64_t n){
    Node *p=&t->nodes[n];size_t count=0;for(uint64_t i=p->first;i!=NONE;i=t->nodes[i].next){p->size=sat(p->size,t->nodes[i].size);p->allocated=sat(p->allocated,t->nodes[i].allocated);count++;}
    if(count>1&&count<=SIZE_MAX/sizeof(uint64_t)){uint64_t *ids=malloc(count*sizeof(*ids));if(ids){size_t j=0;for(uint64_t i=p->first;i!=NONE;i=t->nodes[i].next)ids[j++]=i;sorting=t;qsort(ids,count,sizeof(*ids),compare);p->first=ids[0];for(j=0;j<count;j++)t->nodes[ids[j]].next=j+1<count?ids[j+1]:NONE;free(ids);}else t->skipped++;}
}
static void end_scan(unsigned status){if(active<0)return;Tree*t=&trees[active];while(depth){Frame*f=&frames[--depth];close_frame(f);finish_dir(t,f->node);}free(t->seen);t->seen=NULL;t->seen_cap=t->seen_count=0;t->status=status;active=-1;}
uint64_t bc_cancel(void){if(active>=0)end_scan(3);return 0;}
uint64_t bc_dispose(void){bc_cancel();for(int i=0;i<DRIVES;i++)clear_tree(&trees[i]);return 0;}
#ifdef _WIN32
static void root_path(unsigned d,wchar_t*p){p[0]=(wchar_t)('A'+d);p[1]=L':';p[2]=L'\\';p[3]=0;}
static int safe_attrs(DWORD a){return !(a&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_OFFLINE|0x00040000u|0x00400000u));}
static int push(HANDLE h,uint64_t n){if(depth>=DEPTH){CloseHandle(h);return 0;}unsigned char*b=malloc(65536);if(!b){CloseHandle(h);return 0;}frames[depth++]=(Frame){h,b,NULL,n,1};return 1;}
static HANDLE child_handle(Frame*f,FILE_ID_BOTH_DIR_INFO*e){
    if(!nt_open||!e->FileNameLength||e->FileNameLength>USHRT_MAX)return INVALID_HANDLE_VALUE;
    UNICODE_STRING name={ (USHORT)e->FileNameLength,(USHORT)e->FileNameLength,e->FileName };
    OBJECT_ATTRIBUTES oa={sizeof(oa),f->h,&name,0x40,NULL,NULL};IO_STATUS_BLOCK ios;HANDLE h=NULL;
    /* FILE_OPEN; FILE_DIRECTORY_FILE | FILE_SYNCHRONOUS_IO_NONALERT | FILE_OPEN_REPARSE_POINT */
    NTSTATUS s=nt_open(&h,FILE_LIST_DIRECTORY|FILE_READ_ATTRIBUTES|SYNCHRONIZE,&oa,&ios,NULL,0,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,1,0x00200021,NULL,0);
    if(s<0)return INVALID_HANDLE_VALUE;
    BY_HANDLE_FILE_INFORMATION info;
    if(!GetFileInformationByHandle(h,&info)||!safe_attrs(info.dwFileAttributes)||!(info.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)||info.dwVolumeSerialNumber!=volume||(((uint64_t)info.nFileIndexHigh<<32)|info.nFileIndexLow)!=(uint64_t)e->FileId.QuadPart){CloseHandle(h);return INVALID_HANDLE_VALUE;}return h;
}
uint64_t bc_discover(void){DWORD mask=GetLogicalDrives();uint64_t result=0;for(unsigned i=0;i<DRIVES;i++){wchar_t path[4];root_path(i,path);Tree*t=&trees[i];t->present=0;if(!(mask&(1u<<i)))continue;UINT type=GetDriveTypeW(path);t->present=type==DRIVE_FIXED||type==DRIVE_REMOVABLE;if(t->present){ULARGE_INTEGER free,total;result|=UINT64_C(1)<<i;t->total=t->used=0;if(GetDiskFreeSpaceExW(path,NULL,&total,&free)){t->total=total.QuadPart;t->used=total.QuadPart>=free.QuadPart?total.QuadPart-free.QuadPart:0;}}}return result;}
static int start_root(Tree*t,unsigned d){wchar_t path[4],fs[32];root_path(d,path);
    nt_open=(NtOpenFn)(void*)GetProcAddress(GetModuleHandleW(L"ntdll.dll"),"NtCreateFile");if(!nt_open)return 0;
    HANDLE h=CreateFileW(path,FILE_LIST_DIRECTORY|FILE_READ_ATTRIBUTES|SYNCHRONIZE,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,NULL,OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS|FILE_FLAG_OPEN_REPARSE_POINT,NULL);if(h==INVALID_HANDLE_VALUE)return 0;
    BY_HANDLE_FILE_INFORMATION info;if(!GetVolumeInformationByHandleW(h,NULL,0,NULL,NULL,NULL,fs,32)||wcscmp(fs,L"NTFS")||!GetFileInformationByHandle(h,&info)||!safe_attrs(info.dwFileAttributes)||!(info.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)){CloseHandle(h);return 0;}volume=info.dwVolumeSerialNumber;
    char label[4]={(char)('A'+d),':','\\',0};if(add(t,0,label,1,0,0)==NONE){CloseHandle(h);return 0;}return push(h,0);
}
static int next_entry(Tree*t){
    Frame*f=&frames[depth-1];
    if(!f->entry){if(!GetFileInformationByHandleEx(f->h,f->restart?FileIdBothDirectoryRestartInfo:FileIdBothDirectoryInfo,f->buf,65536)){if(GetLastError()!=ERROR_NO_MORE_FILES)t->skipped++;return 0;}f->restart=0;f->entry=(FILE_ID_BOTH_DIR_INFO*)f->buf;}
    FILE_ID_BOTH_DIR_INFO*e=f->entry;size_t off=(unsigned char*)e-f->buf;size_t hdr=offsetof(FILE_ID_BOTH_DIR_INFO,FileName);
    if(off>65536-hdr||e->FileNameLength>65536-off-hdr||!e->FileNameLength||e->FileNameLength%2){t->skipped++;return 0;}
    if(e->NextEntryOffset){if(e->NextEntryOffset<hdr+e->FileNameLength||e->NextEntryOffset>65536-off-hdr||e->NextEntryOffset%8){t->skipped++;return 0;}f->entry=(FILE_ID_BOTH_DIR_INFO*)((unsigned char*)e+e->NextEntryOffset);}else f->entry=NULL;
    int len=(int)e->FileNameLength/2;if((len==1&&e->FileName[0]==L'.')||(len==2&&e->FileName[0]==L'.'&&e->FileName[1]==L'.'))return 1;
    if(!safe_attrs(e->FileAttributes)){t->skipped++;return 1;}
    for(int i=0;i<len;i++)if(e->FileName[i]==L'\\'||e->FileName[i]==L'/'||e->FileName[i]==L':'||!e->FileName[i]){t->skipped++;return 1;}
    char name[1024];int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,e->FileName,len,name,sizeof(name)-1,NULL,NULL);if(n<=0){t->skipped++;return 1;}name[n]=0;
    unsigned dir=(e->FileAttributes&FILE_ATTRIBUTE_DIRECTORY)!=0;
    if(e->EndOfFile.QuadPart<0||e->AllocationSize.QuadPart<0){t->skipped++;return 1;}
    if(!dir){int r=remember(t,(uint64_t)e->FileId.QuadPart);if(r<=0){if(!r)t->duplicates++;else t->skipped++;return 1;}}
    uint64_t i=add(t,f->node,name,dir,dir?0:(uint64_t)e->EndOfFile.QuadPart,dir?0:(uint64_t)e->AllocationSize.QuadPart);if(i==NONE)return -1;
    if(dir){HANDLE h=child_handle(f,e);if(h==INVALID_HANDLE_VALUE||!push(h,i))t->skipped++;}return 1;
}
#else
uint64_t bc_discover(void){struct statvfs s;Tree*t=&trees[0];t->present=1;if(!statvfs("/",&s)){t->total=(uint64_t)s.f_blocks*s.f_frsize;t->used=(uint64_t)(s.f_blocks-s.f_bfree)*s.f_frsize;}return 1;}
static int push(int fd,uint64_t n){if(depth>=DEPTH){close(fd);return 0;}DIR*d=fdopendir(fd);if(!d){close(fd);return 0;}frames[depth++]=(Frame){d,n};return 1;}
static int start_path(Tree*t,const char*path){int fd=open(path,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);if(fd<0)return 0;struct stat s;if(fstat(fd,&s)){close(fd);return 0;}
#ifdef __linux__
    if(!mount_of(fd,"",AT_EMPTY_PATH,&mount_id)){close(fd);return 0;}
#endif
    volume=s.st_dev;if(add(t,0,path,1,0,0)==NONE){close(fd);return 0;}return push(fd,0);}
static int start_root(Tree*t,unsigned d){return d==0&&start_path(t,"/");}
static int next_entry(Tree*t){Frame*f=&frames[depth-1];errno=0;struct dirent*e=readdir(f->dir);if(!e){if(errno)t->skipped++;return 0;}const char*name=e->d_name;if(!strcmp(name,".")||!strcmp(name,".."))return 1;struct stat s;int fd=dirfd(f->dir);if(fstatat(fd,name,&s,AT_SYMLINK_NOFOLLOW)||s.st_dev!=volume||(!S_ISDIR(s.st_mode)&&!S_ISREG(s.st_mode))){t->skipped++;return 1;}
#ifdef __linux__
    uint64_t m;if(!mount_of(fd,name,AT_SYMLINK_NOFOLLOW,&m)||m!=mount_id){t->skipped++;return 1;}
#endif
    unsigned dir=S_ISDIR(s.st_mode);if(!dir&&s.st_nlink>1){int r=remember(t,s.st_ino);if(r<=0){if(!r)t->duplicates++;else t->skipped++;return 1;}}
    uint64_t i=add(t,f->node,name,dir,dir?0:(uint64_t)s.st_size,dir?0:(uint64_t)s.st_blocks*512);if(i==NONE)return -1;
    if(dir){int h=openat(fd,name,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);struct stat a;if(h<0){t->skipped++;return 1;}if(fstat(h,&a)||a.st_dev!=s.st_dev||a.st_ino!=s.st_ino){close(h);t->skipped++;return 1;}
#ifdef __linux__
        if(!mount_of(h,"",AT_EMPTY_PATH,&m)||m!=mount_id){close(h);t->skipped++;return 1;}
#endif
        if(!push(h,i))t->skipped++;}return 1;}
#endif
uint64_t bc_start(uint64_t d){if(d>=DRIVES||!trees[d].present)return 0;bc_cancel();Tree*t=&trees[d];clear_tree(t);if(!start_root(t,(unsigned)d)){clear_tree(t);t->status=4;return 0;}active=(int)d;t->status=1;return 1;}
uint64_t bc_step(void){if(active<0)return 0;Tree*t=&trees[active];for(int k=0;k<256&&depth;k++){int r=next_entry(t);if(r<0){end_scan(4);return 0;}if(!r){Frame*f=&frames[--depth];close_frame(f);finish_dir(t,f->node);}}if(!depth){end_scan(2);return 0;}return 1;}
uint64_t bc_info(uint64_t d,uint64_t field){if(d>=DRIVES)return 0;
#ifdef _WIN32
    if(field==6)return 1;
#endif
    Tree*t=&trees[d];switch(field){case 0:return t->status;case 1:return t->count;case 2:return t->skipped;case 3:return t->duplicates;case 4:return t->used;case 5:return t->total;default:return 0;}}
uint64_t bc_node(uint64_t d,uint64_t i,uint64_t field){if(d>=DRIVES||i>=trees[d].count)return NONE;Node*n=&trees[d].nodes[i];switch(field){case 0:return n->parent;case 1:return n->first;case 2:return n->next;case 3:return n->size;case 4:return n->allocated;case 5:return n->hue;case 6:return n->dir;default:return NONE;}}
uint64_t bc_name(uint64_t d,uint64_t i,uint8_t*out,uint64_t cap){if(!out||d>=DRIVES||i>=trees[d].count)return 0;const char*s=trees[d].nodes[i].name;size_t n=strlen(s);if(n>cap)n=(size_t)cap;memcpy(out,s,n);return n;}
#if defined(BC_TEST) && !defined(_WIN32)
/* Test-only injection for a synthetic directory; never compiled into BloodCell. */
uint64_t bc_test_start(const char*path){bc_cancel();Tree*t=&trees[0];clear_tree(t);if(!start_path(t,path)){clear_tree(t);t->status=4;return 0;}active=0;t->status=1;return 1;}
#endif
