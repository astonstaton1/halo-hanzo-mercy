/* Real extracted Overwatch mesh packs only. Missing packs have no substitute. */
void hm_mesh_draw(int which,const float *columns,float seconds,int first_person);
float hm_mesh_duration(int which);
void hm_gl_guarded(void (*fn)(void));
double hm_now(void);
/* GPU-skinned Overwatch characters (real skeleton + real animation clips) */
int hm_nock_sample(const char *name,float seconds,float out[7]);
void hm_screenshot_request(void);
int hm_skin_draw(const char *character,const char *clip,const float *columns,float seconds,int loop,int first_person);
float hm_skin_duration(const char *character,const char *clip);
int hm_skin_tip(const char *character,const char *clip,float seconds,int loop,float out[3]);
int hm_beam_draw(const float *columns,const float a[3],const float b[3],const float cam[3],const float color[4],float time,float width);
void hm_beam_xray(int on);
int hm_hud_begin(void);void hm_hud_end(void);float hm_hud_width(void);
void hm_hud_rect(float x,float y,float w,float h,float shear,const float *c);
int hm_hud_image(const char *name,float x,float y,float w,float h,const float *c);
float hm_hud_text(const char *s,float x,float y,float size,int align,const float *c);
void hm_hud_ring(float cx,float cy,float r0,float r1,float fraction,const float *c);
void hm_hud_arc(float cx,float cy,float r0,float r1,float a0,float a1,const float *c);
void hm_hud_line(float x0,float y0,float x1,float y1,float w,const float *c);
enum { HM_MERCY, HM_HANZO, HM_HANZO1P_STATIC, HM_FP_RAISE, HM_FP_IDLE, HM_FP_DRAW, HM_FP_HOLD, HM_FP_RELEASE, HM_FP_MELEE, HM_FP_CLIMB, HM_FP_LUNGE, HM_FP_ULT };
#define HM_DRAW_SECONDS HZ_CHARGE_TIME
/* First-person viewmodel state. Visual only, driven by wall-clock time so it animates at
   the display rate; gameplay (charge, firing) stays in the 30 Hz tick. */
static struct { int clip; double start; long shots, melees, lunges; long player; int ready; } hm_fp;
static void hm_fp_set(int clip,double now){hm_fp.clip=clip;hm_fp.start=now;}
/* The nocked arrow. Overwatch draws it with the bow's own entity; the first-person bake records,
   per baked frame, where the string's nock and the bow grip are in camera space
   (heroes/<clip>.nock, tools/bake_overwatch.py) and the real arrow model is laid from the nock
   through the grip. No arrow once the string is released (pull 0). */
static int hm_nock(int clip,float t,float out[7]){
    static const char *nm[HM_FP_RELEASE+1]={0,0,0,"hanzo1p_raise","hanzo1p_idle","hanzo1p_draw","hanzo1p_hold","hanzo1p_release"};
    if(clip<HM_FP_RAISE||clip>HM_FP_RELEASE)return 0;
    return hm_nock_sample(nm[clip],t,out);
}
/* lens scale between the viewmodel's 103-degree lens and Halo's camera (set each first-person
   frame), and where the nocked arrow's head was last seen in the world, for the launch */
static float hm_fp_sx=1,hm_fp_sy=1;static real_point3d hm_fp_launch;static int hm_fp_launch_ok;
static void hm_fp_arrow(int clip,float t,const float *fm){
    float k[7],tip[3]={0,0,0},L[16],M[16],len;real_vector3d f,dir,left,u2,z;real_point3d o,head;int c,r,j;
    if(!hm_nock(clip,t,k)||k[6]<.5f)return;
    /* the real arrow model (its origin is the nock end, the head 0.92 m along it): nock in the
       string between the drawing fingers, shaft over the arrow rest on the riser above the bow hand */
    f.i=k[3]-k[0];f.j=k[4]-k[1];f.k=k[5]-k[2];len=hm_length(f);if(len<1e-4f)return;f.i/=len;f.j/=len;f.k/=len;dir=f;
    if(hm_skin_tip("hanzoarrow","rest",0,0,tip)&&tip[0]<0){f.i=-f.i;f.j=-f.j;f.k=-f.k;tip[0]=-tip[0];}
    z.i=z.j=0;z.k=1;cross_product3d(&z,&f,&left);len=hm_length(left);
    if(len<1e-3f){left.i=0;left.j=1;left.k=0;}else{left.i/=len;left.j/=len;left.k/=len;}
    cross_product3d(&f,&left,&u2);
    o.x=k[0];o.y=k[1];o.z=k[2];
    head=hm_add(o,dir,tip[0]>0?tip[0]:.92f/3.048f);
    {   /* the head's spot in the world as it appears on screen: where the shot starts from */
        real_vector3d cl;cross_product3d(&render.camera.up,&render.camera.forward,&cl);
        hm_fp_launch=hm_add(hm_add(hm_add(render.camera.position,render.camera.forward,head.x),cl,head.y*hm_fp_sx),render.camera.up,head.z*hm_fp_sy);
        hm_fp_launch_ok=1;
    }
    /* camera-space columns, then through the first-person lens matrix */
    L[0]=f.i;L[1]=f.j;L[2]=f.k;L[3]=0;L[4]=left.i;L[5]=left.j;L[6]=left.k;L[7]=0;L[8]=u2.i;L[9]=u2.j;L[10]=u2.k;L[11]=0;L[12]=o.x;L[13]=o.y;L[14]=o.z;L[15]=1;
    for(c=0;c<4;c++)for(r=0;r<4;r++){float v=0;for(j=0;j<4;j++)v+=fm[j*4+r]*L[c*4+j];M[c*4+r]=v;}
    hm_skin_draw("hanzoarrow","rest",M,0,0,1);
}
static void hm_fp_draw(const float *m){
    double now=hm_now(),t;float dur;int clip;
    if(!hm_fp.ready||hm_fp.player!=hm->player){hm_fp.ready=1;hm_fp.player=hm->player;hm_fp.shots=hm->shots;hm_fp.melees=hm->melees;hm_fp.lunges=hm->lunges;hm_fp_set(HM_FP_RAISE,now);}
    /* melee: Hanzo's own Overwatch 1P melee (bow strike, clip 2505), when its pack is baked */
    if(hm->melees!=hm_fp.melees){hm_fp.melees=hm->melees;if(hm_mesh_duration(HM_FP_MELEE)>0)hm_fp_set(HM_FP_MELEE,now);}
    /* Wall Climb: his Overwatch 1P climb (hands reaching up the wall, clip 7962) loops while climbing;
       Lunge: the Overwatch 1P lunge (53B9) once per lunge */
    if(hm->climbing&&hm_mesh_duration(HM_FP_CLIMB)>0){if(hm_fp.clip!=HM_FP_CLIMB)hm_fp_set(HM_FP_CLIMB,now);hm_fp.shots=hm->shots;}
    else if(hm_fp.clip==HM_FP_CLIMB)hm_fp_set(HM_FP_IDLE,now);
    if(hm->lunges!=hm_fp.lunges){hm_fp.lunges=hm->lunges;if(hm_mesh_duration(HM_FP_LUNGE)>0&&hm_fp.clip!=HM_FP_CLIMB)hm_fp_set(HM_FP_LUNGE,now);}
    /* Dragonstrike: his Overwatch 1P cast (0DE9) while the ult winds up */
    if(hm->dragon_cast>0&&hm_fp.clip!=HM_FP_ULT&&hm_mesh_duration(HM_FP_ULT)>0)hm_fp_set(HM_FP_ULT,now);
    if(hm_fp.clip==HM_FP_MELEE||hm_fp.clip==HM_FP_CLIMB||hm_fp.clip==HM_FP_LUNGE||hm_fp.clip==HM_FP_ULT){hm_fp.shots=hm->shots;}
    else if(hm->shots!=hm_fp.shots){hm_fp.shots=hm->shots;hm_fp_set(HM_FP_RELEASE,now);}
    else if(hm->draw>0 && hm_fp.clip!=HM_FP_DRAW && hm_fp.clip!=HM_FP_HOLD){
        /* start the draw part-way in if the charge is already under way */
        hm_fp_set(HM_FP_DRAW,now-hm->draw*HM_DRAW_SECONDS);
    }else if(hm->draw<=0 && (hm_fp.clip==HM_FP_DRAW||hm_fp.clip==HM_FP_HOLD))hm_fp_set(HM_FP_IDLE,now);
    t=now-hm_fp.start;clip=hm_fp.clip;dur=hm_mesh_duration(clip);
    if(clip==HM_FP_DRAW){
        if(dur>0){if(t>=HM_DRAW_SECONDS){hm_fp_set(HM_FP_HOLD,now);clip=HM_FP_HOLD;t=0;}else t=t/HM_DRAW_SECONDS*dur;}
    }else if(clip==HM_FP_RAISE||clip==HM_FP_RELEASE||clip==HM_FP_MELEE||clip==HM_FP_LUNGE||clip==HM_FP_ULT){
        if(dur<=0||t>=dur){hm_fp_set(HM_FP_IDLE,now);clip=HM_FP_IDLE;t=0;}
    }
    dur=hm_mesh_duration(clip);
    if(dur<=0){clip=HM_FP_IDLE;dur=hm_mesh_duration(clip);}
    if(dur<=0){hm_mesh_draw(HM_HANZO1P_STATIC,m,0,1);return;}
    if(clip!=HM_FP_IDLE&&clip!=HM_FP_HOLD&&clip!=HM_FP_CLIMB&&t>dur-.0005)t=dur-.0005; /* one-shots hold their last frame */
    hm_mesh_draw(clip,m,(float)t,1);
    hm_fp_arrow(clip,(float)t,m);
}
static void hm_clip(real_point3d p,float out[4]){
    real_point3d v;int j;matrix4x3_transform_point(&render.frustum.world_to_view,&p,&v);
    for(j=0;j<4;j++)out[j]=v.x*render.frustum.projection_matrix[0][j]+v.y*render.frustum.projection_matrix[1][j]+v.z*render.frustum.projection_matrix[2][j]+render.frustum.projection_matrix[3][j];
}
static void hm_columns(float m[16],real_point3d p,real_vector3d f,real_vector3d up){
    float q[4];real_vector3d left;int i,j;cross_product3d(&up,&f,&left);
    hm_clip(p,m+12);
    for(i=0;i<3;i++){real_point3d at=hm_add(p,i==0?f:i==1?left:up,1);hm_clip(at,q);for(j=0;j<4;j++)m[i*4+j]=q[j]-m[12+j];}
}
static void hm_mesh_at(int model,real_point3d p,real_vector3d f,real_vector3d up,float seconds,int first_person){
    float m[16];hm_columns(m,p,f,up);hm_mesh_draw(model,m,seconds,first_person);
}

