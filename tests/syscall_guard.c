/* Link-time assertions for the scanner's synthetic POSIX tests.
 * Not part of application; fail immediately if a file-open capability is widened.
 */
#define _GNU_SOURCE
#include <fcntl.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>
#include <stdint.h>
int __real_open(const char*,int,...);
int __real_openat(int,const char*,int,...);
int __real_fstatat(int,const char*,struct stat*,int);
int __real_statx(int,const char*,int,unsigned,struct statx*);
static void verify(int flags){
    if((flags&O_ACCMODE)!=O_RDONLY || !(flags&O_DIRECTORY) || !(flags&O_NOFOLLOW) ||
        (flags&(O_CREAT|O_TRUNC|O_APPEND))) abort();
}
int __wrap_open(const char*path,int flags,...){verify(flags);return __real_open(path,flags);}
int __wrap_openat(int fd,const char*path,int flags,...){verify(flags);return __real_openat(fd,path,flags);}
int __wrap_fstatat(int fd,const char*path,struct stat*s,int flags){
    if(!(flags&AT_SYMLINK_NOFOLLOW))abort();
    return __real_fstatat(fd,path,s,flags);
}
int __wrap_statx(int fd,const char*path,int flags,unsigned mask,struct statx*s){
    if(!(flags&(AT_SYMLINK_NOFOLLOW|AT_EMPTY_PATH)))abort();
    return __real_statx(fd,path,flags,mask,s);
}
