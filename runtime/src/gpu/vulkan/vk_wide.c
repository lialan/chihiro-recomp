#include "vk_wide.h"
#include "vk_state.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define WIDE_SURFACES 8
/* A full-screen texture at least this wide is a 4:3 picture (a menu
 * background, a movie); narrower, a small texture spread over the screen. */
#define WIDE_PICTURE_MIN_W 320u
/* A surface with 3D in the last few frames is in play: its full-screen
 * pictures (a sky drawn before the world) span the whole width. Six, as
 * a title alternating two front buffers draws into each every other frame,
 * and one late frame made three: the HUD left the screen's edge for a
 * frame (HOTD3's "Skip with the Start button", issue #4). */
#define WIDE_PLAY_FRAMES 6u
/* The HUD in play (ChVkWideConfig.hud): each frame's 2D boxes, joined into
 * widgets (overlapping boxes, glyphs of one text row) that the next frame
 * places whole, as the OpenGL renderer does (gl_backend.c, surf_xform). */
#define WIDE_HUD_BOXES 512
/* How far (guest pixels) a piece of the HUD may have moved since the last
 * frame and still be placed with the widget it was part of. */
#define WIDE_HUD_DRIFT 12.f
#define WIDE_HUD_WIDGETS 128
/* Frames a HUD widget is remembered after it was last drawn: captions come
 * back at the same spot from one cutscene to the next. */
#define WIDE_HUD_MEMORY 36000u
typedef struct { float x0,x1,y0,y1; } WideBox;
struct WideSurface {
    uint32_t va,width,height;     /* the guest surface */
    ChVkTarget *target; unsigned char *pixels; size_t bytes;
    uint32_t tw,th;               /* the wide copy */
    float ws;                     /* its internal resolution (copy pixels per guest pixel) */
    float xs,xo;                  /* clip x for the guest's picture in the middle */
    uint64_t serial;              /* the copy's contents, for snapshots */
    uint64_t last_3d;             /* the frame 3D was last drawn here */
    uint64_t composited;          /* 1 + the frame a wide view was last composited onto it (0: never) */
    uint64_t box_frame;           /* 1 + the frame box[] is of */
    unsigned nbox,nwidget;
    WideBox box[WIDE_HUD_BOXES],widget[WIDE_HUD_WIDGETS];
    signed char side[WIDE_HUD_WIDGETS],box_side[WIDE_HUD_BOXES];
    uint64_t widget_seen[WIDE_HUD_WIDGETS];   /* box_frame a widget was last drawn in */
};
struct ChVkWide {
    ChVkWideConfig config;
    int widen; float scale;       /* ch_vk_wide_mode: 16:9 or not, internal resolution */
    struct WideSurface surfaces[WIDE_SURFACES]; unsigned count;
    uint64_t frames,skipped,stretched,squeezed;
    unsigned char *shown; size_t shown_bytes;
    int log;
};
static int screen_shaped(const Nv2aSurface *s) {
    return s && s->width && s->height && (uint64_t)s->width*3==(uint64_t)s->height*4;
}
/* As tall as the surface, 16:9 rounded to an even width: 640x480 -> 854x480,
 * the guest's 640 columns at 107..746, whole pixels; not widening, the
 * surface's own size. Both times the internal resolution: 2x is 1708x960
 * (1280x960 at 4:3), 1.5x 1281x720 -- the picture's width rounded the same
 * way, so its columns stay whole in the middle. */
