/* Does a scan make a cloud client download anything? Windows only; run tests\fake-cloud.cmd.
 *
 * This program plays the cloud client: it registers a folder of its own in %TEMP% with the Cloud
 * Files API, the one OneDrive uses, fills it with placeholders and counts every request to fetch
 * a file or to list a folder. A second process runs the scanner over that folder. Then, as a
 * control, a third one opens a file and a folder on purpose: if the counters miss that, the zeros
 * before it prove nothing.
 *
 * No network and no real cloud. Everything is written to one new folder in %TEMP%, and only
 * what this run has created is removed.
 */
#define BC_TEST
#include "../scanner/readonly.c"
#include <stdio.h>
#ifndef _WIN32
#error "The Cloud Files API exists only on Windows"
#endif

/* The part of cfapi.h needed here, so that any SDK will do. Layouts: Microsoft's windows-sys. */
typedef struct { LONGLONG internal; } Key;
typedef struct { DWORD size,pid; LPCWSTR image,package,application,command; DWORD session; } ProcessInfo;
typedef struct {
    DWORD size; Key connection; void*context; LPCWSTR volume_guid,volume_dos; DWORD serial;
    LARGE_INTEGER root_id; const void*root_identity; DWORD root_identity_length;
    LARGE_INTEGER file_id,file_size; const void*identity; DWORD identity_length; LPCWSTR path;
    LARGE_INTEGER transfer; UCHAR priority; void*correlation; ProcessInfo*process; LARGE_INTEGER request;
} CallbackInfo;
typedef struct { DWORD size; union { struct { DWORD flags; LARGE_INTEGER offset,length; } data; LONGLONG room[12]; } u; } CallbackParameters;
typedef void (CALLBACK*Callback)(const CallbackInfo*,const CallbackParameters*);
typedef struct { DWORD type; Callback run; } Registration;
typedef struct { DWORD size; LPCWSTR name,version; const void*root_identity; DWORD root_identity_length; const void*identity; DWORD identity_length; GUID provider; } SyncRoot;
typedef struct { DWORD size; USHORT hydration,hydration_modifier,population,population_modifier; DWORD in_sync,hard_links,management; } Policies;
typedef struct { LPCWSTR name; FILE_BASIC_INFO basic; LARGE_INTEGER size; const void*identity; DWORD identity_length,flags; HRESULT result; USN usn; } Placeholder;
typedef struct { DWORD size,type; Key connection; LARGE_INTEGER transfer; const void*correlation,*status; LARGE_INTEGER request; } Operation;
typedef struct { DWORD size; union {
    struct { DWORD flags; LONG status; const void*buffer; LARGE_INTEGER offset,length; } data;
    struct { DWORD flags; LONG status; LARGE_INTEGER total; Placeholder*list; DWORD count,processed; } list;
} u; } OperationParameters;
_Static_assert(sizeof(void*)==8,"build for x64");
_Static_assert(sizeof(CallbackInfo)==152&&offsetof(CallbackInfo,transfer)==112&&offsetof(CallbackInfo,process)==136,"CF_CALLBACK_INFO");
_Static_assert(sizeof(SyncRoot)==72&&sizeof(Policies)==24&&sizeof(Placeholder)==88&&sizeof(Operation)==48,"registration, policies, placeholder, operation");
_Static_assert(offsetof(CallbackParameters,u)==8&&offsetof(OperationParameters,u)==8,"parameters");
enum { FETCH_DATA=0, FETCH_LIST=3, NO_CALLBACK=-1, TRANSFER_DATA=0, TRANSFER_LIST=4 };
enum { LISTED=1, IN_SYNC=2 };           /* CF_PLACEHOLDER_CREATE_FLAG_ */
#define CLOUD_FAILED ((LONG)0xC000CF0E) /* any other failure is replaced by a general one as well */