/* ---- Overwatch-style HUD (real ability icons; layout after Overwatch's default HUD) ---- */
static void hm_ability_box(float x,float y,const char *icon,const char *key,float cooldown,int active,int count){
    float bg[4]={0,0,0,.42f},white[4]={1,1,1,.95f},dim[4]={1,1,1,.3f},blue[4]={.35f,.75f,1,.95f},label[4]={1,1,1,.75f};
    char txt[16];
    if(active){float glow[4]={.35f,.75f,1,.35f};hm_hud_rect(x-6,y-6,108,108,-.15f,glow);}
    hm_hud_rect(x,y,96,96,-.15f,bg);
    hm_hud_image(icon,x+10,y+10,76,76,cooldown>0?dim:active?blue:white);
    if(cooldown>0){snprintf(txt,sizeof(txt),"%d",(int)ceilf(cooldown));hm_hud_text(txt,x+48,y+24,48,1,white);}
    if(count>0){snprintf(txt,sizeof(txt),"%d",count);hm_hud_text(txt,x+92,y+56,36,2,blue);}
    hm_hud_text(key,x+48,y+104,26,1,label);
}
/* Overwatch kill feed, top right: [killer portrait/name] [ability] [victim portrait/name], your
   side in blue and the enemy's in red, your own kills on a brighter plate; newest on top, slides in,
   fades after 6 s. Under the crosshair, your eliminations: "ELIMINATED <NAME>". */