static void wide_size(const ChVkWide *w,const Nv2aSurface *s,uint32_t *tw,uint32_t *th) {
    uint32_t bw=s->width;
    if(w->widen) {bw=((s->height*16+8)/9+1)&~1u;if(bw<s->width) bw=s->width;}
    *th=(uint32_t)lroundf((float)s->height*w->scale);
    *tw=(uint32_t)lroundf((float)bw*w->scale);
    if(w->widen) *tw=(*tw+1)&~1u;
}
static struct WideSurface *find(ChVkWide *w,const Nv2aSurface *s) {
    for(unsigned i=0;i<w->count;i++) if(w->surfaces[i].va==s->color_va) {
        struct WideSurface *f=&w->surfaces[i];
        if(f->width!=s->width || f->height!=s->height) {
            /* Another size at the address: a new copy at the next use. */
            ch_vk_target_destroy(f->target);free(f->pixels);
            memset(f,0,sizeof *f);f->va=s->color_va;
        }
        f->width=s->width;f->height=s->height;
        return f;
    }
    if(w->count==WIDE_SURFACES) return NULL;
    struct WideSurface *f=&w->surfaces[w->count++];
    memset(f,0,sizeof *f);f->va=s->color_va;f->width=s->width;f->height=s->height;
    return f;
}
static VkResult target(ChVkWide *w,struct WideSurface *f,const Nv2aSurface *s) {
    if(f->target) return VK_SUCCESS;
    wide_size(w,s,&f->tw,&f->th);
    f->xs=(float)s->width*w->scale/(float)f->tw;f->xo=0;f->ws=w->scale;
    f->bytes=(size_t)f->tw*f->th*4;
    f->pixels=malloc(f->bytes); if(!f->pixels) return VK_ERROR_OUT_OF_HOST_MEMORY;
    VkResult r=ch_vk_target_create_depth(w->config.physical,w->config.device,w->config.queue,w->config.family,
        f->tw,f->th,VK_FORMAT_D24_UNORM_S8_UINT,&f->target);
    if(r==VK_ERROR_FORMAT_NOT_SUPPORTED) r=ch_vk_target_create(w->config.physical,w->config.device,
        w->config.queue,w->config.family,f->tw,f->th,&f->target);
    if(r==VK_SUCCESS) r=ch_vk_target_pipeline_cache(f->target,w->config.pipeline_cache);
    if(r==VK_SUCCESS) r=ch_vk_target_batch_limit(f->target,w->config.batch_limit);
    if(r==VK_SUCCESS) r=ch_vk_target_batching(f->target,1);
    const float blank[4]={0,0,0,1};
    if(r==VK_SUCCESS) r=ch_vk_target_clear_read(f->target,blank,f->pixels,f->bytes);
    if(r==VK_SUCCESS) ch_vk_target_defer_color_readback(f->target,1);
    if(r==VK_SUCCESS && w->log) fprintf(stderr,"[wide] copy of surface %08X %ux%u: %ux%u\n",f->va,f->width,f->height,f->tw,f->th);
    return r;
}
VkResult ch_vk_wide_create(const ChVkWideConfig *config,ChVkWide **out) {
    if(!out) return VK_ERROR_INITIALIZATION_FAILED;
    *out=NULL;
    if(!config || !config->physical || !config->device || !config->queue) return VK_ERROR_INITIALIZATION_FAILED;
    ChVkWide *w=calloc(1,sizeof *w); if(!w) return VK_ERROR_OUT_OF_HOST_MEMORY;
    w->config=*config;w->widen=1;w->scale=1.f;
    const char *e=getenv("CHIHIRO_VULKAN_WIDE_LOG");
    w->log=e?atoi(e):0;
    *out=w; return VK_SUCCESS;
}
/* A new shape or resolution: the copies are made again at their next use
 * (called between frames, at a flip). */