static HRESULT (WINAPI*Register)(LPCWSTR,const SyncRoot*,const Policies*,DWORD);
static HRESULT (WINAPI*Unregister)(LPCWSTR);
static HRESULT (WINAPI*Connect)(LPCWSTR,const Registration*,const void*,DWORD,Key*);
static HRESULT (WINAPI*Disconnect)(Key);
static HRESULT (WINAPI*Create)(LPCWSTR,Placeholder*,DWORD,DWORD,DWORD*);
static HRESULT (WINAPI*Convert)(HANDLE,const void*,DWORD,DWORD,USN*,OVERLAPPED*);
static HRESULT (WINAPI*Execute)(const Operation*,OperationParameters*);
static int load(void){
    HMODULE m=LoadLibraryExW(L"cldapi.dll",NULL,LOAD_LIBRARY_SEARCH_SYSTEM32);if(!m)return 0;
#define GET(f,name) if(!(*(FARPROC*)(void*)&f=GetProcAddress(m,name)))return 0
    GET(Register,"CfRegisterSyncRoot");GET(Unregister,"CfUnregisterSyncRoot");GET(Connect,"CfConnectSyncRoot");
    GET(Disconnect,"CfDisconnectSyncRoot");GET(Create,"CfCreatePlaceholders");GET(Convert,"CfConvertToPlaceholder");GET(Execute,"CfExecute");
#undef GET
    return 1;
}

/* Requests from the process under test, or from an unknown one; and from anybody else. */
static shared tested,data_asked,lists_asked,others_asked,answers_failed;
static void count(const CallbackInfo*i,shared*mine){
    uint64_t pid=i->process?i->process->pid:0;shared*to=!pid||pid==get(&tested)?mine:&others_asked;
    InterlockedIncrement64(to);
    if(to==&others_asked&&i->process->image)fprintf(stderr,"  (another program asked, process %lu: %ls)\n",(unsigned long)pid,i->process->image);
}
static Operation reply(const CallbackInfo*i,DWORD type){Operation o={.size=sizeof(o),.type=type,.connection=i->connection,.transfer=i->transfer,.request=i->request};return o;}
/* The fake cloud has no contents: a reader gets an error, but the request has been counted. */
static void CALLBACK fetch_data(const CallbackInfo*i,const CallbackParameters*p){
    count(i,&data_asked);Operation o=reply(i,TRANSFER_DATA);OperationParameters a={0};
    a.size=(DWORD)(offsetof(OperationParameters,u)+sizeof(a.u.data));a.u.data.status=CLOUD_FAILED;a.u.data.offset=p->u.data.offset;a.u.data.length=p->u.data.length;
    if(FAILED(Execute(&o,&a)))InterlockedIncrement64(&answers_failed);
}
/* An empty but complete listing. */
static void CALLBACK fetch_list(const CallbackInfo*i,const CallbackParameters*p){
    (void)p;count(i,&lists_asked);Operation o=reply(i,TRANSFER_LIST);OperationParameters a={0};
    a.size=(DWORD)(offsetof(OperationParameters,u)+sizeof(a.u.list));a.u.list.flags=2; /* the listing is complete */
    if(FAILED(Execute(&o,&a)))InterlockedIncrement64(&answers_failed);
}

static wchar_t base[MAX_PATH+64],path[MAX_PATH+128];static char tag[40];
static const wchar_t*at(const wchar_t*name){swprintf(path,MAX_PATH+128,L"%ls%ls",base,name);return path;}
/* The folder of this run is named after its tag; the tag may come from the command line. */
static int locate(const char*t){
    size_t len=strlen(t);if(!len||len>=sizeof(tag)||strspn(t,"0123456789abcdef-")!=len)return 0;
    memcpy(tag,t,len+1);
    wchar_t temp[MAX_PATH+1],end[80];DWORD n=GetTempPathW(MAX_PATH+1,temp);if(!n||n>MAX_PATH)return 0;
    n=GetLongPathNameW(temp,base,MAX_PATH+1);if(!n||n>MAX_PATH-80)return 0;
    if(base[n-1]!=L'\\')wcscat(base,L"\\");
    swprintf(end,80,L"BloodCell-fake-cloud-%hs",tag);wcscat(base,end);return 1;
}
#define ROOT L"\\cloud"

/* Everything created here, in order, with its number on the volume. Cleaning up goes by the number,
   not by the name: whatever is not ours, or was put in place of ours, is left alone. */
