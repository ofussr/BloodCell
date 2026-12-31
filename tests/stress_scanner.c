/* Thread test for the scanner; build it with -fsanitize=thread or address, see BUILD.md.
 * Plays an impatient user on a given directory: starts, cancels, reads and closes at random.
 * On Windows it takes a drive letter instead, because there is no test entry for a folder. */
#define BC_TEST
#include "../scanner/readonly.c"
#include <stdio.h>
static unsigned long long seed=88172645463325252ull;
static unsigned rnd(unsigned n){seed^=seed<<13;seed^=seed>>7;seed^=seed<<17;return (unsigned)(seed%n);}
static void check(int ok,const char*what){if(!ok){fprintf(stderr,"FAIL: %s\n",what);exit(1);}}
static uint64_t walk(uint64_t d,uint64_t i){ /* every directory must add up, be sorted and know its length */
    uint64_t total=0,items=0,last=UINT64_MAX,seen=1;
    for(uint64_t c=bc_node(d,i,1);c!=NONE;c=bc_node(d,c,2)){
        uint64_t a=bc_node(d,c,4);check(a<=last,"order");last=a;total+=a;items++;
        uint8_t name[1024];check(bc_name(d,c,name,1024)>0,"name");check(bc_node(d,c,0)==i,"parent");check(bc_child(d,i,items-1)==c,"child by number");
        seen+=walk(d,c);
    }
    if(bc_node(d,i,6))check(total==bc_node(d,i,4)&&items==bc_node(d,i,7),"directory totals");
    return seen;
}
#ifdef _WIN32
static uint64_t begin(const char*a){return bc_start((uint64_t)(a[0]-'A'));}
#define D ((uint64_t)(argv[1][0]-'A'))
#else
static uint64_t begin(const char*a){return bc_test_start(a);}
#define D 0
#endif
int main(int argc,char**argv){
    check(argc==3,"usage: stress DIR ROUNDS");
    check(bc_discover()==1,"discover");while(bc_volumes(1))pause_ms();check(bc_volumes(0)>>D&1,"volume");
    unsigned done=0,cancelled=0;unsigned long long nodes=0;
    for(int k=atoi(argv[2]);k>0;k--){
        /* Looking for volumes again may overlap with the scan that follows. */
        if(rnd(3)==0){check(bc_discover()==1,"look again");if(rnd(2))check(bc_volumes(0)>>D&1,"volume stays");}
        check(begin(argv[1])==1,"start");
        check(begin(argv[1])==0&&bc_start(D)==0&&bc_discover()==0,"a second job must be refused");
        unsigned polls=rnd(4)?rnd(40):1000000,stopped=0;uint64_t seen=0;
        while(bc_poll()){
            uint64_t now=bc_info(D,1);check(now>=seen,"count goes up");seen=now;
            check(bc_info(D,0)==RUNNING,"status");check(bc_node(D,0,0)==NONE&&bc_name(D,0,(uint8_t[8]){0},8)==0,"a running tree is closed");
            (void)bc_info(D,2);(void)bc_info(D,3);(void)bc_info(D,4);
            if(!polls--){bc_cancel();stopped=1;}
            if(rnd(3)==0)pause_ms();
        }
        (void)bc_volumes(0);uint64_t s=bc_info(D,0);check(s==DONE||(stopped&&s==CANCELLED),"outcome");
        uint64_t why=0;for(int r=8;r<13;r++)why+=bc_info(D,(uint64_t)r);check(why==bc_info(D,2),"reasons add up");if(s==DONE)nodes=bc_info(D,1);
        if(s==DONE)done++;else cancelled++;
        if(bc_info(D,1))check(walk(D,0)==bc_info(D,1),"every node is reachable");
        if(rnd(8)==0){check(begin(argv[1])==1,"start before exit");if(rnd(2))pause_ms();check(bc_dispose()==0,"dispose during a scan");check(bc_info(D,1)==0&&!bc_poll(),"empty after dispose");}
    }
    while(bc_volumes(1))pause_ms();
    check(bc_dispose()==0,"dispose");
    printf("PASS: %u finished, %u cancelled, last tree %llu nodes\n",done,cancelled,nodes);return 0;
}
