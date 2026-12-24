// 3E0D58 / 3E0980: system payload, three relative offsets at +16.
// 3E0DB8 / 3E0EA4: the first 32 bytes are the name, +32 play time.
typedef struct {
    U reserved,bit;
    uint8_t *cursor,*start;
    U pad,size;
} Stream;
typedef struct {
    U magic,slot,identity;
    Slot items[2300];
    Slot reserve[EXTRA];
    U checksum;
    H places[TYPES],pad;
    U layoutHash;
} Record;
_Static_assert(offsetof(Record,places)==29216,"item file format");
static Record disk,pending;
static U saving=3;
static bool staged;
static U (*saveGame)(void*,U);
static U nextFile[3];
// Use the same mounted filesystem as system, including SaveLocation overrides.
#define BOX_DIR "savedata:/ItemBox"
#define ROOT BOX_DIR "/"
#ifndef TEST
extern bool forge_fs_mountSaveData(void);
extern void forge_fs_unmountSaveData(void);
extern void disableAbort(U*) __asm__("_ZN2nn2fs23ScopedAutoAbortDisablerC1Ev");
extern void restoreContext(U) __asm__("_ZN2nn2fs25SetCurrentThreadFsContextEPKNS0_9FsContextE");
extern U makeDir(const char*) __asm__("_ZN2nn2fs15CreateDirectoryEPKc");
extern U createFile(const char*,int64_t) __asm__("_ZN2nn2fs10CreateFileEPKcx");
extern U openFile(U*,const char*,U) __asm__("_ZN2nn2fs8OpenFileEPNS0_10FileHandleEPKci");
extern void closeFile(U) __asm__("_ZN2nn2fs9CloseFileENS0_10FileHandleE");
extern U fileSize(int64_t*,U) __asm__("_ZN2nn2fs11GetFileSizeEPxNS0_10FileHandleE");
extern U resizeFile(U,int64_t) __asm__("_ZN2nn2fs11SetFileSizeENS0_10FileHandleEx");
extern U readFile(U,int64_t,void*,U) __asm__("_ZN2nn2fs8ReadFileENS0_10FileHandleExPvj");
extern U writeFile(U,int64_t,const void*,U,const U*) __asm__("_ZN2nn2fs9WriteFileENS0_10FileHandleExPKvjRKNS0_11WriteOptionE");
#endif