typedef struct { const wchar_t*name; DWORD serial,high,low; } Made;
static Made made[8];static unsigned made_count;
static int identify(HANDLE h,Made*m){
    BY_HANDLE_FILE_INFORMATION i;if(!GetFileInformationByHandle(h,&i))return 0;
    m->serial=i.dwVolumeSerialNumber;m->high=i.nFileIndexHigh;m->low=i.nFileIndexLow;return 1;
}
/* The entry itself, never what it may point to, and without reading it. */
static HANDLE open_entry(const wchar_t*name,DWORD access){return CreateFileW(at(name),access|FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,NULL,OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS|FILE_FLAG_OPEN_REPARSE_POINT,NULL);}
static int record(const wchar_t*name){
    Made m={.name=name};HANDLE h=open_entry(name,0);if(h==INVALID_HANDLE_VALUE)return 0;
    int ok=made_count<8&&identify(h,&m);CloseHandle(h);if(ok)made[made_count++]=m;return ok;
}
/* A folder goes only when it is empty. */
static int remove_entry(const Made*m){
    Made now={0};HANDLE h=open_entry(m->name,DELETE);if(h==INVALID_HANDLE_VALUE)return 0;
    FILE_DISPOSITION_INFO gone={TRUE};
    int ok=identify(h,&now)&&now.serial==m->serial&&now.high==m->high&&now.low==m->low&&SetFileInformationByHandle(h,FileDispositionInfo,&gone,sizeof(gone));
    CloseHandle(h);return ok;
}
/* Children first. Entries that will not go stay on the list. */
static void remove_down_to(unsigned first){
    unsigned kept=first;for(unsigned i=made_count;i-->first;)if(remove_entry(&made[i]))made[i].name=NULL;
    for(unsigned i=first;i<made_count;i++)if(made[i].name)made[kept++]=made[i];
    made_count=kept;
}
static int make_folder(const wchar_t*name){return CreateDirectoryW(at(name),NULL)&&record(name);}
/* CreateDirectory refuses a name that is taken, by a link too, so the folder is new and ours. */
static int make_base(void){
    for(int i=0;i<20;i++){
        LARGE_INTEGER t;char name[40];QueryPerformanceCounter(&t);
        snprintf(name,sizeof(name),"%lx-%llx",(unsigned long)GetCurrentProcessId(),(unsigned long long)t.QuadPart);
        if(!locate(name))return 0;
        if(make_folder(L""))return 1;
        if(GetLastError()!=ERROR_ALREADY_EXISTS)return 0;
    }
    return 0;
}
static HANDLE new_file(const wchar_t*name,DWORD size){
    static const char block[4096]={'x'};HANDLE h=CreateFileW(at(name),GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_DELETE,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);
    Made m={.name=name};if(h!=INVALID_HANDLE_VALUE&&identify(h,&m))made[made_count++]=m;
    for(DWORD left=size,n;h!=INVALID_HANDLE_VALUE&&left;left-=n)
        if(!WriteFile(h,block,left<sizeof(block)?left:(DWORD)sizeof(block),&n,NULL)||!n){CloseHandle(h);return INVALID_HANDLE_VALUE;}
    return h;
}
static HRESULT last(void){return HRESULT_FROM_WIN32(GetLastError());}
static HRESULT placeholder(const wchar_t*folder,const wchar_t*name,const wchar_t*full,LONGLONG size,DWORD attributes,DWORD flags){
    FILETIME now;GetSystemTimeAsFileTime(&now);LARGE_INTEGER t;t.LowPart=now.dwLowDateTime;t.HighPart=(LONG)now.dwHighDateTime;
    Placeholder p={.name=name,.identity="id",.identity_length=2,.flags=flags|IN_SYNC};DWORD done=0;
    p.basic.CreationTime=p.basic.LastAccessTime=p.basic.LastWriteTime=p.basic.ChangeTime=t;p.basic.FileAttributes=attributes;p.size.QuadPart=size;
    HRESULT r=Create(at(folder),&p,1,0,&done);if(SUCCEEDED(r))r=p.result;
    return FAILED(r)||record(full)?r:last();
}
static int failed(const char*what,HRESULT r){printf("ERROR: %s failed, code 0x%08lx.\n",what,(unsigned long)r);return 1;}

/* What Windows says about the entries of a folder; the scanner decides by exactly this. */
static void show(const wchar_t*folder){
    WIN32_FIND_DATAW f;wchar_t mask[64];swprintf(mask,64,L"%ls\\*",folder);HANDLE h=FindFirstFileW(at(mask),&f);if(h==INVALID_HANDLE_VALUE)return;
    do if(wcscmp(f.cFileName,L".")&&wcscmp(f.cFileName,L".."))
        printf("  %-14ls attributes %08lx  tag %08lx\n",f.cFileName,(unsigned long)f.dwFileAttributes,(unsigned long)(f.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT?f.dwReserved0:0));
    while(FindNextFileW(h,&f));
    FindClose(h);
}