void ch_vk_wide_mode(ChVkWide *w,int widen,float scale) {
    if(!w || !(scale>=1.f && scale<=4.f)) return;
    widen=widen!=0;
    if(widen==w->widen && scale==w->scale) return;
    for(unsigned i=0;i<w->count;i++) {ch_vk_target_destroy(w->surfaces[i].target);free(w->surfaces[i].pixels);}
    w->count=0;w->widen=widen;w->scale=scale;
    if(w->log) fprintf(stderr,"[wide] %s at %gx\n",widen?"16:9":"4:3",(double)scale);
}
void ch_vk_wide_destroy(ChVkWide *w) {
    if(!w) return;
    for(unsigned i=0;i<w->count;i++) {ch_vk_target_destroy(w->surfaces[i].target);free(w->surfaces[i].pixels);}
    free(w->shown);free(w);
}
VkResult ch_vk_wide_clear(ChVkWide *w,const Nv2aSurface *s,const Nv2aRenderState *rs,uint32_t flags,uint32_t argb,uint32_t zs) {
    if(!w || !screen_shaped(s) || !rs) return VK_SUCCESS;
    struct WideSurface *f=find(w,s); if(!f) return VK_SUCCESS;
    VkResult r=target(w,f,s); if(r!=VK_SUCCESS) return r;
    f->serial++;
    Nv2aSurface extent=*s;extent.width=f->tw;extent.height=f->th;
    /* The whole surface: the whole wide copy. A rectangle: the same pixels
     * of the guest's picture, in the middle. */
    if(!rs->clear_rect_set ||
       (rs->clear_rect_set==3 && !(rs->clear_rect_h&65535) && !(rs->clear_rect_v&65535) &&
        (rs->clear_rect_h>>16)+1>=s->width && (rs->clear_rect_v>>16)+1>=s->height))
        return ch_vk_nv2a_clear_read(f->target,&extent,flags,argb,zs,f->pixels,f->bytes);
    /* The rectangle's guest pixels (inclusive) in the copy's: scaled by the
     * internal resolution, then moved to the picture's place. */
    Nv2aRenderState moved=*rs;
    const float k=f->ws;
    uint32_t off=(f->tw-(uint32_t)lroundf(f->xs*f->tw))/2;
    uint32_t x0=(uint32_t)floorf((float)(rs->clear_rect_h&65535)*k)+off;
    uint32_t x1=(uint32_t)ceilf((float)((rs->clear_rect_h>>16)+1)*k)-1+off;
    uint32_t y0=(uint32_t)floorf((float)(rs->clear_rect_v&65535)*k);
    uint32_t y1=(uint32_t)ceilf((float)((rs->clear_rect_v>>16)+1)*k)-1;
    if(x1>=f->tw) x1=f->tw-1;
    if(y1>=f->th) y1=f->th-1;
    moved.clear_rect_h=(x1<<16)|(x0&65535);
    moved.clear_rect_v=(y1<<16)|(y0&65535);
    return ch_vk_nv2a_clear_panel_read(f->target,&extent,&moved,flags,argb,zs,f->pixels,f->bytes);
}
static int hud_joined(const WideBox *a,const WideBox *b) {
    float ix=fminf(a->x1,b->x1)-fmaxf(a->x0,b->x0),iy=fminf(a->y1,b->y1)-fmaxf(a->y0,b->y0);
    if(ix>2.f && iy>2.f) return 1;                                   /* parts of one widget */
    return fabsf(a->y0-b->y0)<=2.f && fabsf(a->y1-b->y1)<=2.f && ix>-8.f;   /* glyphs of one row */
}
/* The side of the screen the HUD piece holding (cx, cy) goes to (pixels of
 * the 640x480 picture). */
static int hud_side(const ChVkWide *w,float cx,float cy) {
    for(unsigned i=0;i<w->config.hud_count;i++) {
        const ChVkWideHud *t=&w->config.hud[i];
        if(cx>=t->x0 && cx<t->x1 && cy>=t->y0 && cy<t->y1) return t->side;
    }
    return 0;
}
/* The last frame's boxes into widgets, each placed by its middle. */
static void hud_close(const ChVkWide *w,struct WideSurface *f,float kx,float ky) {
    static unsigned parent[WIDE_HUD_BOXES],root[WIDE_HUD_WIDGETS];
    static WideBox old[WIDE_HUD_WIDGETS];static signed char old_side[WIDE_HUD_WIDGETS];
    static uint64_t old_seen[WIDE_HUD_WIDGETS];
    unsigned n=f->nbox,nold=f->nwidget;
    memcpy(old,f->widget,nold*sizeof old[0]);memcpy(old_side,f->side,nold);
    memcpy(old_seen,f->widget_seen,nold*sizeof old_seen[0]);
    for(unsigned i=0;i<n;i++) parent[i]=i;
    for(unsigned i=0;i<n;i++) for(unsigned j=i+1;j<n;j++) if(hud_joined(&f->box[i],&f->box[j])) {
        unsigned a=i,b=j; while(parent[a]!=a) a=parent[a]; while(parent[b]!=b) b=parent[b];
        if(a!=b) parent[b]=a;
    }
    f->nwidget=0;
    for(unsigned i=0;i<n;i++) {
        unsigned r=i,k; while(parent[r]!=r) r=parent[r];
        for(k=0;k<f->nwidget && root[k]!=r;k++);
        if(k==f->nwidget) {
            if(k==WIDE_HUD_WIDGETS) continue;
            root[k]=r;f->widget[k]=f->box[i];f->nwidget++;
        } else {
            WideBox *u=&f->widget[k];const WideBox *b=&f->box[i];
            u->x0=fminf(u->x0,b->x0);u->x1=fmaxf(u->x1,b->x1);u->y0=fminf(u->y0,b->y0);u->y1=fmaxf(u->y1,b->y1);
        }
    }
    for(unsigned k=0;k<f->nwidget;k++) {
        f->side[k]=(signed char)hud_side(w,(f->widget[k].x0+f->widget[k].x1)*.5f*kx,(f->widget[k].y0+f->widget[k].y1)*.5f*ky);
        f->widget_seen[k]=f->box_frame;
    }
    /* The widgets not drawn this time are kept a while where nothing drawn
     * now covers them: text that blinks ("Skip with the Start button") comes
     * back where it was while the rest of the HUD goes on. Forgotten, its
     * first frame back was placed piece by piece -- its left word in the
     * middle, the rest at the edge -- and the line jumped between the two
     * at every blink (issue #4). */
    for(unsigned i=0;i<nold && f->nwidget<WIDE_HUD_WIDGETS;i++) {
        if(f->box_frame-old_seen[i]>WIDE_HUD_MEMORY) continue;
        unsigned k;
        for(k=0;k<f->nwidget && !hud_joined(&f->widget[k],&old[i]);k++);
        if(k<f->nwidget) continue;
        f->widget[f->nwidget]=old[i];f->side[f->nwidget]=old_side[i];f->widget_seen[f->nwidget++]=old_seen[i];
    }
    f->nbox=0;
}
/* A perspective draw: fixed-function with a projection that divides by
 * depth, or a vertex program whose first w is not 1 and not within the
 * game's 2D range (program_flat_w: HOTD3's letterbox bars, HUD and text
 * are pre-transformed at w 1..560.5). */