static float hm_text_w(const char *s,float size){static const float none[4]={0,0,0,0};return hm_hud_text(s,-4000,-4000,size,0,none);}
static const char *hm_portrait(const char *name){return !strcmp(name,"HANZO")?"h_0386FD":!strcmp(name,"MERCY")?"m_0385C3":NULL;}
static void hm_feed_side(float *x,const char *name,int ally,float y,float a,int left){
    /* one name block, drawn leftwards from *x: [portrait][NAME] with a team-colored edge */
    float blue[4]={.42f,.78f,1,a},red[4]={1,.32f,.3f,a},white[4]={1,1,1,a},edge[4];const char *pt=hm_portrait(name);float w=hm_text_w(name,26);
    memcpy(edge,ally?blue:red,sizeof(edge));
    if(left){hm_hud_rect(*x-4,y,4,40,0,edge);*x-=4;}
    *x-=w+10;hm_hud_text(name,*x+4,y+8,26,0,ally?white:red);
    if(pt){*x-=44;hm_hud_image(pt,*x,y+2,38,38,white);}
    if(!left){*x-=4;hm_hud_rect(*x,y,4,40,0,edge);}
}
static float hm_feed_side_w(const char *name){return 4+hm_text_w(name,26)+10+(hm_portrait(name)?44:0);}
static void hm_draw_feed(float W){
    int i;float y=24;
    for(i=0;i<HM_FEED;i++){
        struct hm_feed_entry *e=&hm_feed[i];float age,a,x,slide,total,plate[4]={0,0,0,0},white[4],gold[4]={1,.82f,.3f,1},red[4]={1,.3f,.25f,1};
        if(!e->tick)continue;
        age=(hm->ticks-e->tick)/30.f;if(age<0||age>6)continue;
        a=age>5.5f?(6-age)/.5f:1;slide=age<.15f?(1-age/.15f)*60:0;
        white[0]=white[1]=white[2]=1;white[3]=a;gold[3]=a;red[3]=a;
        x=W-24+slide;
        total=hm_feed_side_w(e->victim)+54+(e->killer[0]?hm_feed_side_w(e->killer):0);
        plate[3]=(e->you?.62f:.5f)*a;if(e->you){plate[0]=plate[1]=plate[2]=.16f;}
        hm_hud_rect(x-total-8,y,total+8,42,0,plate);
        hm_feed_side(&x,e->victim,e->vally,y,a,1);
        x-=8;
        {   /* what it was done with: the real ability icon (red for a critical hit, gold for an ult),
               or a plain arrow for a weapon kill, as Overwatch shows it */
            const float *c=e->ult?gold:e->crit?red:white;
            if(!e->icon&&!e->killer[0]){   /* no killer (a fall, an explosion nobody owns): Overwatch's skull */
                float cx=x-27,dark[4]={0,0,0,.85f*a};
                hm_hud_ring(cx,y+17,0,12,1,c);hm_hud_rect(cx-7,y+24,14,10,0,c);
                hm_hud_ring(cx-4.5f,y+18,0,3.6f,1,dark);hm_hud_ring(cx+4.5f,y+18,0,3.6f,1,dark);
                hm_hud_rect(cx-2.5f,y+28,1.6f,6,0,dark);hm_hud_rect(cx+1,y+28,1.6f,6,0,dark);
            }else if(!(e->icon&&hm_hud_image(e->icon,x-38,y+2,36,36,c))){
                hm_hud_rect(x-28,y+9,14,11,-.9f,c);hm_hud_rect(x-28,y+20,14,11,.9f,c);hm_hud_rect(x-40,y+18,16,4,0,c);   /* -> */
            }
            x-=46;
        }
        if(e->killer[0])hm_feed_side(&x,e->killer,e->kally,y,a,0);
        y+=48;
    }
}
static void hm_draw_elims(float W){
    int i;float y=600;
    for(i=0;i<3;i++){
        float age,a,s,w1,w2,white[4]={1,1,1,1},red[4]={1,.27f,.25f,1};
        if(!hm_elim[i].tick)continue;
        age=(hm->ticks-hm_elim[i].tick)/30.f;if(age<0||age>2.6f)continue;
        a=age>2.1f?(2.6f-age)/.5f:1;s=age<.12f?1.4f-age/.12f*.4f:1;white[3]=red[3]=a;
        w1=hm_text_w("ELIMINATED ",28*s);w2=hm_text_w(hm_elim[i].victim,28*s);
        {float sh[4]={0,0,0,.6f*a};   /* drop shadow so it reads over bright ground and sky */
         hm_hud_text("ELIMINATED ",W/2-(w1+w2)/2+2,y+2,28*s,0,sh);hm_hud_text(hm_elim[i].victim,W/2-(w1+w2)/2+w1+2,y+2,28*s,0,sh);}
        hm_hud_text("ELIMINATED ",W/2-(w1+w2)/2,y,28*s,0,white);
        hm_hud_text(hm_elim[i].victim,W/2-(w1+w2)/2+w1,y,28*s,0,red);
        y+=36;
    }
}
/* The vehicle you're in, for the Overwatch-style vehicle plate */
static const char *hm_vehicle_name(long def){
    static const struct {const char *tag,*name;} t[]={{"vehicles\\warthog\\warthog","WARTHOG"},{"vehicles\\rwarthog\\rwarthog","ROCKET WARTHOG"},
        {"vehicles\\scorpion\\scorpion","SCORPION"},{"vehicles\\ghost\\ghost","GHOST"},{"vehicles\\banshee\\banshee","BANSHEE"},
        {"vehicles\\c gun turret\\c gun turret","TURRET"},{"vehicles\\pelican\\pelican","PELICAN"}};
    static long cached_def=NONE;static const char *cached="VEHICLE";int k;
    if(def==cached_def)return cached;
    cached_def=def;cached="VEHICLE";
    for(k=0;k<(int)(sizeof(t)/sizeof(t[0]));k++)if(tag_loaded('vehi',t[k].tag)==def){cached=t[k].name;break;}
    return cached;
}
static void hm_draw_vehicle_plate(struct unit_datum *u,float W){
    struct unit_datum *v=unit_try_and_get(u->object.parent_object_index);   /* hm_unit only takes bipeds */
    float white[4]={1,1,1,.95f},label[4]={1,1,1,.75f},grey[4]={.2f,.2f,.2f,.6f},bg[4]={0,0,0,.45f},fill[4]={1,1,1,.95f};
    const char *seat;short s=u->unit.parent_seat_index;float hp;int i,n=10;
    if(!v)return;
    seat=s<0?"":unit_seat_is_driver(u->object.parent_object_index,s)?"DRIVER":unit_seat_is_gunner(u->object.parent_object_index,s)?"GUNNER":"PASSENGER";
    hp=hm_max(0,hm_min(1,v->object.body_vitality));
    if(hp<.35f){fill[1]=.35f;fill[2]=.3f;}
    /* campaign Warthogs can't be destroyed (no body vitality): no health bar for them */
    hm_hud_rect(W-470,hp>0?884:914,430,hp>0?118:88,-.2f,bg);
    hm_hud_text(hm_vehicle_name(v->definition_index),W-446,hp>0?896:926,40,0,white);
    hm_hud_text(seat,W-446,hp>0?942:972,24,0,label);
    if(hp>0)for(i=0;i<n;i++){float lo=i/(float)n,f=hm_min(1,hm_max(0,(hp-lo)*n));
        hm_hud_rect(W-446+i*38,974,34,14,-.3f,grey);
        if(f>0)hm_hud_rect(W-446+i*38,974,34*f,14,-.3f,fill);}
}
static void hm_draw_hud(struct unit_datum *u,int seated){
    float W,white[4]={1,1,1,.95f},grey[4]={.2f,.2f,.2f,.6f},blue[4]={.35f,.75f,1,.95f},gold[4]={1,.82f,.3f,.95f},
          shadow[4]={0,0,0,.55f},label[4]={1,1,1,.75f};
    float mb=object_get_maximum_body_vitality(hm->player,FALSE),ms=object_get_maximum_shield_vitality(hm->player,FALSE);
    float hp=hm_max(0,u->object.body_vitality)*mb/OW_HP,sh=hm_min(1,hm_max(0,u->object.shield_vitality))*ms/OW_HP,maxhp=(mb+ms)/OW_HP;
    char txt[32];int i,pips;
    if(!hm_hud_begin())return;
    W=hm_hud_width();
    /* low health: the screen edges pulse red, as in Overwatch */
    {float f=hm_test_fx?.12f:hm_hp_frac(u);if(f<.35f&&!hm->downed){int k;float in=(.35f-f)/.35f,p=.75f+.25f*sinf(hm->ticks*.35f);
        for(k=0;k<10;k++){float a=.55f*in*p*(1-k/10.f)*(1-k/10.f),c[4]={.8f,0,0,a},t=14;
            hm_hud_rect(k*t,k*t,W-2*k*t,t,0,c);hm_hud_rect(k*t,1080-(k+1)*t,W-2*k*t,t,0,c);
            hm_hud_rect(k*t,(k+1)*t,t,1080-2*(k+1)*t,0,c);hm_hud_rect(W-(k+1)*t,(k+1)*t,t,1080-2*(k+1)*t,0,c);}}}
    /* damage direction: a red arc around the crosshair toward whoever hit you */
    {int k;for(k=0;k<HM_DMGDIR;k++){float age=(hm->ticks-hm_dmg[k].tick)/30.f,c[4]={1,.16f,.12f,0};
        if(age<0||age>1.2f||!hm_dmg[k].tick)continue;
        c[3]=.85f*(age<.9f?1:(1.2f-age)/.3f);
        hm_hud_arc(W/2,540,170,186,hm_dmg[k].angle-.38f,hm_dmg[k].angle+.38f,c);}}
    /* crosshair: dot + ring, with the draw charge as an arc (not in a vehicle: no bow there) */
    if(!seated){hm_hud_ring(W/2,540,11,13.5f,1,shadow);hm_hud_ring(W/2,540,11.5f,13,1,white);
    hm_hud_rect(W/2-2,538,4,4,0,white);}
    if(seated){}else if(hm->draw>0)hm_hud_ring(W/2,540,18,21,hm->draw,hm->draw>=1?gold:white);
    if(hm->storm_left)hm_hud_ring(W/2,540,18,21,hm->storm_left/(float)HZ_STORM_ARROWS,blue);
    {   /* hit marker */
        float age=(hm->ticks-hm_hit_tick)/30.f;
        if(age>=0&&age<.25f){
            float a=1-age/.25f,r0=hm_hit_kill?16:hm_hit_crit?14:12,r1=hm_hit_kill?36:hm_hit_crit?30:24,w=hm_hit_kill?4.5f:3.5f,
                  c[4]={1,1,1,a},sh[4]={0,0,0,.45f*a};int k;
            if(hm_hit_crit||hm_hit_kill){c[1]=.24f;c[2]=.2f;}
            for(k=0;k<4;k++){float dx=(k&1)?1:-1,dy=(k&2)?1:-1,s=.7071f;
                hm_hud_line(W/2+dx*r0*s+1,540+dy*r0*s+1,W/2+dx*r1*s+1,540+dy*r1*s+1,w+1.5f,sh);
                hm_hud_line(W/2+dx*r0*s,540+dy*r0*s,W/2+dx*r1*s,540+dy*r1*s,w,c);}
        }
    }
    /* bottom left, as in Overwatch 2: the hero's HUD portrait, health number, 25-HP pips */
    hm_hud_image("h_044CF1",28,846,160,160,white);
    pips=(int)(maxhp/25.f+.5f);
    for(i=0;i<pips;i++){
        float lo=i*25.f,*c=grey;float fill;
        if(lo<hp){c=white;fill=hm_min(1,(hp-lo)/25.f);}else if(lo<hp+sh){c=blue;fill=hm_min(1,(hp+sh-lo)/25.f);}else fill=0;
        hm_hud_rect(196+i*30,968,26,16,-.3f,grey);
        if(fill>0)hm_hud_rect(196+i*30,968,26*fill,16,-.3f,c);
    }
    if(hm->mode==1||hm->mode==2){   /* Mercy's beam on you: her staff icon, gold healing / blue boosting */
        float pulse=.75f+.25f*sinf(hm->ticks*.3f),c[4];
        if(hm->mode==1){c[0]=1;c[1]=.82f;c[2]=.3f;}else{c[0]=.35f;c[1]=.75f;c[2]=1;}c[3]=pulse;
        {   /* a small status plate above the health number: her staff icon and what the beam is doing */
            const char *lbl=hm->mode==1?"HEALING":"DAMAGE BOOST +30%";float bg[4]={0,0,0,.5f},w=hm_text_w(lbl,24)+60;
            hm_hud_rect(196,826,w,38,-.2f,bg);hm_hud_image("m_staff",200,826,38,38,c);hm_hud_text(lbl,244,833,24,0,c);
        }
    }
    snprintf(txt,sizeof(txt),"%d",(int)ceilf(hp+sh));
    {float w=hm_hud_text(txt,198,892,68,0,white);snprintf(txt,sizeof(txt),"/%d",(int)(maxhp+.5f));hm_hud_text(txt,204+w,920,32,0,label);}
    /* top left, like Overwatch's team bar: your Mercy and her Valkyrie charge */
    if(hm_alive(hm_unit(hm->mercy))){
        float f=hm->mercy_ult/MC_VALK_COST,cx=70,cy=70;int ready=f>=1,active=hm->valk_time>0;
        hm_hud_ring(cx,cy,26,33,1,shadow);hm_hud_ring(cx,cy,27,32,active?hm->valk_time/MC_VALK_TIME:f,ready||active?gold:white);
        if(active)hm_hud_text("VALKYRIE",cx+46,cy-20,30,0,gold);
        else{snprintf(txt,sizeof(txt),"%d%%",(int)(f*100));hm_hud_text(txt,cx,cy-14,24,1,ready?gold:white);}
        hm_hud_text("MERCY",cx+46,cy+6,26,0,label);
    }
    /* (Mercy's beam is shown by the beam itself; the Caduceus ability icon that sat over the
       health bar read as a scribble and isn't what Overwatch shows there, so it's gone) */
    /* down: the world dims; Mercy's Resurrect icon fills as she casts */
    if(hm->downed){
        float dim[4]={0,0,0,.5f},cx=W/2,cy=420;
        hm_hud_rect(0,0,W,1080,0,dim);
        hm_hud_ring(cx,cy,58,66,1,shadow);
        if(hm->res_cast>0)hm_hud_ring(cx,cy,58,66,hm_min(1,hm->res_cast/MC_RES_CAST),gold);
        hm_hud_image("m_res",cx-40,cy-40,80,80,hm->res_cast>0?gold:white);
    }
    /* abilities, bottom right */
    /* abilities at the bottom right (the Storm Bow weapon glyph that sat at the far right read
       as a scribble over the viewmodel; removed) */
    if(seated)hm_draw_vehicle_plate(u,W);   /* in a vehicle the abilities give way to the vehicle's plate */
    else{
    hm_ability_box(W-310,880,"storm","E",hm->storm_left?0:hm->cd_storm,hm->storm_left>0,hm->storm_left);
    hm_ability_box(W-430,880,"sonic","SHIFT",hm->cd_sonic,hm->sonic_ready||hm->sonic_time>0,0);
    hm_ability_box(W-550,880,"lunge","SPACE",hm->cd_lunge,0,0);
    }
    /* ultimate, bottom center */
    {
        float cx=W/2,cy=960,frac=hm->ult/HZ_ULT_COST;
        hm_hud_ring(cx,cy,50,62,1,shadow);
        if(frac>=1||hm->dragon_cast>0||hm->dragon_time>0){
            hm_hud_ring(cx,cy,50,62,1,gold);hm_hud_image("dragon",cx-38,cy-38,76,76,white);hm_hud_text("Q",cx,cy+68,30,1,white);
        }else{
            hm_hud_ring(cx,cy,52,60,frac,blue);
            snprintf(txt,sizeof(txt),"%d%%",(int)(frac*100));hm_hud_text(txt,cx,cy-24,46,1,white);
        }
    }
    hm_draw_elims(W);
    hm_draw_feed(W);
    hm_hud_end();
}
/* Draw a baked Overwatch prop (arrow, spirit dragon) so its tip (heroes/<name>.tip, the end
   with the detail: arrowhead, dragon head) sits on `at` and points along `dir`. `up` may be
   NULL (world up). mode: 0 lit, 2 additive. Returns 0 if the model isn't there. */