/* --- the process under test --- */
static uint64_t find(uint64_t dir,const char*name){
    for(uint64_t c=dir==NONE?NONE:bc_node(0,dir,1);c!=NONE;c=bc_node(0,c,2)){char n[64]={0};bc_name(0,c,(uint8_t*)n,63);if(!strcmp(n,name))return c;}
    return NONE;
}
static int bad;
static void expect(int ok,const char*what){printf("  %s %s\n",ok?"ok  ":"FAIL",what);if(!ok)bad=1;}
static int scan_child(void){
    if(!bc_test_start(base))return failed("starting the scan",E_FAIL);
    while(bc_poll())pause_ms();
    uint64_t cloud=find(0,"cloud"),filled=find(cloud,"filled"),n;
    expect(bc_info(0,0)==DONE,"the scan finished");
    n=find(0,"plain.bin");expect(n!=NONE&&bc_node(0,n,4)>=5000,"an ordinary file is counted");
    n=find(cloud,"local.bin");expect(n!=NONE&&bc_node(0,n,4)>=200000,"a cloud file kept on this disk counts in full");
    n=find(cloud,"online.bin");expect(n!=NONE&&bc_node(0,n,3)==1000000&&bc_node(0,n,4)<65536,"a cloud-only file is shown and takes no space");
    n=find(filled,"inner.bin");expect(n!=NONE&&bc_node(0,n,3)==3000000&&bc_node(0,n,4)<65536,"a listed cloud folder is opened");
    expect(find(cloud,"unlisted")==NONE&&bc_info(0,8+CLOUD)==1,"a folder that is still in the cloud is skipped as such");
    printf("  objects %llu, skipped %llu, of them cloud %llu\n",(unsigned long long)bc_info(0,1),(unsigned long long)bc_info(0,2),(unsigned long long)bc_info(0,8+CLOUD));
    bc_dispose();return bad;
}
static int control_child(void){
    char byte;DWORD n;WIN32_FIND_DATAW f;
    HANDLE h=CreateFileW(at(ROOT L"\\online.bin"),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,NULL,OPEN_EXISTING,0,NULL);
    if(h!=INVALID_HANDLE_VALUE){(void)!ReadFile(h,&byte,1,&n,NULL);CloseHandle(h);}
    h=FindFirstFileW(at(ROOT L"\\unlisted\\*"),&f);if(h!=INVALID_HANDLE_VALUE){while(FindNextFileW(h,&f)){}FindClose(h);}
    return 0;
}

