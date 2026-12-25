// *******************************************************************************************
//
//      Name :      grab.c
//      Purpose :   Loaded into FS-UAE (LD_PRELOAD) : saves one of its frames, then closes it.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
//
//      GRAB_SECONDS is how long after it starts, and GRAB_FILE the PPM file to write.
//
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <SDL2/SDL.h>
#include <GL/gl.h>

static void _Grab(SDL_Window *window) {
    static Uint32 first = 0;
    const char *want = getenv("GRAB_SECONDS"),*file = getenv("GRAB_FILE");
    if (first == 0) first = SDL_GetTicks();
    if (want == NULL || file == NULL || SDL_GetTicks() - first < atof(want) * 1000) return;
    int w,h;
    SDL_GL_GetDrawableSize(window,&w,&h);
    unsigned char *p = malloc(w * h * 4);
    void (*read)(GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void *) = SDL_GL_GetProcAddress("glReadPixels");
    read(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,p);
    FILE *f = fopen(file,"wb");
    fprintf(f,"P6\n%d %d\n255\n",w,h);
    for (int y = h - 1;y >= 0;y--) for (int x = 0;x < w;x++) fwrite(p + (y * w + x) * 4,1,3,f);
    fclose(f);
    _exit(0);
}

void SDL_GL_SwapWindow(SDL_Window *window) {
    static void (*real)(SDL_Window *) = NULL;
    if (real == NULL) real = dlsym(RTLD_NEXT,"SDL_GL_SwapWindow");
    _Grab(window);
    real(window);
}