static int perspective(const Nv2aBatch *b,float flat_w) {
    if(b->raw->kind==NV2A_RAW_FIXED) {
        const Nv2aFixedState *ff=b->raw->ff;
        if(!ff) return 0;
        const float *m=ff->use_composite?ff->composite:ff->proj;
        float s=fabsf(m[12])+fabsf(m[13])+fabsf(m[14]);
        return isfinite(s) && s>1e-4f*(fabsf(m[15])+1e-6f);
    }
    return b->raw->w0!=1.0f && b->raw->w0==b->raw->w0 && !(b->raw->w0>0.0f && b->raw->w0<=flat_w);
}
static struct WideSurface *wide_source(ChVkWide *w,const Nv2aTexture *tx) {
    if(!tx || tx->cube || (tx->color!=0x12 && tx->color!=0x1e)) return NULL;
    for(unsigned i=0;i<w->count;i++) {
        struct WideSurface *f=&w->surfaces[i];
        if(f->target && f->serial && f->va==tx->offset && f->width==tx->width && f->height==tx->height) return f;
    }
    return NULL;
}
/* A stretched draw sampling a surface that has a wide copy samples the copy:
 * a composite of a view stays a composite of the whole wide view. */
struct WideResolve { ChVkWide *w; ChVkSampleResolver next; void *context; ChVkTarget *reader; int stretch; };
/* Not widening, a copy is the surface itself at the internal resolution: any
 * draw sampling the surface samples the copy (same picture, sharper). */