static float hm_prop_sx=1;   /* stretch along the prop's length (1 = as modelled), tip stays put */
static int hm_prop_at(const char *name,const char *clip,float seconds,int loop,int mode,real_point3d at,real_vector3d dir,const real_vector3d *up){
    float tip[3]={0,0,0},m[16];real_vector3d f=dir,left,u2,z;real_point3d o;float len;
    if(hm_skin_tip(name,"rest",0,0,tip)&&tip[0]<0){f.i=-f.i;f.j=-f.j;f.k=-f.k;tip[0]=-tip[0];}   /* model points down -x */
    if(up)z=*up;else{z.i=z.j=0;z.k=1;}
    cross_product3d(&z,&f,&left);len=hm_length(left);
    if(len<1e-3f){left.i=0;left.j=1;left.k=0;}else{left.i/=len;left.j/=len;left.k/=len;}
    cross_product3d(&f,&left,&u2);
    /* tip in model space is (x forward, y left, z up); with -x models the left axis flips too */
    o=hm_add(hm_add(hm_add(at,dir,-tip[0]*hm_prop_sx),left,-tip[1]),u2,-tip[2]);
    hm_columns(m,o,f,u2);{int k;for(k=0;k<4;k++)m[k]*=hm_prop_sx;}
    return hm_skin_draw(name,clip,m,seconds,loop,mode);
}
/* Mercy, animated with her own Overwatch clips: idle with the Caduceus Staff, staff run,
   Guardian Angel flight (launch clip, held on its last frame while flying) and hover.
   The state comes from how fast she is actually moving; the static mesh is the fallback. */
