// *******************************************************************************************
//
//      Name :      grab.c
//      Purpose :   Loaded into FS-UAE (LD_PRELOAD) : saves some of its frames, then closes it.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
//
//      GRAB_SECONDS is how long after it starts, and GRAB_FILE the PPM file to write. With several (as 10,20,30) each file has
//      its number after it. GRAB_DO is what to press, as games.py's -d : "15:lmb,20:fire,30:key3A,40:m10/20"
//      GRAB_FIND is "address=bytes", both in hex : its chip RAM, if those bytes are at that address, goes to the file's name
//      with ".mem" after it.
//
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/uio.h>
#include <SDL2/SDL.h>
#include <GL/gl.h>

#define CHIP_SIZE           (0x200000)

static void _Key(int code,int isDown) {                                             // (SDL's codes are USB's)
    SDL_Event e;
    memset(&e,0,sizeof(e));
    e.type = isDown ? SDL_KEYDOWN : SDL_KEYUP;e.key.state = isDown;
    e.key.keysym.scancode = code;e.key.keysym.sym = SDL_GetKeyFromScancode(code);
    SDL_PushEvent(&e);
}

static void _Do(const char *what,int isDown) {
    static const struct { const char *name;int key; } keys[] = { { "fire",0xE4 },{ "up",0x52 },{ "down",0x51 },{ "left",0x50 },{ "right",0x4F } };
    SDL_Event e;
    memset(&e,0,sizeof(e));
    for (int i = 0;i < 5;i++) if (strcmp(what,keys[i].name) == 0) _Key(keys[i].key,isDown); // (Its joystick on the keyboard)
    if (strncmp(what,"key",3) == 0) _Key(strtol(what + 3,NULL,16),isDown);
    if (strcmp(what,"lmb") == 0 || strcmp(what,"rmb") == 0) {
        e.type = isDown ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;e.button.state = isDown;
        e.button.button = (what[0] == 'l') ? SDL_BUTTON_LEFT : SDL_BUTTON_RIGHT;SDL_PushEvent(&e);
    }
    if (what[0] == 'm' && strchr(what,'/') != NULL && isDown) {
        e.type = SDL_MOUSEMOTION;e.motion.xrel = atoi(what + 1);e.motion.yrel = atoi(strchr(what,'/') + 1);SDL_PushEvent(&e);
    }
}

static void _DoWhatIsDue(double now) {
    static double last = 0;
    if (getenv("GRAB_DO") == NULL) return;
    char *list = strdup(getenv("GRAB_DO"));
    for (char *p = strtok(list,",");p != NULL;p = strtok(NULL,",")) {
        char *what = strchr(p,':');
        if (what == NULL) continue;
        *what++ = '\0';
        const double at = atof(p);
        if (last < at && at <= now) _Do(what,1);
        if (last < at + 0.2 && at + 0.2 <= now) _Do(what,0);
    }
    free(list);
    last = now;
}

static int _Copy(void *to,unsigned long from,size_t count) {
    struct iovec a = { to,count },b = { (void *)from,count };
    return process_vm_readv(getpid(),&a,1,&b,1,0) == (ssize_t)count;
}

static void _SaveMemory(const char *name) {
    unsigned char want[64];
    char *p = NULL,line[500],file[520];
    if (getenv("GRAB_FIND") == NULL) return;
    const unsigned long address = strtoul(getenv("GRAB_FIND"),&p,16);
    size_t count = 0;
    unsigned value;
    for (p++;count < sizeof(want) && sscanf(p,"%2x",&value) == 1;p += 2) want[count++] = value;
    FILE *maps = fopen("/proc/self/maps","r");
    while (fgets(line,sizeof(line),maps) != NULL) {
        unsigned long from,to;
        char mode[8];
        if (sscanf(line,"%lx-%lx %7s",&from,&to,mode) != 3 || strncmp(mode,"rw",2) != 0 || strstr(line,"/dev/") != NULL) continue;
        if (to - from < CHIP_SIZE || to - from > 0x20000000) continue;
        unsigned char *all = malloc(to - from),*end = all + (to - from) - CHIP_SIZE; // (Some of it can't be read : so ask, and don't look)
        const int isRead = _Copy(all,from,to - from);
        for (unsigned char *at = all;isRead && (at = memmem(at,to - from - (at - all),want,count)) != NULL;at++) {
            if (at - address < all || at - address > end) continue;
            snprintf(file,sizeof(file),"%s.mem",name);
            FILE *f = fopen(file,"wb");
            fwrite(at - address,1,CHIP_SIZE,f);fclose(f);
            break;
        }
        free(all);
    }
    fclose(maps);
}

static void _Grab(SDL_Window *window) {
    static Uint32 first = 0;
    static const char *want = NULL;
    static int n = 0;
    const char *file = getenv("GRAB_FILE");
    if (first == 0) { first = SDL_GetTicks();want = getenv("GRAB_SECONDS"); }
    const double now = (SDL_GetTicks() - first) / 1000.0;
    _DoWhatIsDue(now);
    if (want == NULL || file == NULL || now < atof(want)) return;
    const int isMany = strchr(getenv("GRAB_SECONDS"),',') != NULL;
    int w,h;
    char name[500];
    snprintf(name,sizeof(name),isMany ? "%s%d" : "%s",file,++n);
    SDL_GL_GetDrawableSize(window,&w,&h);
    unsigned char *p = malloc(w * h * 4);
    void (*read)(GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void *) = SDL_GL_GetProcAddress("glReadPixels");
    read(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,p);
    FILE *f = fopen(name,"wb");
    fprintf(f,"P6\n%d %d\n255\n",w,h);
    for (int y = h - 1;y >= 0;y--) for (int x = 0;x < w;x++) fwrite(p + (y * w + x) * 4,1,3,f);
    fclose(f);free(p);
    _SaveMemory(name);
    want = strchr(want,',');
    if (want++ == NULL) _exit(0);
}

void SDL_GL_SwapWindow(SDL_Window *window) {
    static void (*real)(SDL_Window *) = NULL;
    if (real == NULL) real = dlsym(RTLD_NEXT,"SDL_GL_SwapWindow");
    _Grab(window);
    real(window);
}