static void lend_release(void *context,ChVkTexture *image) {(void)context;(void)image;}
static VkResult wide_resolve(void *context,const Nv2aTexture *tx,ChVkSampleImage *out) {
    struct WideResolve *c=context;
    struct WideSurface *f=c->stretch || !c->w->widen?wide_source(c->w,tx):NULL;
    if(f && f->target!=c->reader) {
        Nv2aTexture key=*tx;key.width=f->tw;key.height=f->th;key.pitch=key.width*4;
        VkSamplerCreateInfo sampler;ChVkTexture *image=NULL;
        VkResult r=ch_vk_sampler_state(&key,&sampler);
        if(r==VK_SUCCESS) r=ch_vk_target_lend_texture(f->target,c->reader,tx->color==0x1e,&sampler,&image);
        if(r==VK_SUCCESS) {*out=(ChVkSampleImage){.width=key.width,.height=key.height,.gpu=image,.release=lend_release};return VK_SUCCESS;}
        if(r!=VK_NOT_READY) return r;
        if(c->w->config.textures) {
            r=ch_vk_texture_cache_resolve_target(c->w->config.textures,&key,f->target,f->serial,out);
            if(r!=VK_NOT_READY) return r;
        }
    }
    return c->next?c->next(c->context,tx,out):VK_NOT_READY;
}
VkResult ch_vk_wide_draw(ChVkWide *w,const Nv2aSurface *s,const Nv2aBatch *b,const ChVkFixedGeometry *fixed,
    ChVkSampleResolver resolve,void *context) {
    if(!w || !screen_shaped(s) || !b || !b->state || !b->raw) return VK_SUCCESS;
    if(!fixed) {w->skipped++;return VK_SUCCESS;}
    struct WideSurface *f=find(w,s); if(!f) {w->skipped++;return VK_SUCCESS;}
    VkResult r=target(w,f,s); if(r!=VK_SUCCESS) return r;
    int is3d=perspective(b,w->config.program_flat_w),stretch=0;
    Nv2aRawExtent e;
    if(is3d) f->last_3d=w->frames;
    else if(w->widen) {
        if(b->raw->extent && b->raw->extent(b->raw,&e) && isfinite(e.x1-e.x0) && e.x1-e.x0>=.9f*s->width) {
            const Nv2aTexture *tx=b->texture?b->texture:b->stage[0];
            int full=e.y1-e.y0>=.9f*s->height;
            int in_play=f->last_3d && w->frames-f->last_3d<WIDE_PLAY_FRAMES;
            if(!tx || (e.u1-e.u0<1e-3f && e.v1-e.v0<1e-3f)) stretch=1;   /* a flat colour: a fade, a letterbox bar */
            else if(tx->width<WIDE_PICTURE_MIN_W) stretch=1;  /* a small texture spread across: HOTD3's letterbox bars (8x8) */
            else if(full && wide_source(w,tx)) {stretch=1;f->composited=w->frames+1;}   /* a composite of a view */
            else if(full && in_play) stretch=1;              /* a sky, a flash: in play, the whole width */
            /* else a 4:3 picture (menu, movie) or a textured band: in the middle */
        }
    }
    if(stretch) w->stretched++; else w->squeezed++;
    /* In play (3D drawn here, or a view composited onto it, a few frames
     * ago), the rest of the 2D -- the HUD -- goes by the piece its middle is
     * in: to the screen's left or right edge, or stays in the middle. Menus,
     * movies and the attract's text stay with the 4:3 picture. */
    int side=0;
    if(w->widen && !is3d && !stretch && w->config.hud_count &&
       ((f->last_3d && w->frames-f->last_3d<WIDE_PLAY_FRAMES) ||
        (f->composited && w->frames+1-f->composited<WIDE_PLAY_FRAMES))) {
        Nv2aRawExtent h;
        if(b->raw->extent && b->raw->extent(b->raw,&h) && isfinite(h.x0+h.x1+h.y0+h.y1)) {
            const float kx=640.f/(float)s->width,ky=480.f/(float)s->height;
            /* a new frame: the last one drawn makes the widgets (a few flips
             * apart still counts), an older one is forgotten */
            if(f->box_frame!=w->frames+1) {
                if(f->box_frame && w->frames+1-f->box_frame<=4) hud_close(w,f,kx,ky);
                else {
                    /* after a pause too, the widgets are kept a while (hud_close) */
                    f->nbox=0;
                    if(!f->box_frame || w->frames+1-f->box_frame>WIDE_HUD_MEMORY) f->nwidget=0;
                }
                f->box_frame=w->frames+1;
            }
            const WideBox bx={h.x0,h.x1,h.y0,h.y1};
            /* the widget it was part of last frame; text that moves (the
             * staff roll, a sliding title) has left it by a few pixels, so
             * else the nearest one on its row; else a piece of its row
             * placed already this frame (a widget's first frame); else its
             * own piece. Placed one by one, a moving line tore apart at the
             * pieces' borders, frame after frame (issue #4). */
            const float cx=(h.x0+h.x1)*.5f,cy=(h.y0+h.y1)*.5f;
            unsigned k;
            for(k=0;k<f->nwidget;k++) {
                const WideBox *u=&f->widget[k];
                if(cx>=u->x0-1.f && cx<=u->x1+1.f && cy>=u->y0-1.f && cy<=u->y1+1.f) break;
            }
            if(k==f->nwidget) {
                float best=WIDE_HUD_DRIFT;unsigned bk=f->nwidget;
                for(unsigned j=0;j<f->nwidget;j++) {
                    const WideBox *u=&f->widget[j];
                    float dy=fmaxf(u->y0-bx.y1,bx.y0-u->y1),dx=fmaxf(u->x0-bx.x1,bx.x0-u->x1);
                    if(dy<=WIDE_HUD_DRIFT && dx<best) {best=dx;bk=j;}
                }
                k=bk;
            }
            if(k<f->nwidget) side=f->side[k];
            else {
                unsigned j;
                for(j=0;j<f->nbox && !hud_joined(&f->box[j],&bx);j++);
                side=j<f->nbox?f->box_side[j]:hud_side(w,cx*kx,cy*ky);
            }
            if(f->nbox<WIDE_HUD_BOXES) {f->box_side[f->nbox]=(signed char)side;f->box[f->nbox++]=bx;}
        }
    }
    /* CHIHIRO_VULKAN_WIDE_LOG=2: one frame's 2D, every 60; =3: 2D across
     * nearly the whole width, any frame (200 lines) */
    static unsigned wide_lines;
    Nv2aRawExtent le={0};int lok=!is3d && w->log>2 && b->raw->extent && b->raw->extent(b->raw,&le);
    if(!is3d && ((w->log==2 && w->frames%60==0) ||
                 (lok && le.x1-le.x0>=.8f*s->width && wide_lines++<200))) {
        Nv2aRawExtent e={0};int ok=b->raw->extent && b->raw->extent(b->raw,&e);
        const Nv2aTexture *tx=b->texture?b->texture:b->stage[0];
        fprintf(stderr,"[wide 2d] frame %llu into %08X %s w0 %g ext %d xy %.1f..%.1f %.1f..%.1f uv %.2f..%.2f %.2f..%.2f tex %08X %ux%u fmt %02X stretch %d\n",
            (unsigned long long)w->frames,s->color_va,b->raw->kind==NV2A_RAW_FIXED?"fixed":"prog",b->raw->w0,ok,
            e.x0,e.x1,e.y0,e.y1,e.u0,e.u1,e.v0,e.v1,tx?tx->offset:0,tx?tx->width:0,tx?tx->height:0,tx?tx->color:0,stretch);
    }
    Nv2aBatch copy=*b;copy.zpass_out=NULL;
    ChVkImmDraw imm={.mode=3,.scale=f->xs};
    imm.gp[0]=f->xo+(float)side*(1.f-f->xs);   /* the 4:3 picture's edge at the wide one's */
    if(stretch) {
        /* Edge to edge: its own left and right at the wide picture's (Silent
         * Scope's pause dimmer spans 3.2..636.8 of 640: stretched as is, it
         * left 4-pixel strips undimmed at both edges). */
        float x0=e.x0/(float)s->width*2-1,x1=e.x1/(float)s->width*2-1;
        imm.scale=2.f/(x1-x0);imm.gp[0]=-1.f-x0*imm.scale;
    }
    f->serial++;
    struct WideResolve chain={w,resolve,context,f->target,stretch};
    return ch_vk_nv2a_draw_immersive_read(f->target,s,&copy,fixed,&imm,w->config.decode,wide_resolve,&chain,f->pixels,f->bytes);
}
VkResult ch_vk_wide_flip(ChVkWide *w,uint32_t presented,const void **rgba,uint32_t *width,uint32_t *height) {
    if(!w) return VK_NOT_READY;
    w->frames++;
    if(w->log && w->frames%300==0)
        fprintf(stderr,"[wide] frame %llu: %llu squeezed, %llu stretched, %llu not mirrored\n",(unsigned long long)w->frames,
            (unsigned long long)w->squeezed,(unsigned long long)w->stretched,(unsigned long long)w->skipped);
    struct WideSurface *f=NULL;
    for(unsigned i=0;presented && i<w->count;i++) if(w->surfaces[i].va==presented && w->surfaces[i].target) f=&w->surfaces[i];
    if(!f || !f->serial) return VK_NOT_READY;
    if(w->shown_bytes<f->bytes) {
        void *p=realloc(w->shown,f->bytes); if(!p) return VK_ERROR_OUT_OF_HOST_MEMORY;
        w->shown=p;w->shown_bytes=f->bytes;
    }
    VkResult r=ch_vk_target_read_color(f->target,w->shown,f->bytes);
    if(r!=VK_SUCCESS) return r;
    *rgba=w->shown;*width=f->tw;*height=f->th;
    return VK_SUCCESS;
}