// A failed read must never be mistaken for an empty bank. Only an explicit
// PathNotFound permits creation. Unmount commits before the read-back check.
enum { PATH_MISSING=0x202, PATH_EXISTS=0x402 };
static U transferRecord(const char *path,bool write,bool *missing){
    if(missing) *missing=false;
    if(!forge_fs_mountSaveData()){
        LOG("save mount failed");
        return 0;
    }
    U context,h=0,n=0;
    disableAbort(&context);
    U rc=openFile(&h,path,write?2:1);
    if((rc&0x3fffff)==PATH_MISSING){
        if(write){
            rc=makeDir(BOX_DIR);
            if(!rc || (rc&0x3fffff)==PATH_EXISTS) rc=createFile(path,sizeof pending);
            if(!rc) rc=openFile(&h,path,2);
        }else if(missing) *missing=true;
    }
    if(!rc){
        int64_t length=0;
        rc=fileSize(&length,h);
        if(write){
            const U flush=1;
            if(!rc && length!=(int64_t)sizeof pending) rc=resizeFile(h,sizeof pending);
            if(!rc) rc=writeFile(h,0,&pending,sizeof pending,&flush);
            if(!rc) n=sizeof pending;
        }else if(!rc && (length==sizeof disk || length==offsetof(Record,places))){
            rc=readFile(h,0,&disk,(U)length);
            if(!rc) n=(U)length;
        }
        closeFile(h);
    }
    restoreContext(context);
    forge_fs_unmountSaveData();
    if(rc && !(missing && *missing)) LOG("save file %s write=%u result=%x",path,write,rc);
    return n;
}
static U hashBytes(const void *p,U n){
    const uint8_t *bytes=p;
    U h=2166136261u;
    for(U i=0;i<n;i++) h=(h^bytes[i])*16777619u;
    return h;
}
static U slotOf(Stream *s){
    if(!s || s->size!=5159064 || s->bit || !s->start) return 3;
    for(U i=0;i<3;i++){
        U offset=((U*)s->start)[4+i];
        if(offset>=28 && offset<=s->size-632-9543 && s->cursor==s->start+offset+632) return i;
    }
    return 3;
}
static void snapshot(U slot,U identity){
    pending.magic=0x33425849; // IXB3
    pending.slot=slot;
    pending.identity=identity;
    for(U i=0;i<2300;i++) pending.items[i]=mirror.slots[i];
    for(U i=0;i<EXTRA;i++) pending.reserve[i]=extra[i];
    pending.checksum=hashBytes(&pending,offsetof(Record,checksum));
    for(U i=0;i<TYPES;i++) pending.places[i]=position[i];
    pending.layoutHash=hashBytes(&pending,offsetof(Record,layoutHash));
}
static const char *pathFor(U slot,U bank){
    static char path[]=ROOT "itembox_1_a_p3.bin";
    path[sizeof(ROOT)-1+8]='1'+slot;
    path[sizeof(ROOT)-1+10]='a'+bank;
    return path;
}
// A snapshot must match both the character header and every native slot.
static bool matches(U bank,bool *missing){
    U length=transferRecord(pathFor(pending.slot,bank),false,missing);
    if(!length) return false;
    bool legacy=length==offsetof(Record,places);
    if(legacy){
        for(U i=0;i<TYPES;i++) disk.places[i]=0;
        disk.layoutHash=0;
    }else if(disk.layoutHash!=hashBytes(&disk,offsetof(Record,layoutHash))) return false;
    if(disk.magic!=pending.magic || disk.slot!=pending.slot ||
       disk.identity!=pending.identity || disk.checksum!=hashBytes(&disk,offsetof(Record,checksum))) return false;
    for(U i=0;i<2300;i++) if(different(disk.items[i],pending.items[i])) return false;
    for(U i=0;i<EXTRA;i++){
        Slot v=disk.reserve[i];
        if((v.id || v.qty) && !validItem(v,LIMIT)) return false;
    }
    return true;
}
static bool persist(U bank){
    if(!transferRecord(pathFor(pending.slot,bank),true,NULL) || !matches(bank,NULL)) return false;
    if(disk.layoutHash!=pending.layoutHash) return false;
    for(U i=0;i<EXTRA;i++) if(different(disk.reserve[i],pending.reserve[i])) return false;
    return true;
}
static void restore(U slot,U identity){
    character=slot;
    snapshot(slot,identity);
    U found=0;
    for(U bank=0;bank<2;bank++){
        bool missing;
        if(matches(bank,&missing)){
            for(U i=0;i<EXTRA;i++) extra[i]=disk.reserve[i];
            for(U i=0;i<TYPES;i++) position[i]=disk.places[i];
            nextFile[slot]=bank^1;
            LOG("P5 load slot=%u bank=%u",slot+1,bank);
            return;
        }
        if(!missing) found++;
    }
    // P2 contained no extra items. Its native copy is the complete migration source.
    locked=found!=0;
    nextFile[slot]=0;
    if(!found){
        // Baseline in B protects a first transfer if the following native save fails.
        if(!persist(1)) locked=storageError=true;
    }
    LOG("P5 native slot=%u locked=%u",slot+1,locked);
}
#ifndef TEST
// Same name and play time used by 3E0EA4 just before the inventory codec.
static U expectedIdentity(void){
    U player=((U(*)(U))(base+0x275a30))(*(U*)(base+0x1885b58));
    U area=*(U*)(base+0x188ca48);
    if(!player || !area) return 0;
    U header[9];
    for(U i=0;i<8;i++) header[i]=((U*)(player+1300))[i];
    header[8]=*(U*)(area+52);
    return hashBytes(header,sizeof header);
}
#endif
static U saveConfirmed(void *manager,U slot){
    if(!ready || slot>=3 || saving<3 || slot!=character || locked || !CURRENT || CURRENT!=owner)
        return saveGame(manager,slot);
    U bank=nextFile[slot];
    if(!busy && !*(U*)((uint8_t*)CURRENT+25328)) fillHoles(CURRENT,capacity());
    saving=slot;
    staged=false;
    // Preserve the last committed bank until the game reports success.
    for(U i=0;i<2300;i++) mirror.slots[i]=CURRENT->slots[i];
    snapshot(slot,expectedIdentity());
    if(!persist(bank)){
        storageError=true;
        saving=3;
        LOG("P5 write failed before save slot=%u",slot+1);
        if(dirty) return 0;
        for(U i=0;i<EXTRA;i++) if(extra[i].id) return 0;
        locked=true;
        return saveGame(manager,slot);
    }
    U result=saveGame(manager,slot);
    if(result==1 && staged){
        // Two saves in one play-time tick can have identical native slots.
        // If both keys match, keep either bank safe to load.
        if(matches(bank^1,NULL) && disk.layoutHash!=pending.layoutHash && !persist(bank^1))
            LOG("P5 redundant copy failed slot=%u",slot+1);
        nextFile[slot]=bank^1;
        dirty=storageError=false;
        LOG("P5 saved slot=%u bank=%u",slot+1,bank);
    }else{
        storageError=true;
        LOG("P5 save incomplete result=%u staged=%u",result,staged);
    }
    saving=3;
    staged=false;
    return result;
}