static void hm_preload(void){
    static const char *mc[]={"idle","run","hover"};int k;
    for(k=HM_FP_RAISE;k<=HM_FP_ULT;k++)hm_mesh_duration(k);
    for(k=0;k<3;k++){hm_skin_duration("mercy",mc[k]);hm_skin_duration("mercyb",mc[k]);}
    hm_skin_duration("hanzo","crouch");
    hm_have_hanzo=hm_skin_duration("hanzo","idle")>0&&hm_skin_duration("hanzo","run")>0;
    fprintf(stderr,"[HM] Hanzo third-person body %s\n",hm_have_hanzo?"loaded (replaces Master Chief in cutscenes)":"missing");
}
/* Hanzo's own third-person body (model 0A17): standing idle 265C (bow lowered at his side) and his
   run 0B05, picked from assets/imported/hanzo-survey. Clip by how fast the body actually moves. */
static struct { long index; int used; real_point3d last; double prev, start; float speed, t; const char *clip; } hm_hz[4];
static int hm_hanzo_draw_at(long index,real_point3d at,real_vector3d f,const char *force){
    real_vector3d up={0,0,1};float c[16],rate=1;double now=hm_now(),dt;int k,slot=-1;const char *clip;
    for(k=0;k<4;k++)if(hm_hz[k].used&&hm_hz[k].index==index){slot=k;break;}
    if(slot<0){for(k=0;k<4&&slot<0;k++)if(!hm_hz[k].used||now-hm_hz[k].prev>2)slot=k;if(slot<0)slot=0;
        memset(&hm_hz[slot],0,sizeof(hm_hz[slot]));hm_hz[slot].used=1;hm_hz[slot].index=index;hm_hz[slot].last=at;hm_hz[slot].prev=now;
        fprintf(stderr,"[HM] Hanzo body drawn for object %ld at %.1f %.1f %.1f\n",index,at.x,at.y,at.z);}
    dt=now-hm_hz[slot].prev;
    if(dt>.001&&dt<.5){float v=hm_length(hm_sub(at,hm_hz[slot].last))/(float)dt/OW_M;   /* m/s */
        if(v<40)hm_hz[slot].speed=hm_hz[slot].speed*.8f+v*.2f;}
    hm_hz[slot].last=at;hm_hz[slot].prev=now;
    clip=force?force:hm_hz[slot].speed>(hm_hz[slot].clip&&!strcmp(hm_hz[slot].clip,"run")?.8f:1.6f)?"run":"idle";
    if(!hm_hz[slot].clip||strcmp(clip,hm_hz[slot].clip)){hm_hz[slot].clip=clip;hm_hz[slot].t=0;}
    if(!strcmp(clip,"run"))rate=hm_max(.5f,hm_min(1.6f,hm_hz[slot].speed/5.5f));   /* Hanzo runs 5.5 m/s in Overwatch */
    if(dt>0&&dt<.1)hm_hz[slot].t+=(float)dt*rate;
    f.k=0;if(hm_length(f)<.01f){f.i=1;f.j=0;}f=hm_normal(f);
    hm_columns(c,at,f,up);
    return hm_skin_draw("hanzo",clip,c,hm_hz[slot].t,1,0);
}
static int hm_hanzo_draw(struct unit_datum *u,long index){
    /* seated in a vehicle (a Warthog, the Pelican): Hanzo has no sitting animation, so he holds the
       first frame of his crouch (0C97), pelvis on the seat's pelvis, facing the vehicle's way */
    if(u->object.parent_object_index!=NONE){
        struct object_datum *v=object_try_and_get(u->object.parent_object_index);real_matrix4x3 *nm=object_get_node_matrices(index);
        real_point3d at;real_vector3d f,up;float c[16];
        if(!v||!nm)return 0;
        at=nm[0].position;at.z-=.3f*OW_M;f=v->object.forward;up=v->object.up;   /* crouch pelvis is 0.56 m up; sit him a little higher so his head clears the dash */
        if(hm_length(f)<.5f){f=u->object.forward;}
        hm_columns(c,at,f,up);
        {static int logged;int r=hm_skin_draw("hanzo","crouch",c,0,0,0);
            if(!logged){logged=1;fprintf(stderr,"[HM] seated hanzo draw=%d at %.2f %.2f %.2f\n",r,at.x,at.y,at.z);}
            return r;}
    }
    return hm_hanzo_draw_at(index,u->object.position,u->object.forward,NULL);
}
static void hm_cinematic_draw(void){
    struct object_iterator it;struct unit_datum *t;
    if(!hm_have_hanzo)return;
    object_iterator_new(&it,_object_mask_biped,0);
    while((t=object_iterator_next(&it))!=NULL){
        if(!hm_cine_hanzo(it.index)||TEST_FLAG(t->object.flags,_object_invisible_bit))continue;
        hm_hanzo_draw(t,it.index);
    }
}
static struct { real_point3d last; long tick; float speed; const char *clip; double start, prev; float t; } hm_mv;
static void hm_mercy_draw(struct unit_datum *m,real_vector3d up){
    float c[16],t;double now=hm_now();const char *clip;int loop=1;real_point3d at=m->object.position;
    if(hm_mv.tick!=hm->ticks){
        long dt=hm->ticks-hm_mv.tick;
        if(dt>0&&dt<10){float v=hm_length(hm_sub(m->object.position,hm_mv.last))/dt;if(v<OW_PER_TICK(40.f))hm_mv.speed=hm_mv.speed*.6f+v*.4f;}
        hm_mv.last=m->object.position;hm_mv.tick=hm->ticks;
    }
    /* her pose follows what she is doing, not how fast she moves: flying (Guardian Angel, flying to
       a downed ally) and gliding (Angelic Descent) use her wings-out hover. The extracted Guardian
       Angel clip (0847) ends lying on her back - Overwatch pitches its root at the target, which
       this skeleton doesn't carry - so it isn't used. */
    if(hm->valk_time>0){clip="hover";at.z+=HM_VALK_LIFT;}   /* Valkyrie: airborne, wings spread */
    else{
        struct biped_datum *mb=biped_try_and_get(hm->mercy);int air=mb&&TEST_FLAG(mb->biped.flags,_biped_airborne_bit)&&m->object.translational_velocity.k<-OW_PER_TICK(1.5f);
        {int running=hm_mv.clip&&!strcmp(hm_mv.clip,"run");   /* hysteresis: a slow walk (1.3-1.8 m/s) flickered run/idle every few frames */
         clip=(hm->mercy_fly||air)?"hover":hm_mv.speed>OW_PER_TICK(running?.7f:1.5f)?"run":"idle";}
    }
    if(!hm_mv.clip||strcmp(clip,hm_mv.clip)){hm_mv.clip=clip;hm_mv.start=now;hm_mv.t=0;fprintf(stderr,"[HM] Mercy anim %s (%.1f m/s)\n",clip,hm_mv.speed/OW_PER_TICK(1.f));}
    if(!strcmp(clip,"ga"))loop=0;
    {   /* the run cycle plays at the speed she actually covers ground, so her feet don't slide */
        float dt=(float)(now-hm_mv.prev),rate=1;hm_mv.prev=now;if(dt<0||dt>.1f)dt=0;
        if(!strcmp(clip,"run"))rate=hm_max(.5f,hm_min(1.8f,hm_mv.speed/OW_PER_TICK(3.5f)));   /* clip 0993: feet sweep back at 3.5 m/s */
        hm_mv.t+=dt*rate;t=hm_mv.t;
    }
    /* Guardian Angel's flight pose is laid out around her middle (the body pitches forward and
       hangs up to 0.65 m below the origin), so lift her into the air while it plays */
    if(!strcmp(clip,"ga"))at.z+=hm_min(1.f,t/.4f)*.8f*OW_M;
    hm_columns(c,at,m->object.forward,up);
    /* the pistol version of her (Caduceus Blaster in hand, her blaster idle/run) while she shoots */
    if(!(hm->mercy_gun&&hm_skin_draw("mercyb",clip,c,t,loop,0))&&!hm_skin_draw("mercy",clip,c,t,loop,0))hm_mesh_draw(HM_MERCY,c,hm->ticks/30.f,0);
    if(hm->gun_flash>0){   /* a blaster bolt from the muzzle to where it lands */
        float tip[3],a[3],b[3],e[3],wm[16],bolt[4]={1,.85f,.35f,1};real_point3d o,cp=render.camera.position;real_vector3d left,x,z;
        cross_product3d(&up,&m->object.forward,&left);
        if(hm_skin_tip("mercyb",clip,t,loop,tip)){a[0]=at.x+m->object.forward.i*tip[0]+left.i*tip[1]+up.i*tip[2];a[1]=at.y+m->object.forward.j*tip[0]+left.j*tip[1]+up.j*tip[2];a[2]=at.z+m->object.forward.k*tip[0]+left.k*tip[1]+up.k*tip[2];}
        else{a[0]=hm->gun_from.x;a[1]=hm->gun_from.y;a[2]=hm->gun_from.z;}
        b[0]=hm->gun_to.x;b[1]=hm->gun_to.y;b[2]=hm->gun_to.z;e[0]=cp.x;e[1]=cp.y;e[2]=cp.z;
        o.x=o.y=o.z=0;x.i=1;x.j=x.k=0;z.i=z.j=0;z.k=1;hm_columns(wm,o,x,z);
        hm_beam_draw(wm,a,b,e,bolt,(float)now,.018f);
    }
    /* Caduceus Staff beam: gold heal, blue damage boost, from the staff's tip to you */
    if(hm->mode||(hm->downed&&hm->res_cast>0)){
        float tip[3],a[3],b[3],e[3],wm[16],gold[4]={1,.72f,.25f,1},blue[4]={.3f,.62f,1,1};
        real_point3d cam,o;real_vector3d left,x,z;
        cross_product3d(&up,&m->object.forward,&left);
        if(hm_skin_tip("mercy",clip,t,loop,tip)){
            a[0]=at.x+m->object.forward.i*tip[0]+left.i*tip[1]+up.i*tip[2];
            a[1]=at.y+m->object.forward.j*tip[0]+left.j*tip[1]+up.j*tip[2];
            a[2]=at.z+m->object.forward.k*tip[0]+left.k*tip[1]+up.k*tip[2];
        }else{a[0]=at.x;a[1]=at.y;a[2]=at.z+.55f;}
        unit_get_camera_position(hm->player,&cam);
        {real_vector3d look,to;float n,ahead;player_control_get_facing_direction(0,&look);   /* end just in front of your chest, so it reads like Overwatch's */
         b[0]=cam.x+look.i*.14f;b[1]=cam.y+look.j*.14f;b[2]=cam.z+look.k*.14f-.13f;
         /* she's beside or behind you (or above you in flight): the beam meets your body from her side,
            below the view, instead of cutting a huge streak across the screen past the camera */
         to.i=a[0]-cam.x;to.j=a[1]-cam.y;to.k=a[2]-cam.z;n=hm_length(to);ahead=n>.001f?(to.i*look.i+to.j*look.j+to.k*look.k)/n:1;
         if(ahead<.35f){   /* ends just behind your shoulder on her side, so the line never crosses the view */
             real_vector3d fl=look;fl.k=0;fl=hm_normal(fl);to.k=0;to=hm_normal(to);
             b[0]=cam.x+to.i*.05f-fl.i*.12f;b[1]=cam.y+to.j*.05f-fl.j*.12f;b[2]=cam.z-.15f;}}
        e[0]=cam.x;e[1]=cam.y;e[2]=cam.z;
        o.x=o.y=o.z=0;x.i=1;x.j=x.k=0;z.i=z.j=0;z.k=1;hm_columns(wm,o,x,z);
        if(hm->downed){b[0]=hm->down_at.x;b[1]=hm->down_at.y;b[2]=hm->down_at.z+.25f;
            hm_beam_draw(wm,a,b,e,gold,(float)now,.06f);}
        else{   /* full width out at her end, thinner for the last metre at yours: a constant-width
                   beam right under the camera filled a big part of the screen */
            float mid[3],l=hm_max(.001f,sqrtf((a[0]-b[0])*(a[0]-b[0])+(a[1]-b[1])*(a[1]-b[1])+(a[2]-b[2])*(a[2]-b[2]))),k=hm_min(1,.33f/l);
            const float *col=hm->mode==2?blue:gold;
            mid[0]=b[0]+(a[0]-b[0])*k;mid[1]=b[1]+(a[1]-b[1])*k;mid[2]=b[2]+(a[2]-b[2])*k;
            hm_beam_draw(wm,a,mid,e,col,(float)now,.045f);hm_beam_draw(wm,mid,b,e,col,(float)now,.02f);
        }
    }
    if(hm_chain_n>0){   /* Valkyrie's chained beams, staff tip to each ally she's healing */
        float tip[3],a[3],e[3],wm[16],gold[4]={1,.72f,.25f,.85f};int k;real_point3d o;real_vector3d left,x,z;
        cross_product3d(&up,&m->object.forward,&left);
        if(hm_skin_tip("mercy",clip,t,loop,tip)){
            a[0]=at.x+m->object.forward.i*tip[0]+left.i*tip[1]+up.i*tip[2];
            a[1]=at.y+m->object.forward.j*tip[0]+left.j*tip[1]+up.j*tip[2];
            a[2]=at.z+m->object.forward.k*tip[0]+left.k*tip[1]+up.k*tip[2];
        }else{a[0]=at.x;a[1]=at.y;a[2]=at.z+.55f;}
        e[0]=render.camera.position.x;e[1]=render.camera.position.y;e[2]=render.camera.position.z;
        o.x=o.y=o.z=0;x.i=1;x.j=x.k=0;z.i=z.j=0;z.k=1;hm_columns(wm,o,x,z);
        for(k=0;k<hm_chain_n;k++){struct object_datum *ob=object_try_and_get(hm_chain[k]);float b[3];
            if(!ob)continue;b[0]=ob->object.position.x;b[1]=ob->object.position.y;b[2]=ob->object.position.z+.3f;
            hm_beam_draw(wm,a,b,e,gold,(float)now,.03f);}
    }
}
void hm_render(void){
    struct unit_datum *u,*m;real_vector3d up;int i;
    real_argb_color gold={1,1,.8f,.2f};
    if(!hm_enabled()||render.local_player_index!=0)return;
    {   /* load every first-person clip, Mercy's poses and Hanzo's body once, up front (also before the
           opening cutscene, where Hanzo replaces Chief), so nothing stalls a frame reading its pack */
        static int pre;
        if(!pre){pre=1;hm_gl_guarded(hm_preload);}
    }
    if(cinematic_in_progress()){hm_cinematic_draw();return;}
    u=hm_unit(hm->player);if(!hm_alive(u))return;m=hm_unit(hm->mercy);up.i=up.j=0;up.k=1;
    if(hm_alive(m)){
        hm_mercy_draw(m,up);
        if(getenv("HALO_HM_TEST")&&hm->test_stage==7&&hm_have_hanzo){
            /* hidden test showcase: Hanzo's cutscene body beside Mercy, facing the camera - idle,
               then his run - so the screenshots show it (cutscene cameras rarely frame Chief) */
            real_vector3d tc=hm_sub(render.camera.position,m->object.position),side;real_point3d at;
            tc.k=0;tc=hm_normal(tc);side.i=-tc.j;side.j=tc.i;side.k=0;at=hm_add(m->object.position,side,1.3f*OW_M);
            hm_hanzo_draw_at(-2,at,tc,hm->ticks-hm->test_tick>90?"run":"idle");
        }
    }
    for(i=0;i<HM_ARROWS;i++)if(hm->arrows[i].live){
        /* Hanzo's own arrow model, tip on the arrow's position, pointing along its flight. In first
           person a fresh shot leaves from the arrow on your bow and joins its true path within
           2 ticks, so you see it fly out instead of it appearing metres ahead. */
        real_point3d p=hm->arrows[i].p;float sub=0;
        {   /* smooth flight: the game moves arrows 30 times a second (a full-draw arrow jumps 3.7 m a
               step), the screen draws far more often - so each frame the arrow is carried on along
               its flight (and its drop) for the time since the last step, instead of stuttering */
            float dt=(float)(hm_now()-hm_tick_wall);real_vector3d v=hm->arrows[i].v;
            if(dt<0)dt=0;if(dt>HM_DT*1.5f)dt=HM_DT*1.5f;sub=dt/HM_DT;
            p.x+=v.i*dt;p.y+=v.j*dt;p.z+=v.k*dt-.5f*HZ_ARROW_GRAVITY*OW_M*dt*dt;
        }
        if(!hm->arrows[i].vis){hm->arrows[i].vis=1+(hm_fp_launch_ok&&hm->arrows[i].owner==hm->player&&director_get_perspective(0)==_director_perspective_first_person);hm->arrows[i].vis0=hm_fp_launch;}
        if(hm->arrows[i].vis==2&&hm->arrows[i].age+sub<2){float s=(hm->arrows[i].age+sub)/2.f;   /* 2 ticks: the 6-tick blend made shots look late */
           p.x=hm->arrows[i].vis0.x+(p.x-hm->arrows[i].vis0.x)*s;p.y=hm->arrows[i].vis0.y+(p.y-hm->arrows[i].vis0.y)*s;p.z=hm->arrows[i].vis0.z+(p.z-hm->arrows[i].vis0.z)*s;}
        {   /* a light streak behind it (Overwatch's arrows trail one), so a shot flying straight
               away from you still reads; it starts at your bow while the arrow is leaving it */
            float wm2[16],ta[3],tb[3],tc[3],col[4]={.85f,.95f,1,.55f},L;real_point3d o0,cp;real_vector3d X,Z,d=hm_normal(hm->arrows[i].v);
            L=hm->arrows[i].vis==2?hm_length(hm_sub(p,hm->arrows[i].vis0)):(hm->arrows[i].age+1)*hm_length(hm->arrows[i].v)*HM_DT;
            L=hm_min(L,3.f/3.048f);
            ta[0]=p.x-d.i*L;ta[1]=p.y-d.j*L;ta[2]=p.z-d.k*L;tb[0]=p.x;tb[1]=p.y;tb[2]=p.z;
            cp=render.camera.position;tc[0]=cp.x;tc[1]=cp.y;tc[2]=cp.z;
            o0.x=o0.y=o0.z=0;X.i=1;X.j=X.k=0;Z.i=Z.j=0;Z.k=1;hm_columns(wm2,o0,X,Z);
            hm_beam_draw(wm2,ta,tb,tc,col,(float)hm_now(),.012f);
        }
        if(!hm_prop_at("hanzoarrow","rest",0,0,0,p,hm_normal(hm->arrows[i].v),0)){
            real_argb_color storm={1,.35f,.75f,1},sonic={1,.9f,.3f,.3f};
            real_point3d tail=hm_add(p,hm_normal(hm->arrows[i].v),hm->arrows[i].kind==HM_ARROW_STORM?-.6f:-.25f);
            render_debug_line(TRUE,&tail,&p,hm->arrows[i].kind==HM_ARROW_STORM?&storm:hm->arrows[i].kind==HM_ARROW_SONIC?&sonic:&gold);
        }
    }
    /* Sonic Arrow: the arrow itself stays stuck where it hit (Overwatch's arrow model, along its
       flight), sends a scan ring out every second, and enemies within its 9 m are marked red. */
    if(hm->sonic_time>0){
        struct object_iterator it;struct unit_datum *t;double now=hm_now();
        float wm[16],e[3],ring[4]={1,.25f,.2f,.9f},scan[4]={1,.85f,.4f,.7f};real_point3d o0,cp=render.camera.position;real_vector3d X,Z;
        o0.x=o0.y=o0.z=0;X.i=1;X.j=X.k=0;Z.i=Z.j=0;Z.k=1;hm_columns(wm,o0,X,Z);e[0]=cp.x;e[1]=cp.y;e[2]=cp.z;
        hm_prop_at("hanzoarrow","rest",0,0,0,hm->sonic_point,hm->sonic_dir,0);
        {   /* the scan ring grows from the arrow to 9 m over the second between pulses */
            float r=(float)fmod(now,1.0)*HZ_SONIC_RADIUS*OW_M;int k;
            for(k=0;k<24;k++){float a0=k*.2618f,a1=(k+1)*.2618f,p0[3],p1[3];
                p0[0]=hm->sonic_point.x+cosf(a0)*r;p0[1]=hm->sonic_point.y+sinf(a0)*r;p0[2]=hm->sonic_point.z+.02f;
                p1[0]=hm->sonic_point.x+cosf(a1)*r;p1[1]=hm->sonic_point.y+sinf(a1)*r;p1[2]=hm->sonic_point.z+.02f;
                hm_beam_draw(wm,p0,p1,e,scan,(float)now,.01f);}
        }
        object_iterator_new(&it,_object_mask_unit,0);
        while((t=object_iterator_next(&it))!=NULL){
            real_point3d h,f;float a[3],b[3],r;int k;
            if(!hm_is_enemy(it.index)||!hm_alive(t))continue;
            if(hm_length(hm_sub(t->object.position,hm->sonic_point))/OW_M>HZ_SONIC_RADIUS)continue;
            /* revealed, as Overwatch shows it: the enemy's body traced in red through walls - a glowing
               line along every bone of its Halo skeleton (node matrices, parent links from its model) */
            {
                struct object_datum *ob=object_try_and_get(it.index);struct object_definition *od;struct hm_model_head *mdl;real_matrix4x3 *nm;short n;
                float glow[4]={1,.18f,.12f,.95f};int drawn=0;
                if(ob&&(od=object_definition_get(ob->definition_index))&&od->object.model.index!=NONE&&(nm=object_get_node_matrices(it.index))!=NULL){
                    mdl=(struct hm_model_head *)tag_get('mode',od->object.model.index);
                    hm_beam_xray(1);
                    for(n=0;n<mdl->nodes.count&&n<64;n++){
                        struct hm_model_node *nd=TAG_BLOCK_GET_ELEMENT(&mdl->nodes,n,struct hm_model_node);
                        if(nd->parent<0||nd->parent>=mdl->nodes.count)continue;
                        a[0]=nm[n].position.x;a[1]=nm[n].position.y;a[2]=nm[n].position.z;
                        b[0]=nm[nd->parent].position.x;b[1]=nm[nd->parent].position.y;b[2]=nm[nd->parent].position.z;
                        hm_beam_draw(wm,a,b,e,glow,(float)now,.045f);drawn++;
                    }
                    unit_get_head_position(it.index,&h);
                    for(k=0;k<12;k++){float a0=k*.5236f,a1=(k+1)*.5236f;r=.06f;   /* head */
                        a[0]=h.x+cosf(a0)*r;a[1]=h.y+sinf(a0)*r;a[2]=h.z+.02f;b[0]=h.x+cosf(a1)*r;b[1]=h.y+sinf(a1)*r;b[2]=h.z+.02f;
                        hm_beam_draw(wm,a,b,e,glow,(float)now,.03f);}
                    hm_beam_xray(0);
                }
                if(!drawn){   /* no skeleton: the old marker, a ring at the waist and a line up the body */
                    unit_get_head_position(it.index,&h);f=t->object.position;r=t->object.bounding_sphere_radius*.55f;
                    hm_beam_xray(1);
                    for(k=0;k<16;k++){float a0=k*.3927f,a1=(k+1)*.3927f,zc=(f.z+h.z)*.5f;
                        a[0]=f.x+cosf(a0)*r;a[1]=f.y+sinf(a0)*r;a[2]=zc;b[0]=f.x+cosf(a1)*r;b[1]=f.y+sinf(a1)*r;b[2]=zc;
                        hm_beam_draw(wm,a,b,e,ring,(float)now,.012f);}
                    a[0]=f.x;a[1]=f.y;a[2]=f.z;b[0]=h.x;b[1]=h.y;b[2]=h.z+.05f;hm_beam_draw(wm,a,b,e,ring,(float)now,.05f);
                    hm_beam_xray(0);
                }
            }
        }
    }
    /* Dragonstrike: Overwatch's spirit dragon model twice, heads on the strike's front,
       coiling round the path (additive, like the game's glow). Debug spirals if it's missing. */
    if(hm->dragon_time>0){
        static double born;static float last=0;double now=hm_now();int side,drawn=0;
        real_vector3d f=hm->dragon_dir,l,z;l.i=-f.j;l.j=f.i;l.k=0;
        if(hm_length(l)<.05f){l.i=0;l.j=1;l.k=0;}l=hm_normal(l);
        cross_product3d(&f,&l,&z);z=hm_normal(z);   /* "up" across the path, so a strike aimed up or down coils round its own line */
        if(hm->dragon_time>last+.01f)born=now-(HZ_DRAGON_LIFE-hm->dragon_time);   /* a new strike */
        last=hm->dragon_time;
        for(side=0;side<2;side++){
            float roll=side*3.14159f+(float)(now-born)*1.6f;real_vector3d upr;
            upr.i=z.i*cosf(roll)+l.i*sinf(roll);upr.j=z.j*cosf(roll)+l.j*sinf(roll);upr.k=z.k*cosf(roll)+l.k*sinf(roll);
            /* the dragons pour out of the cast point: their bodies (40 m long) only reach back to where
               the arrow left your bow, instead of trailing 40 m behind and through you */
            hm_prop_sx=hm_max(.04f,hm_min(1.f,hm_length(hm_sub(hm->dragon_p,hm->dragon_start))/(38.f*OW_M)));
            drawn+=hm_prop_at("hanzodragon","a",(float)(now-born),1,2,hm->dragon_p,f,&upr);
            hm_prop_sx=1;
        }
        if(!drawn){
            real_argb_color dragon={1,.25f,.65f,1};int k;real_vector3d up2;up2.i=up2.j=0;up2.k=1;
            for(side=0;side<2;side++)for(k=0;k<40;k++){
                float a0=(hm->ticks*.35f+k*.45f)+side*3.14159f,a1=a0+.45f,r=HZ_DRAGON_INNER*OW_M*.6f;
                real_point3d p0=hm_add(hm->dragon_p,f,-k*.08f),p1=hm_add(hm->dragon_p,f,-(k+1)*.08f);
                p0=hm_add(hm_add(p0,l,cosf(a0)*r),up2,sinf(a0)*r);p1=hm_add(hm_add(p1,l,cosf(a1)*r),up2,sinf(a1)*r);
                render_debug_line(TRUE,&p0,&p1,&dragon);
            }
        }
    }
    if(u->object.parent_object_index!=NONE){
        /* in a vehicle: Halo's vehicle camera; Hanzo is drawn in the seat when the camera is outside
           him, and the Overwatch HUD stays up with a vehicle plate where the abilities were */
        if(hm_have_hanzo&&director_get_perspective(0)!=_director_perspective_first_person)hm_hanzo_draw(u,hm->player);
        {   /* Mercy riding along: her wings-out hover pose (legs hanging) on her seat */
            struct unit_datum *mm=hm_unit(hm->mercy);real_matrix4x3 *nm;struct object_datum *v;
            if(hm_alive(mm)&&mm->object.parent_object_index!=NONE&&(nm=object_get_node_matrices(hm->mercy))&&(v=object_try_and_get(mm->object.parent_object_index))){
                float c[16];real_point3d at=nm[0].position;at.z-=1.35f*OW_M;   /* hover pose: pelvis ~1.35 m over her feet */
                hm_columns(c,at,v->object.forward,v->object.up);
                if(!hm_skin_draw("mercy","hover",c,(float)hm_now(),1,0))hm_mesh_draw(HM_MERCY,c,0,0);
            }
        }
        hm_draw_hud(u,1);
        return;
    }
    if(director_get_perspective(0)==_director_perspective_first_person){
        /* Draw the viewmodel through Overwatch's first-person lens: 103 deg horizontal at 16:9
           (tan of half the vertical FOV = 0.7072), keeping Halo's own clip conventions. */
        float fm[16],sx,sy,ax,ay;int c;
        hm_columns(fm,render.camera.position,render.camera.forward,render.camera.up);
        ax=fabsf(fm[4]);ay=fabsf(fm[9]);  /* 1/tan(half FOV) of Halo's camera, horizontal and vertical */
        if(ax>1e-4f&&ay>1e-4f){
            float tan_v=.7072f,tan_h=tan_v*(ay/ax);
            sx=1.f/(ax*tan_h);sy=1.f/(ay*tan_v);hm_fp_sx=sx;hm_fp_sy=sy;
            for(c=0;c<4;c++){fm[c*4+0]*=sx;fm[c*4+1]*=sy;}
        }
        hm_fp_draw(fm);
    }else if(!(hm_have_hanzo&&hm_hanzo_draw(u,hm->player)))hm_mesh_at(HM_HANZO,u->object.position,u->object.forward,up,hm->ticks/30.f,0);
    hm_draw_hud(u,0);
}
