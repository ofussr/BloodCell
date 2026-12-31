/* Link-time assertions for the scanner's synthetic POSIX tests.
 * Not part of application; fail immediately if a file-open capability is widened.
 */
#define _GNU_SOURCE
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <stdint.h>
#include <sys/statvfs.h>
#include <time.h>
int __real_open(const char*,int,...);
int __real_openat(int,const char*,int,...);
int __real_fstatat(int,const char*,struct stat*,int);
int __real_statx(int,const char*,int,unsigned,struct statx*);
static void verify(int flags){
    if((flags&O_ACCMODE)!=O_RDONLY || !(flags&O_DIRECTORY) || !(flags&O_NOFOLLOW) ||
        (flags&(O_CREAT|O_TRUNC|O_APPEND))) abort();
}
int __wrap_open(const char*path,int flags,...){
    /* The kernel's table of mounts is the only thing opened that is not a directory. */
    if(!strcmp(path,"/proc/self/mountinfo")){if(flags!=(O_RDONLY|O_CLOEXEC))abort();}else verify(flags);
    return __real_open(path,flags);}
/* A disk that does not answer until the test clears this path. */
static char hang[256];static int hanging;
void guard_hang(const char*path){if(path){strncpy(hang,path,sizeof(hang)-1);__atomic_store_n(&hanging,1,__ATOMIC_RELEASE);}else __atomic_store_n(&hanging,0,__ATOMIC_RELEASE);}
int __real_statvfs(const char*,struct statvfs*);
int __wrap_statvfs(const char*path,struct statvfs*s){
    struct timespec t={0,1000000};while(__atomic_load_n(&hanging,__ATOMIC_ACQUIRE)&&!strcmp(path,hang))nanosleep(&t,NULL);
    return __real_statvfs(path,s);
}
int __wrap_openat(int fd,const char*path,int flags,...){verify(flags);return __real_openat(fd,path,flags);}
int __wrap_fstatat(int fd,const char*path,struct stat*s,int flags){
    if(!(flags&AT_SYMLINK_NOFOLLOW))abort();
    return __real_fstatat(fd,path,s,flags);
}
int __wrap_statx(int fd,const char*path,int flags,unsigned mask,struct statx*s){
    if(!(flags&(AT_SYMLINK_NOFOLLOW|AT_EMPTY_PATH)))abort();
    return __real_statx(fd,path,flags,mask,s);
}
