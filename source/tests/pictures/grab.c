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
//
//
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <SDL2/SDL.h>
#include <GL/gl.h>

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
    want = strchr(want,',');
    if (want++ == NULL) _exit(0);
}

void SDL_GL_SwapWindow(SDL_Window *window) {
    static void (*real)(SDL_Window *) = NULL;
    if (real == NULL) real = dlsym(RTLD_NEXT,"SDL_GL_SwapWindow");
    _Grab(window);
    real(window);
}