/* --- the fake cloud --- */
static volatile LONG cancelled;
/* Ctrl+C also ends the second process; this one stays to clean up. */
static BOOL WINAPI on_break(DWORD e){(void)e;InterlockedExchange(&cancelled,1);return TRUE;}
static int run(const wchar_t*mode){
    wchar_t exe[MAX_PATH*2],line[MAX_PATH*2+80];DWORD n=GetModuleFileNameW(NULL,exe,MAX_PATH*2),code=1;if(!n||n>=MAX_PATH*2)return 1;
    swprintf(line,MAX_PATH*2+80,L"\"%ls\" %ls %hs",exe,mode,tag);STARTUPINFOW s={.cb=sizeof(s)};PROCESS_INFORMATION p;
    fflush(stdout);put(&data_asked,0);put(&lists_asked,0);
    /* Suspended until its number is known to the counters. */
    if(!CreateProcessW(exe,line,NULL,NULL,TRUE,CREATE_SUSPENDED,NULL,NULL,&s,&p))return failed("starting a second process",last());
    put(&tested,p.dwProcessId);ResumeThread(p.hThread);
    if(WaitForSingleObject(p.hProcess,90000)!=WAIT_OBJECT_0){printf("ERROR: no answer within 90 s.\n");TerminateProcess(p.hProcess,1);WaitForSingleObject(p.hProcess,5000);}
    GetExitCodeProcess(p.hProcess,&code);CloseHandle(p.hThread);CloseHandle(p.hProcess);
    Sleep(500); /* a late request still counts */
    return (int)code;
}
static int prepare(Key*key,int*registered){
    static const Registration calls[]={{FETCH_DATA,fetch_data},{FETCH_LIST,fetch_list},{(DWORD)NO_CALLBACK,NULL}};
    static const GUID id={0x6b1f0d52,0x2c0e,0x4b5e,{0x9d,0x3a,0x51,0x0c,0xe1,0x1b,0x7a,0x44}};
    SyncRoot root={.size=sizeof(root),.name=L"BloodCell fake cloud",.version=L"1",.root_identity="root",.root_identity_length=4,.provider=id};
    /* Files are fetched when read, folders are listed when opened: the greediest settings. */
    Policies rules={.size=sizeof(rules),.hydration=2,.population=2};
    HRESULT r;HANDLE h;
    if(!make_base()||!make_folder(ROOT))return failed("creating the folder",last());
    h=new_file(L"\\plain.bin",5000);if(h==INVALID_HANDLE_VALUE)return failed("creating plain.bin",last());
    CloseHandle(h);
    r=Register(at(ROOT),&root,&rules,2|4);if(FAILED(r))return failed("CfRegisterSyncRoot",r); /* the top folder itself is already listed */
    *registered=1;
    r=Connect(at(ROOT),calls,NULL,2,key);if(FAILED(r))return failed("CfConnectSyncRoot",r);    /* with the asking process */
    r=placeholder(ROOT,L"online.bin",ROOT L"\\online.bin",1000000,FILE_ATTRIBUTE_NORMAL,0);if(FAILED(r))return failed("creating online.bin",r);
    r=placeholder(ROOT,L"unlisted",ROOT L"\\unlisted",0,FILE_ATTRIBUTE_DIRECTORY,0);if(FAILED(r))return failed("creating unlisted",r);
    r=placeholder(ROOT,L"filled",ROOT L"\\filled",0,FILE_ATTRIBUTE_DIRECTORY,LISTED);if(FAILED(r))return failed("creating filled",r);
    r=placeholder(ROOT L"\\filled",L"inner.bin",ROOT L"\\filled\\inner.bin",3000000,FILE_ATTRIBUTE_NORMAL,0);if(FAILED(r))return failed("creating inner.bin",r);
    h=new_file(ROOT L"\\local.bin",200000);if(h==INVALID_HANDLE_VALUE)return failed("creating local.bin",last());
    r=Convert(h,"id",2,1,NULL,NULL);CloseHandle(h);if(FAILED(r))return failed("CfConvertToPlaceholder",r);
    return 0;
}
int main(int argc,char**argv){
    SetErrorMode(SEM_FAILCRITICALERRORS);
    if(argc==3&&(!strcmp(argv[1],"scan")||!strcmp(argv[1],"control"))){
        if(!locate(argv[2]))return 64;
        return strcmp(argv[1],"scan")?control_child():scan_child();
    }
    if(argc!=1){printf("This test takes no arguments.\n");return 64;}
    if(!load()){printf("ERROR: this Windows has no Cloud Files API (Windows 10 1709 or newer is needed).\n");return 2;}
    SetConsoleCtrlHandler(on_break,TRUE);
    Key key={0};int verdict=2,registered=0;
    if(!prepare(&key,&registered)){
        expose_placeholders();
        printf("Fake cloud in %%TEMP%%\\BloodCell-fake-cloud-%s:\n",tag);show(ROOT);show(ROOT L"\\filled");
        printf("Scan:\n");int wrong=run(L"scan");uint64_t data=get(&data_asked),lists=get(&lists_asked);
        printf("  requested during the scan: file contents %llu, folder listings %llu\n",(unsigned long long)data,(unsigned long long)lists);
        printf("Control, opening the same things on purpose:\n");run(L"control");uint64_t d=get(&data_asked),l=get(&lists_asked);
        printf("  requested: file contents %llu, folder listings %llu\n",(unsigned long long)d,(unsigned long long)l);
        if(get(&others_asked))printf("Requests from other programs, not counted above: %llu\n",(unsigned long long)get(&others_asked));
        if(get(&answers_failed))printf("Note: Windows did not accept %llu answers of the fake cloud.\n",(unsigned long long)get(&answers_failed));
        if(cancelled)printf("NO RESULT: interrupted.\n");
        else if(data||lists){printf("FAIL: the scan made the cloud client work.\n");verdict=1;}
        else if(!d||!l)printf("NO RESULT: the control was not noticed, so the zeros above prove nothing.\n");
        else if(wrong){printf("FAIL: nothing was requested, but the scan result is not as expected.\n");verdict=1;}
        else{printf("PASS: the scan requested nothing from the cloud.\n");verdict=0;}
    }
    /* The contents go while the client is still connected, the cloud folder itself after that. */
    if(made_count>2)remove_down_to(2);
    if(key.internal)Disconnect(key);
    if(registered)Unregister(at(ROOT));
    remove_down_to(0);
    if(made_count)printf("Note: %%TEMP%%\\BloodCell-fake-cloud-%s could not be removed completely. Please delete it by hand.\n",tag);
    return verdict;
}
