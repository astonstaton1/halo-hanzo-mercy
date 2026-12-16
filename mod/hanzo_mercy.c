/* Original campaign mod. No retail assets or changes to shared weapon tags. */
#include "cseries.h"
#include "hanzo_mercy.h"
#include "game/game.h"
#include "game/players.h"
#include "units/units.h"
#include "objects/objects.h"
#include "objects/object_definitions.h"
#include "objects/damage.h"
#include "physics/collisions.h"
#include "scenario/scenario.h"
#include "scenario/scenario_definitions.h"
#include "cutscene/cinematics.h"
#include "main/main.h"
#include "saved games/game_state.h"
#include "render/render.h"
#include "render/render_debug.h"
#include "camera/director.h"
#include "units/bipeds.h"
#include "game/game_allegiance.h"
#include "ai/actors.h"
#include "units/unit_definitions.h"
#include "ai/actor_types.h"
#include <stdlib.h>
#include <stdio.h>
#include <math.h>
#include <string.h>

#define HM_ARROWS 48
#define HM_TRAIL 96
#define HM_DT (1.0f / 30.0f)
#define HM_WORLD_FLAGS (FLAG(_collision_test_front_facing_surfaces_bit) | FLAG(_collision_test_back_facing_surfaces_bit) | FLAG(_collision_test_structure_bit) | FLAG(_collision_test_objects_bit) | _collision_test_objects_sight_blocking_flags)
#define HM_STRUCTURE_FLAGS (FLAG(_collision_test_front_facing_surfaces_bit) | FLAG(_collision_test_structure_bit))

/* ---- Overwatch numbers (Overwatch wiki, Oct 2026), converted to Halo units.
   Halo world unit = 3.048 m. Halo object velocities are world units per 30 Hz tick.
   Hit points: Master Chief has 150 (75 body + 75 shield) against Hanzo's 250, so
   1 Overwatch HP = 0.6 Halo vitality points. */
#define OW_M (1.0f / 3.048f)
#define OW_HP 0.6f
#define OW_PER_TICK(mps) ((mps) * OW_M / 30.0f)
#define HZ_CHARGE_TIME 0.72f            /* Storm Bow full draw */
#define HZ_BOW_DMG_MIN 25.f
#define HZ_BOW_DMG_MAX 125.f
#define HZ_BOW_SPEED_MIN 25.f           /* m/s */
#define HZ_BOW_SPEED_MAX 110.f
#define HZ_ARROW_GRAVITY 8.3f           /* m/s^2: Overwatch wiki - a min-charge arrow (25 m/s) shot straight up lands after ~6 s, 2v/t = 8.3 */
#define HZ_HEADSHOT 2.f
#define HZ_STORM_ARROWS 5
#define HZ_STORM_DMG 75.f
#define HZ_STORM_SPEED 140.f
#define HZ_STORM_INTERVAL 0.25f         /* 4 shots/s */
#define HZ_STORM_WINDOW 5.f
#define HZ_STORM_COOLDOWN 8.f
#define HZ_SONIC_RADIUS 9.f
#define HZ_SONIC_TIME 6.f
#define HZ_SONIC_COOLDOWN 12.f
#define HZ_LUNGE_SPEED 15.66f
#define HZ_LUNGE_COOLDOWN 4.f
#define HZ_CLIMB_SPEED 7.15f
#define HZ_CLIMB_TIME 1.f
#define HZ_ULT_COST 1700.f
#define HZ_ULT_PASSIVE 5.f              /* mod choice: passive charge per second */
#define HZ_DRAGON_CAST 0.94f
#define HZ_DRAGON_SPEED 15.f
#define HZ_DRAGON_LIFE 6.f              /* mod choice: ~90 m of travel */
#define HZ_DRAGON_OUTER 4.f
#define HZ_DRAGON_INNER 2.4f
#define HZ_DRAGON_DPS_OUTER 200.f
#define HZ_DRAGON_DPS_INNER 400.f
#define MC_HEAL_PER_S 60.f              /* Mercy Caduceus Staff */
#define MC_BOOST 1.3f
#define MC_RANGE 15.f
#define MC_WALK_SPEED 5.5f             /* m/s */
#define MC_GA_SPEED 17.f               /* Guardian Angel flight, m/s */
#define HM_VALK_LIFT 0.f                 /* (Valkyrie used to fake its hover with this offset; she really flies now) */
#define MC_VALK_FLY 8.f                 /* Valkyrie free-flight speed, m/s */
#define MC_RES_CAST 1.75f              /* Resurrect */
#define MC_RES_CD 30.f
#define MC_RES_RANGE 5.5f
#define MC_RES_WAIT 10.f               /* mod choice: how long you stay down waiting for her */
#define MC_GUN_RANGE 25.f               /* Caduceus Blaster: engage range (m) */
#define MC_GUN_DMG 20.f
#define MC_GUN_RATE 5.f
#define MC_HP 225.f                    /* Mercy health */
#define MC_VALK_COST 2000.f            /* Valkyrie */
#define MC_VALK_TIME 15.f
#define MC_VALK_HEAL 65.f
#define MC_VALK_GA 25.f
#define MC_VALK_RANGE 30.f             /* staff range while in Valkyrie */
#define MC_ULT_PASSIVE 12.f            /* mod choice: one solo pocket fills it in ~2-3 min with healing */
#define MC_VALK_TRIGGER .6f            /* AI: pop Valkyrie when the player drops under 60% */
#define MC_GA_RANGE 30.f
#define MC_GA_TRIGGER 11.f             /* AI: Guardian Angel when you are this far from her (m); Mercy players GA rather than run */
#define MC_GA_COOLDOWN 1.5f            /* Overwatch 2 */

enum { HM_ARROW_BOW, HM_ARROW_STORM, HM_ARROW_SONIC };
struct hm_arrow { int live, age, kind, vis; real_point3d p, vis0; real_vector3d v; float charge, boost, ow_damage; long owner, player, damage; short team; };
struct hm_state {
    long player, mercy, damage, ticks, respawn, shots, hits, healed, boosted;
    short bsp, trail_head, trail_count, mode;
    float draw, cooldown, stride;
    int held, ready, test_stage, test_tick, test_hold, test_in;
    long test_targets[3]; real_point3d test_mark;
    long test_target;
    real_point3d mercy_position, trail[HM_TRAIL];
    struct hm_arrow arrows[HM_ARROWS];
    /* Overwatch kit */
    unsigned char in_a1, in_a2, in_ult, in_jump, was_a1, was_a2, was_ult, was_jump;
    float cd_storm, cd_sonic, cd_lunge, storm_time, storm_refire, climb_time, ult;
    int storm_left, sonic_ready, lunged, climbing;
    float sonic_time, sonic_ping; real_point3d sonic_point; real_vector3d sonic_dir; int beam_was;
    float dragon_cast, dragon_time; real_point3d dragon_p, dragon_start; real_vector3d dragon_dir;
    long headshots, kills, melees, melee_tick; int melee_was;
    int mercy_gun, gun_flash; float gun_swap, gun_cd; real_point3d gun_from, gun_to; long gun_shots;
    long gun_target; float gun_react, gun_pause, gun_reload; int gun_burst, gun_used; float ga_cd; int mercy_dying;   /* her blaster: reaction, bursts, 20-round clip */
    int air_was, mercy_moving, mercy_fly; float air_top, land_drop; long land_tick, lunges; float climb_snd;
    int ride_cd; long test_vehicle;
    /* Mercy's ultimate */
    float mercy_ult, valk_time;long valks;
    /* Resurrect */
    int downed;float down_time, res_cast, res_cd;real_point3d down_at;long resurrects;
    /* voice lines */
    float vo_boost_cd, vo_heal_cd, vo_hurt_cd, mercy_hp_was;long last_kill_tick, voices;int kill_chain, hurt_low, res_line, come_line, fell_scream;float mercy_safe;
};
static struct hm_state *hm;
void hm_screenshot_request(void);
static int requested = -1;
static float hm_min(float a,float b){return a<b?a:b;}
static float hm_max(float a,float b){return a>b?a:b;}
static float hm_length(real_vector3d v){return sqrtf(v.i*v.i+v.j*v.j+v.k*v.k);}
static real_vector3d hm_sub(real_point3d a, real_point3d b){real_vector3d v;v.i=a.x-b.x;v.j=a.y-b.y;v.k=a.z-b.z;return v;}
static real_point3d hm_add(real_point3d p,real_vector3d v,float n){p.x+=v.i*n;p.y+=v.j*n;p.z+=v.k*n;return p;}
static real_vector3d hm_normal(real_vector3d v){float n=hm_length(v);if(n>.00001f){v.i/=n;v.j/=n;v.k/=n;}return v;}
static struct unit_datum *hm_unit(long index){return index==NONE?NULL:object_try_and_get_and_verify_type(index,_object_mask_biped);}
static int hm_alive(struct unit_datum *u){return u && !TEST_FLAG(u->object.damage_flags,_object_dead_bit) && u->object.body_vitality>0;}
/* Overwatch voice lines (tools/collect_hero_sounds.py: the heroes' own generic lines, Classic skin).
   who 0 = Hanzo, 1 = Mercy (quieter the farther she is). chance < 1 makes routine lines occasional,
   the way Overwatch doesn't comment on every kill. */
double hm_now(void);
static double hm_tick_wall;   /* wall-clock time of the last game tick: arrows are drawn between ticks */
static int hm_by_mercy;
#define HM_CHAIN 6
static long hm_chain[HM_CHAIN];static int hm_chain_n;   /* allies on Valkyrie's chained beams this tick */   /* set while Mercy's blaster deals damage, so her kills get her lines */
/* ---- Overwatch kill feed (top right) and "ELIMINATED" notices (under the crosshair) ----
   Every death of a biped is reported: Hanzo's and Mercy's kills with the ability that did it (the
   real ability icon; red for a headshot, gold for the ultimate), everyone else's from Halo's own
   record of who last damaged the victim (unit attackers). Newest entry on top, 6 s each. */
#define HM_FEED 6
struct hm_feed_entry { long tick; char killer[20], victim[20]; int kally, vally, crit, ult, you; const char *icon; };
static struct hm_feed_entry hm_feed[HM_FEED];
static struct { long tick; char victim[20]; int crit; } hm_elim[3];
static const char *hm_kill_icon="bow";static int hm_kill_ult;   /* what the next hm_hurt kill was done with */
static long hm_reported[8];static int hm_reported_n;
static long hm_feed_kills, hm_feed_deaths, hm_down_feed_tick=-100000;
/* Overwatch hit markers: your damage this instant (white X; red and bigger for a critical hit, a
   kill pops the biggest) */
static long hm_hit_tick=-1000;static int hm_hit_crit,hm_hit_kill;
/* damage direction: where the last hits on you came from (angle from straight ahead, clockwise) */
#define HM_DMGDIR 4
static struct { long tick; long from; float angle; } hm_dmg[HM_DMGDIR];
static float hm_hp_was=-1;static int hm_test_fx;   /* hidden test: show the combat feedback for a screenshot */
static void hm_feed_add(const char *killer,int kally,const char *victim,int vally,const char *icon,int crit,int ult,int you){
    int i;
    for(i=HM_FEED-1;i>0;i--)hm_feed[i]=hm_feed[i-1];
    memset(&hm_feed[0],0,sizeof(hm_feed[0]));
    hm_feed[0].tick=hm->ticks?hm->ticks:1;snprintf(hm_feed[0].killer,20,"%s",killer?killer:"");snprintf(hm_feed[0].victim,20,"%s",victim);
    hm_feed[0].kally=kally;hm_feed[0].vally=vally;hm_feed[0].icon=icon;hm_feed[0].crit=crit;hm_feed[0].ult=ult;hm_feed[0].you=you;
    if(you){hm_sound("hm_elim",.5f);for(i=2;i>0;i--)hm_elim[i]=hm_elim[i-1];hm_elim[0].tick=hm_feed[0].tick;snprintf(hm_elim[0].victim,20,"%s",victim);hm_elim[0].crit=crit;}
    hm_feed_kills++;
    fprintf(stderr,"[HM] killfeed %s [%s%s%s] %s%s\n",killer?killer:"-",icon?icon:"arrow",crit?" crit":"",ult?" ult":"",victim,you?" (ELIMINATED)":"");fflush(stderr);
}
static int hm_is_enemy(long index);
static const char *hm_unit_name(long index){
    static const char *names[NUMBER_OF_ACTOR_TYPES]={"ELITE","JACKAL","GRUNT","HUNTER","ENGINEER","STEALTH ELITE","PLAYER","MARINE","CREWMAN","FLOOD","INFECTION FORM","CARRIER FORM","MONITOR","SENTINEL","ENEMY","TURRET"};
    struct unit_datum *u;struct actor_datum *a;
    if(index==NONE)return "";
    if(index==hm->mercy)return "MERCY";
    if(index==hm->player||index==player_control_get_unit_index(0))return "HANZO";
    if(!(u=hm_unit(index)))return "VEHICLE";
    if(u->unit.actor_index!=NONE&&(a=actor_try_and_get(u->unit.actor_index))&&a->meta.type>=0&&a->meta.type<NUMBER_OF_ACTOR_TYPES)return names[a->meta.type];
    {struct unit_datum *pl=hm_unit(player_control_get_unit_index(0));if(pl&&u->definition_index==pl->definition_index)return "SPARTAN";}
    return hm_is_enemy(index)?"ENEMY":"MARINE";   /* no AI attached */
}
static void hm_say(int who,const char *name,float chance,int interrupt){
    float g=1;
    if(chance<1.f&&rand()%1000>=(int)(chance*1000))return;
    if(who==1){struct unit_datum *p=hm_unit(hm->player);if(p){float d=hm_length(hm_sub(hm->mercy_position,p->object.position))/OW_M;g=hm_max(.35f,1-d/40.f);}}
    {int spoke=hm_voice(who,name,g,interrupt);hm->voices+=spoke;fprintf(stderr,"[HM] voice %s%s\n",name,spoke?"":" (not spoken: still talking or no sound device)");}
}

int hm_enabled(void){
    struct scenario *s;
    if(requested<0){const char *v=getenv("HALO_HANZO_MERCY");requested=v && strcmp(v,"1")==0;}
    if(!requested || !hm || game_connection()!=_game_connection_local)return 0;
    s=global_scenario_try_and_get();return s && s->type==_scenario_type_solo;
}
/* Halo's weapon and unit HUD give way to the Overwatch HUD while playing Hanzo on foot. */
int hm_hide_hud(void){
    struct unit_datum *u;
    if(!hm_enabled()||cinematic_in_progress())return 0;
    u=hm_unit(player_control_get_unit_index(0));
    return u && u->object.parent_object_index==NONE && !TEST_FLAG(u->object.damage_flags,_object_dead_bit);
}
/* Halo's unit HUD (shield bar, motion sensor, vehicle seat panel) stays hidden in vehicles too: the
   Overwatch HUD keeps showing Hanzo's health and a vehicle plate. Halo's weapon HUD still shows in a
   vehicle (the Warthog gunner's reticle). */
int hm_hide_unit_hud(void){
    struct unit_datum *u;
    if(!hm_enabled()||cinematic_in_progress())return 0;
    u=hm_unit(player_control_get_unit_index(0));
    return u && !TEST_FLAG(u->object.damage_flags,_object_dead_bit);
}
int hm_player(long index){return hm_enabled() && index!=NONE && index==player_control_get_unit_index(0);}
/* Halo draws neither Mercy's carrier biped nor the player's Master Chief, nor anything they hold
   (a Halo gun would float in Mercy's hands / on her face); the Overwatch models are drawn instead. */
/* Cutscenes: once Hanzo's skinned third-person body is loaded, he stands in for Master Chief - the
   player's biped and any other biped of the same kind the cutscene uses (not Mercy's carrier, and not
   while seated in a vehicle, where Hanzo has no sitting pose and Chief stays). */
static int hm_have_hanzo;
static int hm_cine_hanzo(long index){
    struct unit_datum *u,*p;
    if(!hm_have_hanzo||!cinematic_in_progress()||index==NONE||index==hm->mercy)return 0;
    if(!(u=hm_unit(index)))return 0;
    if(hm_player(index))return 1;
    p=hm_unit(player_control_get_unit_index(0));
    return p&&u->definition_index==p->definition_index;
}
static int hm_hidden_body(long index){return index!=NONE && (index==hm->mercy || (hm_player(index) && !cinematic_in_progress()) || hm_cine_hanzo(index));}
int hm_replace_model(long index){
    struct object_datum *o;
    if(!hm_enabled())return 0;
    if(hm_hidden_body(index))return 1;
    o=object_try_and_get(index);
    return o && hm_hidden_body(o->object.parent_object_index);
}
void hm_initialize(void){
    hm=game_state_malloc("Hanzo Mercy campaign v4",NULL,sizeof(*hm));memset(hm,0,sizeof(*hm));
    /* when you play (not the hidden test, which captures its own log), the mod's log goes to
       mod-runtime/hm-play.log (the last session is kept as hm-play.prev.log), however the game was
       started - so what happened in a real session can be read back afterwards */
    {const char *v=getenv("HALO_HANZO_MERCY"),*root=getenv("HALO_DATA_ROOT");
     if(v&&!strcmp(v,"1")&&!getenv("HALO_HM_TEST")){
        char path[1024],prev[1024];
        snprintf(path,sizeof(path),"%s/hm-play.log",root?root:".");snprintf(prev,sizeof(prev),"%s/hm-play.prev.log",root?root:".");
        remove(prev);rename(path,prev);
        if(freopen(path,"w",stderr))setvbuf(stderr,NULL,_IONBF,0);
        fprintf(stderr,"[HM] play session log\n");
     }}
}
void hm_new_map(void){if(hm){memset(hm,0,sizeof(*hm));hm->player=hm->mercy=hm->damage=hm->test_target=NONE;hm->bsp=NONE;}}

static int hm_clear(real_point3d from,real_point3d to,long ignore){
    struct collision_result c;real_vector3d d=hm_sub(to,from);
    return !collision_test_vector(HM_WORLD_FLAGS,&from,&d,ignore,&c);
}
/* Line of sight to a unit. The end point sits inside the unit's own body, so a hit on
   that unit is a clear view, not a wall. Anything else in between blocks it. */
static int hm_sees(real_point3d from,real_point3d to,long ignore,long target){
    struct collision_result c;real_vector3d d=hm_sub(to,from);
    if(!collision_test_vector(HM_WORLD_FLAGS,&from,&d,ignore,&c))return 1;
    return c.type==_collision_result_object && c.object_index==target;
}
static int hm_safe(real_point3d *point,long ignore){
    struct location loc;struct collision_result c;real_point3d top=*point;real_vector3d down;
    top.z+=.6f;down.i=down.j=0;down.k=-1.5f;
    if(!collision_test_vector(HM_WORLD_FLAGS,&top,&down,ignore,&c))return 0;
    *point=c.point;point->z+=.04f;scenario_location_from_point(&loc,point);
    return loc.leaf_index!=NONE && c.plane.n.k>.45f;
}
static void hm_resolve_damage(void){
    const char *names[]={"weapons\\pistol\\bullet","weapons\\assault rifle\\bullet","weapons\\sniper rifle\\sniper bullet"};int i;
    hm->damage=NONE;
    for(i=0;i<3 && hm->damage==NONE;i++)hm->damage=tag_loaded('jpt!',names[i]);
    fprintf(stderr,"[HM] campaign ready damage=%ld (native collision and damage)\n",hm->damage);fflush(stderr);
}
/* Mercy carries nothing Halo can drop: no gun, no grenades (her Caduceus Blaster is the mod's) */
static void hm_mercy_unarm(struct unit_datum *m){
    int k;unit_delete_all_weapons(hm->mercy);
    for(k=0;k<NUMBER_OF_UNIT_GRENADE_TYPES;k++)m->unit.grenade_counts[k]=0;
}
static void hm_spawn_mercy(struct unit_datum *player){
    struct object_placement_data p;struct unit_datum *m;real_point3d at=player->object.position;real_vector3d f=player->object.forward;
    at.x-=f.i*.8f;at.y-=f.j*.8f;
    if(!hm_safe(&at,hm->player))return;
    object_placement_data_new(&p,player->definition_index,NONE);
    p.position=at;p.forward=f;p.owner_team_index=_game_team_human;
    hm->mercy=object_new(&p);m=hm_unit(hm->mercy);if(!m)return;
    m->object.owner_team_index=_game_team_human;
    m->object.maximum_body_vitality=MC_HP*OW_HP;m->object.body_vitality=1;
    m->object.maximum_shield_vitality=0;m->object.shield_vitality=0;
    SET_FLAG(m->object.flags,_object_cannot_be_garbage_bit,TRUE);
    object_set_automatic_deactivation(hm->mercy,FALSE);
    hm_mercy_unarm(m);hm->mercy_dying=0;
    hm->mercy_position=at;hm->trail_count=0;hm->mercy_hp_was=1;hm->mercy_safe=10;
    if(hm->ticks>60)hm_say(1,"mercy_vo_respawn",.8f,0);
    fprintf(stderr,"[HM] Mercy spawned id=%ld team=%d\n",hm->mercy,m->object.owner_team_index);fflush(stderr);
}
/* Overwatch damage on Halo vitality: shields absorb first, headshots double, Mercy's boost
   multiplies. Lethal hits go through the engine so deaths, ragdolls and AI reactions are native. */
static int hm_is_enemy(long index);
static float hm_hurt(long target,float ow,int head,float boost,long damage_tag,struct collision_result *c,real_point3d origin,real_vector3d dir){
    struct object_datum *o=object_try_and_get(target);struct damage_data d;
    float ms,mb,sh,body,pts,take,dealt;int is_unit,is_biped;
    if(!o||damage_tag==NONE)return 0;
    if(TEST_FLAG(o->object.damage_flags,_object_cannot_take_damage_bit))return 0;   /* invulnerable (scripted characters): Halo's own damage would do nothing either */
    /* only a living unit can be killed: an arrow in a crate, a door, a wrecked or indestructible
       vehicle (body 0) used to count as a kill every hit ("ELIMINATED VEHICLE") */
    is_unit=unit_try_and_get(target)!=NULL;is_biped=hm_unit(target)!=NULL;
    if(is_unit&&(TEST_FLAG(o->object.damage_flags,_object_dead_bit)||o->object.body_vitality<=0))return 0;
    pts=ow*OW_HP*(head?HZ_HEADSHOT:1.f)*boost;
    if(!hm_by_mercy&&is_unit){
        /* hit sound with the hit marker: a soft tick, a bright ding on a headshot (the mod's own
           sounds, tools/make_ui_sounds.py). Not for the dragon's damage-over-time. */
        static long snd_tick;
        if(!hm_kill_ult&&hm->ticks-snd_tick>2){snd_tick=hm->ticks;hm_sound(head?"hm_hit_crit":"hm_hit",head?.5f:.35f);}
        if(hm->ticks-hm_hit_tick>6){hm_hit_crit=0;hm_hit_kill=0;}hm_hit_tick=hm->ticks;hm_hit_crit|=head;}
    ms=object_get_maximum_shield_vitality(target,FALSE);mb=object_get_maximum_body_vitality(target,FALSE);
    sh=hm_max(0,o->object.shield_vitality)*ms;body=hm_max(0,o->object.body_vitality)*mb;
    damage_data_new(&d,damage_tag);d.owner_object_index=hm->player;d.owner_team_index=_game_team_human;
    {struct unit_datum *u=hm_unit(hm->player);if(u)d.owner_player_index=u->unit.player_index;}
    d.origin=origin;d.epicenter=c?c->point:o->object.position;d.direction=dir;
    if(c){d.location=c->location;d.material_type=c->material_type;}
    if(mb<=0||!is_unit){d.multiplier=pts/20.f;object_cause_damage(&d,target,c?c->node_index:0,c?c->region_index:0,c?c->material_index:0,c?&c->plane.n:&dir);return is_unit?ow:0;}
    dealt=hm_min(pts,sh+body)/OW_HP;
    take=hm_min(sh,pts);sh-=take;body-=pts-take;
    if(body<=0){
        if(is_biped){   /* kill feed: named before the lethal hit (the victim's AI is gone once it's dead) */
            const char *vn=hm_unit_name(target);int k;
            for(k=0;k<8;k++)if(hm_reported[k]==target)break;
            if(k==8){hm_reported[hm_reported_n++%8]=target;
                hm_feed_add(hm_by_mercy?"MERCY":"HANZO",1,vn,!hm_is_enemy(target),hm_by_mercy?"m_blaster":hm_kill_icon,head,hm_kill_ult,!hm_by_mercy);}
        }
        d.multiplier=100.f;object_cause_damage(&d,target,c?c->node_index:0,c?c->region_index:0,c?c->material_index:0,c?&c->plane.n:&dir);
        if(is_biped){
        hm->kills++;
        if(!hm_by_mercy)hm_hit_kill=1;
        if(hm_by_mercy)hm_say(1,"mercy_vo_kill",.6f,0);
        else{
            hm->kill_chain=hm->last_kill_tick&&hm->ticks-hm->last_kill_tick<120?hm->kill_chain+1:1;hm->last_kill_tick=hm->ticks;   /* kills within 4 s chain */
            if(hm->kill_chain>=2)hm_say(0,"hanzo_vo_multi",1,hm->kill_chain==2);else hm_say(0,"hanzo_vo_kill",.55f,0);
        }}
    }else{
        d.multiplier=.01f;object_cause_damage(&d,target,c?c->node_index:0,c?c->region_index:0,c?c->material_index:0,c?&c->plane.n:&dir);
        o=object_try_and_get(target);
        if(o){if(ms>0)o->object.shield_vitality=sh/ms;o->object.body_vitality=body/mb;}
    }
    hm->ult=hm_min(HZ_ULT_COST,hm->ult+dealt);
    if(boost>1)hm->mercy_ult=hm_min(MC_VALK_COST,hm->mercy_ult+dealt*(boost-1)/boost);
    return dealt;
}
static int hm_is_enemy(long index){
    struct object_datum *o=object_try_and_get(index);
    return o && index!=hm->player && index!=hm->mercy && game_team_is_enemy(_game_team_human,o->object.owner_team_index);
}
/* Did `attacker` hurt `victim` in the last `ticks` game ticks (Halo's own attacker record)? */
static int hm_attacked_by(long victim,long attacker,long ticks){
    struct unit_datum *v=hm_unit(victim);int k;unsigned long now=(unsigned long)game_time_get();
    if(!v||attacker==NONE)return 0;
    for(k=0;k<MAXIMUM_ATTACKERS_PER_UNIT;k++)
        if(v->unit.attackers[k].object_index==attacker&&v->unit.attackers[k].game_time_stamp>0&&now-v->unit.attackers[k].game_time_stamp<(unsigned long)ticks)return 1;
    return 0;
}
/* Is this enemy actually a threat to you two? Mercy only shoots those: never the Monitor or an
   invulnerable scripted character, and not Covenant / Sentinels who haven't noticed you or are
   busy fighting someone else across the map. 2 = it has hurt you or her in the last 6 s. */
static int hm_threat(long index,struct unit_datum *t,real_point3d you){
    struct actor_datum *a;
    if(!hm_is_enemy(index)||!hm_alive(t))return 0;
    if(TEST_FLAG(t->object.damage_flags,_object_cannot_take_damage_bit))return 0;
    a=t->unit.actor_index!=NONE?actor_try_and_get(t->unit.actor_index):NULL;
    if(a&&a->meta.type==_actor_monitor)return 0;
    if(hm_attacked_by(hm->player,index,180)||hm_attacked_by(hm->mercy,index,180))return 2;
    if(a&&a->target.target_type>=_actor_target_acknowledged_enemy){
        real_point3d ft=a->control.current_fire_target_position;
        if(hm_length(hm_sub(ft,you))<3.f*OW_M||hm_length(hm_sub(ft,hm->mercy_position))<3.f*OW_M)return 1;   /* aiming at one of you */
        if(hm_length(hm_sub(t->object.position,you))<10.f*OW_M||hm_length(hm_sub(t->object.position,hm->mercy_position))<8.f*OW_M)return 1;   /* close and alert */
    }
    return 0;
}
static void hm_launch(struct unit_datum *u,int kind,float charge){
    int i;struct hm_arrow *a=NULL;real_vector3d f;float speed;
    if(hm->damage==NONE)return;
    for(i=0;i<HM_ARROWS;i++)if(!hm->arrows[i].live){a=&hm->arrows[i];break;}
    if(!a)return;
    memset(a,0,sizeof(*a));unit_get_camera_position(hm->player,&a->p);
    player_control_get_facing_direction(0,&f);f=hm_normal(f);
    speed=kind==HM_ARROW_STORM?HZ_STORM_SPEED:HZ_BOW_SPEED_MIN+(HZ_BOW_SPEED_MAX-HZ_BOW_SPEED_MIN)*charge;
    a->v=f;a->v.i*=speed*OW_M;a->v.j*=speed*OW_M;a->v.k*=speed*OW_M;   /* world units per second */
    a->kind=kind;a->charge=charge;a->boost=hm->mode==2?MC_BOOST:1;a->owner=hm->player;
    a->ow_damage=kind==HM_ARROW_STORM?HZ_STORM_DMG:HZ_BOW_DMG_MIN+(HZ_BOW_DMG_MAX-HZ_BOW_DMG_MIN)*charge;
    a->player=u->unit.player_index;a->team=u->object.owner_team_index;a->damage=hm->damage;a->live=1;
    hm->shots++;if(a->boost>1)hm->boosted++;
    hm_sound("hanzo_fire",.85f);hm_sound("hanzo_fire_b",.85f);   /* the release clip's two layers */
    {void hm_screenshot_request(void);if(getenv("HALO_HM_TEST")&&hm->shots<=4)hm_screenshot_request();}   /* evidence: the shot leaving the bow */
    fprintf(stderr,"[HM] arrow shot=%ld kind=%d charge=%.3f speed=%.1fm/s dmg=%.0f boost=%.2f\n",hm->shots,kind,charge,speed,a->ow_damage,a->boost);fflush(stderr);
}
static void hm_fire(struct unit_datum *u,float charge){
    if(hm->sonic_ready){hm->sonic_ready=0;hm->cd_sonic=HZ_SONIC_COOLDOWN;hm_launch(u,HM_ARROW_SONIC,charge);}
    else hm_launch(u,HM_ARROW_BOW,charge);
}
static void hm_arrows_tick(void){
    int i;for(i=0;i<HM_ARROWS;i++){
        struct hm_arrow *a=&hm->arrows[i];real_vector3d step;struct collision_result c;
        if(!a->live)continue;
        if(++a->age>150){a->live=0;continue;}
        a->v.k-=HZ_ARROW_GRAVITY*OW_M*HM_DT;step=a->v;step.i*=HM_DT;step.j*=HM_DT;step.k*=HM_DT;
        {   /* Overwatch arrows are fat projectiles (they hit if they pass within ~0.1 m of a hitbox), a
               zero-width ray against Halo's thin collision models misses shots that look like hits.
               Check enemies as a body capsule (feet to head, 0.3 m) and a head sphere (0.25 m) along
               this tick's path, before whatever the ray would hit. */
            float L=hm_length(step),tw=1.f,best=2.f;long hit=NONE;int hhead=0;struct object_iterator it;struct unit_datum *t;
            struct collision_result w;
            if(collision_test_vector(HM_STRUCTURE_FLAGS,&a->p,&step,a->owner,&w))tw=w.t;
            object_iterator_new(&it,_object_mask_biped,0);
            while(L>1e-5f&&(t=object_iterator_next(&it))!=NULL){
                real_point3d h,f0;real_vector3d ax,d;float s,dist,k,cl;int part;
                if(!hm_is_enemy(it.index)||!hm_alive(t))continue;
                if(hm_length(hm_sub(t->object.bounding_sphere_center,a->p))>L+t->object.bounding_sphere_radius+.5f)continue;
                unit_get_head_position(it.index,&h);f0=t->object.position;{real_point3d nk=h;nk.z-=.22f*OW_M;
                for(part=1;part>=0;part--){   /* body first, then the head may take the hit */
                    /* closest approach of the arrow's path to the head point (part 0) or the body axis (part 1) */
                    for(k=0;k<=1.f;k+=1.f/16){
                        real_point3d q=hm_add(a->p,step,k);
                        if(part==0){dist=hm_length(hm_sub(q,h));cl=.25f*OW_M;}
                        else{ax=hm_sub(nk,f0);s=(ax.i*(q.x-f0.x)+ax.j*(q.y-f0.y)+ax.k*(q.z-f0.z))/hm_max(1e-6f,ax.i*ax.i+ax.j*ax.j+ax.k*ax.k);
                             s=hm_max(0,hm_min(1,s));d=hm_sub(q,hm_add(f0,ax,s));dist=hm_length(d);cl=.3f*OW_M;}
                        if(dist<cl&&k<tw&&(k<best||(part==0&&k<best+.1f))){best=k;hit=it.index;hhead=part==0;break;}
                    }
                }}
            }
            if(hit!=NONE){
                real_point3d at=hm_add(a->p,step,best);struct object_datum *o=object_try_and_get(hit);float before=o?o->object.body_vitality:0,dealt;
                hm_kill_icon=a->kind==HM_ARROW_STORM?"storm":a->kind==HM_ARROW_SONIC?"sonic":"bow";hm_kill_ult=0;dealt=hm_hurt(hit,a->ow_damage,hhead,a->boost,a->damage,NULL,a->p,hm_normal(a->v));
                o=object_try_and_get(hit);hm->hits++;if(hhead)hm->headshots++;
                fprintf(stderr,"[HM] arrow hit kind=%d target=%ld head=%d dealt=%.0f body_before=%.3f body_after=%.3f ult=%.0f (fat)\n",a->kind,hit,hhead,dealt,before,o?o->object.body_vitality:0,hm->ult);fflush(stderr);
                if(a->kind==HM_ARROW_SONIC){hm->sonic_point=at;hm->sonic_dir=hm_normal(a->v);hm->sonic_time=HZ_SONIC_TIME;hm->sonic_ping=0;hm_sound("hanzo_sonic_hit",.9f);fprintf(stderr,"[HM] sonic arrow planted\n");}
                a->p=at;a->live=0;continue;
            }
        }
        if(collision_test_vector(_collision_test_for_projectiles_flags,&a->p,&step,a->owner,&c)){
            if(c.type==_collision_result_object && c.object_index!=hm->mercy){
                struct object_datum *o=object_try_and_get(c.object_index);int head=0;float before=o?o->object.body_vitality:0,dealt;
                if(o && (o->object.type==_object_type_biped)){
                    real_point3d h;unit_get_head_position(c.object_index,&h);
                    head=hm_length(hm_sub(c.point,h))<0.3f*OW_M*1.5f;
                }
                hm_kill_icon=a->kind==HM_ARROW_STORM?"storm":a->kind==HM_ARROW_SONIC?"sonic":"bow";hm_kill_ult=0;dealt=hm_hurt(c.object_index,a->ow_damage,head,a->boost,a->damage,&c,a->p,hm_normal(a->v));
                o=object_try_and_get(c.object_index);hm->hits++;if(head)hm->headshots++;
                fprintf(stderr,"[HM] arrow hit kind=%d target=%ld head=%d dealt=%.0f body_before=%.3f body_after=%.3f ult=%.0f\n",a->kind,c.object_index,head,dealt,before,o?o->object.body_vitality:0,hm->ult);fflush(stderr);
            }
            if(a->kind==HM_ARROW_SONIC){hm->sonic_point=c.point;hm->sonic_dir=hm_normal(a->v);hm->sonic_time=HZ_SONIC_TIME;hm->sonic_ping=0;hm_sound("hanzo_sonic_hit",.9f);fprintf(stderr,"[HM] sonic arrow planted\n");}
            {real_point3d cam;float d;unit_get_camera_position(hm->player,&cam);d=hm_length(hm_sub(c.point,cam))/OW_M;
             if(d<40.f)hm_sound("hanzo_arrow_impact",.8f*(1-d/40.f));}   /* the arrow's own impact sounds */
            a->p=c.point;a->live=0;
        }else a->p=hm_add(a->p,step,1);
    }
}
/* Wall in front of the player: a near-vertical structure surface within reach. */
static int hm_wall_ahead(struct unit_datum *u){
    real_point3d p=u->object.position;real_vector3d f;struct collision_result c;
    player_control_get_facing_direction(0,&f);   /* where you look (the body's yaw lags the camera) */
    int k;
    f.k=0;if(hm_length(f)<.01f)f=u->object.forward;f.k=0;f=hm_normal(f);f.i*=.32f;f.j*=.32f;
    /* any steep surface counts, as in Overwatch: level geometry AND objects (Halo's rocks, crates
       and walls are often scenery objects, which the structure-only test missed), probed at knee
       and chest height so a short boulder still catches. Not people, and not Mercy. */
    for(k=0;k<2;k++){
        real_point3d q=p;q.z+=k?.45f:.12f;
        if(collision_test_vector(HM_WORLD_FLAGS,&q,&f,hm->player,&c)&&fabsf(c.plane.n.k)<.78f){
            if(c.type==_collision_result_object&&(hm_unit(c.object_index)||c.object_index==hm->mercy))continue;
            return 1;
        }
    }
    return 0;
}
static void hm_abilities_tick(struct unit_datum *u){
    struct biped_datum *b=biped_try_and_get(hm->player);int airborne=b&&TEST_FLAG(b->biped.flags,_biped_airborne_bit);
    int a1,a2,ult,jump;
    if(hm->test_in){hm->in_a1|=!!(hm->test_in&1);hm->in_a2|=!!(hm->test_in&2);hm->in_ult|=!!(hm->test_in&4);hm->in_jump|=!!(hm->test_in&8);}
    a1=hm->in_a1&&!hm->was_a1;a2=hm->in_a2&&!hm->was_a2;ult=hm->in_ult&&!hm->was_ult;jump=hm->in_jump&&!hm->was_jump;
    hm->cd_storm=hm_max(0,hm->cd_storm-HM_DT);hm->cd_sonic=hm_max(0,hm->cd_sonic-HM_DT);hm->cd_lunge=hm_max(0,hm->cd_lunge-HM_DT);
    hm->ult=hm_min(HZ_ULT_COST,hm->ult+HZ_ULT_PASSIVE*HM_DT);
    /* Storm Arrows (E) */
    if(a2 && hm->cd_storm<=0 && !hm->storm_left){hm->storm_left=HZ_STORM_ARROWS;hm->storm_time=HZ_STORM_WINDOW;hm->storm_refire=0;fprintf(stderr,"[HM] storm arrows\n");}
    if(hm->storm_left){hm->storm_time-=HM_DT;hm->storm_refire-=HM_DT;if(hm->storm_time<=0){hm->storm_left=0;hm->cd_storm=HZ_STORM_COOLDOWN;}}
    /* Sonic Arrow (Shift): the next arrow fired is the sonic arrow */
    if(a1 && hm->cd_sonic<=0 && !hm->sonic_ready){hm->sonic_ready=1;fprintf(stderr,"[HM] sonic arrow nocked\n");}
    if(hm->sonic_time>0){hm->sonic_time-=HM_DT;
        if((hm->sonic_ping-=HM_DT)<=0){hm->sonic_ping=1.f;   /* its scan pulse, once a second */
            real_point3d cam;float d;unit_get_camera_position(hm->player,&cam);d=hm_length(hm_sub(hm->sonic_point,cam))/OW_M;
            if(d<50.f)hm_sound("hanzo_sonic_pulse",.6f*(1-d/50.f));}}
    /* Lunge (jump in the air) and Wall Climb (hold jump into a wall) */
    if(!airborne){hm->lunged=0;hm->climb_time=0;hm->climbing=0;}
    else if(jump && !hm->lunged && hm->cd_lunge<=0 && !hm->climbing){
        real_vector3d f=u->object.forward,l,d;float s=OW_PER_TICK(HZ_LUNGE_SPEED);
        f.k=0;f=hm_normal(f);l.i=-f.j;l.j=f.i;l.k=0;
        d.i=f.i*u->unit.throttle.i+l.i*u->unit.throttle.j;d.j=f.j*u->unit.throttle.i+l.j*u->unit.throttle.j;d.k=0;
        if(hm_length(d)<.2f)d=f;d=hm_normal(d);
        u->object.translational_velocity.i=d.i*s;u->object.translational_velocity.j=d.j*s;
        u->object.translational_velocity.k=hm_max(u->object.translational_velocity.k,OW_PER_TICK(3.f));
        hm->lunged=1;hm->cd_lunge=HZ_LUNGE_COOLDOWN;hm->lunges++;hm_sound("hanzo_lunge",.9f);hm_say(0,"hanzo_vo_jump",.5f,0);fprintf(stderr,"[HM] lunge\n");
    }
    if(airborne && hm->in_jump && hm->climb_time<HZ_CLIMB_TIME && hm_wall_ahead(u)){
        if(!hm->climbing)fprintf(stderr,"[HM] wall climb start z=%.3f\n",u->object.position.z);
        if(!hm->climbing)hm->climb_snd=0;
        hm->climbing=1;hm->climb_time+=HM_DT;
        if((hm->climb_snd-=HM_DT)<=0){hm_sound("hanzo_climb",.8f);hm->climb_snd=.27f;}   /* a hand on the wall each grab */
        u->object.translational_velocity.k=OW_PER_TICK(HZ_CLIMB_SPEED);
        u->object.translational_velocity.i*=.2f;u->object.translational_velocity.j*=.2f;
    }else if(hm->climbing && airborne && hm->in_jump && !hm_wall_ahead(u)){
        /* over the lip: a little hop up and forward so you land on top (Overwatch's mantle),
           instead of sliding back down the face of a rock */
        real_vector3d f;player_control_get_facing_direction(0,&f);f.k=0;f=hm_length(f)>.01f?hm_normal(f):u->object.forward;
        u->object.translational_velocity.i=f.i*OW_PER_TICK(3.f);u->object.translational_velocity.j=f.j*OW_PER_TICK(3.f);
        u->object.translational_velocity.k=hm_max(u->object.translational_velocity.k,OW_PER_TICK(3.f));
        hm->climbing=0;hm->climb_time=HZ_CLIMB_TIME;fprintf(stderr,"[HM] wall climb: over the top\n");
    }else if(hm->climbing && !hm->in_jump){hm->climbing=0;}
    /* Dragonstrike (Q) */
    if(ult && hm->ult>=HZ_ULT_COST && hm->dragon_cast<=0 && hm->dragon_time<=0){
        hm->ult=0;hm->dragon_cast=HZ_DRAGON_CAST;player_control_get_facing_direction(0,&hm->dragon_dir);   /* where you aim, up or down too (as in Overwatch: down off high ground, up a slope), not the body's lagging yaw */
        if(hm_length(hm->dragon_dir)<.01f)hm->dragon_dir=u->object.forward;hm->dragon_dir=hm_normal(hm->dragon_dir);
        hm->dragon_p=u->object.position;hm->dragon_p.z+=.35f;hm_sound("hanzo_ult_cast",1);hm_sound("hanzo_dragon",.9f);hm_say(0,"hanzo_vo_ult",1,1);fprintf(stderr,"[HM] dragonstrike cast\n");
    }
    if(hm->dragon_cast>0){hm->dragon_cast-=HM_DT;if(hm->dragon_cast<=0){hm->dragon_time=HZ_DRAGON_LIFE;hm->dragon_p=hm_add(u->object.position,hm->dragon_dir,1.5f*OW_M);hm->dragon_p.z+=.35f;hm->dragon_start=hm->dragon_p;}}
    else if(hm->dragon_time>0){
        struct object_iterator it;struct unit_datum *t;int n=0;
        hm->dragon_time-=HM_DT;hm->dragon_p=hm_add(hm->dragon_p,hm->dragon_dir,HZ_DRAGON_SPEED*OW_M*HM_DT);
        object_iterator_new(&it,_object_mask_unit,0);
        while((t=object_iterator_next(&it))!=NULL){
            real_vector3d d;float dist;
            if(!hm_is_enemy(it.index)||!hm_alive(t))continue;
            {   /* the damage zone is the dragons' whole bodies, not just their heads: a cylinder along the
                   path from the head back 40 m (or to where it was cast). Only checking around the head
                   gave a target half a second inside, so most enemies walked away from it alive; in
                   Overwatch you stay inside the dragons for as long as they pour past. 3D, so it works
                   aimed up or down. */
                real_point3d chest=t->object.position,tail;real_vector3d seg,w;float L,tt;chest.z+=.3f;
                tail=hm_add(hm->dragon_p,hm->dragon_dir,-hm_min(40.f*OW_M,hm_length(hm_sub(hm->dragon_p,hm->dragon_start))));
                seg=hm_sub(hm->dragon_p,tail);L=hm_length(seg);w=hm_sub(chest,tail);
                tt=L>1e-4f?(w.i*seg.i+w.j*seg.j+w.k*seg.k)/(L*L):0;tt=hm_max(0,hm_min(1,tt));
                d=hm_sub(chest,hm_add(tail,seg,tt));dist=hm_length(d)/OW_M;
            }
            if(dist<=HZ_DRAGON_OUTER){
                hm_kill_icon="dragon";hm_kill_ult=1;hm_hurt(it.index,(dist<=HZ_DRAGON_INNER?HZ_DRAGON_DPS_INNER:HZ_DRAGON_DPS_OUTER)*HM_DT,0,hm->mode==2?MC_BOOST:1,hm->damage,NULL,hm->dragon_p,hm->dragon_dir);hm_kill_ult=0;n++;
            }
        }
        if(hm->dragon_time<=0)fprintf(stderr,"[HM] dragonstrike end kills=%ld\n",hm->kills);
    }
    hm->was_a1=hm->in_a1;hm->was_a2=hm->in_a2;hm->was_ult=hm->in_ult;hm->was_jump=hm->in_jump;
    if(hm->test_in){hm->in_a1=hm->in_a2=hm->in_ult=hm->in_jump=0;}
}
/* Called from player_control with the player's buttons each input frame. Overwatch keys
   take over Halo's grenade/zoom/flashlight buttons while playing Hanzo on foot. */
/* Resurrect: when a hit would kill you and Mercy can bring you back, you go down instead
   (no damage, no control) until she reaches you and casts it. Otherwise it's a normal death. */
int hm_prevent_death(long index){
    struct object_datum *o;
    /* Mercy: Halo never kills her outright (a melee, a headshot, friendly fire); her own 225 HP is
       counted in hm_mercy_hp and she dies when that runs out */
    if(hm_enabled()&&index!=NONE&&index==hm->mercy&&!hm->mercy_dying)return 1;
    if(!hm_enabled()||!hm_player(index))return 0;
    if(hm->downed)return 1;
    if((o=object_try_and_get(index))&&TEST_FLAG(o->object.damage_flags,_object_dead_bit))return 0;
    if(!hm_alive(hm_unit(hm->mercy))||hm->res_cd>0||!(o=object_try_and_get(index)))return 0;
    /* a fall is a normal death (as in Overwatch: you can't be resurrected off a cliff); only a hit
       from an enemy puts you down for Mercy. Killed in the air, or within a third of a second of
       landing from more than 4 m, counts as a fall. */
    {struct biped_datum *b=biped_try_and_get(index);
     if((b&&TEST_FLAG(b->biped.flags,_biped_airborne_bit))||(hm->ticks-hm->land_tick<10&&hm->land_drop>4.f)){
        fprintf(stderr,"[HM] fall death (drop %.1fm): no Resurrect\n",hm->land_drop);fflush(stderr);return 0;}}
    hm->downed=1;hm->down_time=0;hm->res_cast=0;hm->down_at=o->object.position;
    {   /* the kill feed shows you going down, by whoever hit you last (Mercy then brings you back) */
        struct unit_datum *pu=hm_unit(index);long killer=NONE;unsigned long best=0;int k;
        if(pu)for(k=0;k<MAXIMUM_ATTACKERS_PER_UNIT;k++)if(pu->unit.attackers[k].object_index!=NONE&&pu->unit.attackers[k].game_time_stamp>=best&&pu->unit.attackers[k].game_time_stamp>0){best=pu->unit.attackers[k].game_time_stamp;killer=pu->unit.attackers[k].object_index;}
        hm_feed_add(killer==NONE?NULL:hm_unit_name(killer),killer==NONE?1:!hm_is_enemy(killer),"HANZO",1,NULL,0,0,0);hm_down_feed_tick=hm->ticks;
    }
    SET_FLAG(o->object.damage_flags,_object_cannot_take_damage_bit,TRUE);
    hm->draw=0;hm->storm_left=0;
    fprintf(stderr,"[HM] downed: waiting for Mercy's Resurrect\n");fflush(stderr);
    return 1;
}
static void hm_downed_tick(struct unit_datum *u){
    hm->down_time+=HM_DT;
    /* if Halo already killed the body some other way (a kill volume, a fall, a vehicle), it can't be
       brought back: reviving a dead biped left you a floating "ghost". Let the normal death happen. */
    if(TEST_FLAG(u->object.damage_flags,_object_dead_bit)){
        SET_FLAG(u->object.damage_flags,_object_cannot_take_damage_bit,FALSE);hm->downed=0;
        fprintf(stderr,"[HM] downed body already dead: normal death\n");fflush(stderr);return;
    }
    memset(&u->object.translational_velocity,0,sizeof(real_vector3d));object_set_position(hm->player,&hm->down_at,NULL,NULL);
    if(hm->res_cast>=MC_RES_CAST){
        /* stand him back up properly: a hit that "killed" him can have started Halo's ragdoll (limp
           body) or its dying animation; reviving the body without clearing them left you looking out
           of a crumpled body at ground level, sliding about. */
        {struct biped_datum *b=biped_try_and_get(hm->player);
         fprintf(stderr,"[HM] res: limp=%d anim_state=%d\n",b&&TEST_FLAG(b->biped.flags,_biped_limp_body_physics_active_bit),(int)u->unit.animation.state);
         if(b)biped_stop_limp_body_physics(hm->player);
         u->unit.animation.state=_unit_state_idle;u->unit.animation.desired_state=_unit_state_idle;
         SET_FLAG(u->object.flags,_object_do_not_recompute_node_matrices_bit,FALSE);
         {real_point3d up=hm->down_at;up.z+=.05f;object_set_position(hm->player,&up,NULL,NULL);}}
        SET_FLAG(u->object.damage_flags,_object_cannot_take_damage_bit,FALSE);
        u->object.body_vitality=1;u->object.shield_vitality=1;hm->downed=0;hm->res_cd=MC_RES_CD;hm->resurrects++;hm_sound("mercy_res",1);hm_feed_add("MERCY",1,"HANZO",1,"m_res",0,0,0);hm_say(1,"mercy_vo_res",1,1);hm->res_line=50;hm->hurt_low=0;
        fprintf(stderr,"[HM] Resurrect after %.1fs\n",hm->down_time);fflush(stderr);
    }else if(hm->down_time>MC_RES_WAIT){
        SET_FLAG(u->object.damage_flags,_object_cannot_take_damage_bit,FALSE);hm->downed=0;
        fprintf(stderr,"[HM] Resurrect missed: death\n");fflush(stderr);
        u->object.body_vitality=0;object_deplete_body(hm->player);
    }
}
void hm_input(short gamepad,long unit,unsigned char *buttons){
    struct unit_datum *u;
    if(!hm_enabled()||gamepad!=0||unit==NONE)return;
    u=hm_unit(unit);if(!u||u->object.parent_object_index!=NONE)return;
    hm->in_a1=buttons[6]!=0;  /* throw grenade: Shift / right mouse -> Sonic Arrow */
    hm->in_a2=buttons[11]!=0; /* scope zoom: E -> Storm Arrows */
    hm->in_ult=buttons[5]!=0; /* flashlight: Q -> Dragonstrike */
    hm->in_jump=buttons[0]!=0;
    buttons[6]=buttons[11]=buttons[5]=buttons[1]=0;
    if(getenv("HALO_HM_TEST")&&hm->test_stage==12){int t=hm->ticks-hm->test_tick;if(t>=5&&t<=7)buttons[4]=1;}   /* hidden test: one melee */
    if(hm->downed){buttons[0]=0;hm->in_a1=hm->in_a2=hm->in_ult=hm->in_jump=0;}
}
/* Mercy walks as a real Halo biped: every tick she gets a throttle and a facing like any unit
   (unit_control's fields), and Halo's own biped physics moves her - gravity, ground contact, slopes,
   collision with walls and with you. She is only placed by hand while flying (Guardian Angel,
   flying to a downed ally) or when she has to catch up across a map change. */
/* your health as Overwatch counts it: Halo body + shield together */
static float hm_hp_frac(struct unit_datum *p){
    float mb=object_get_maximum_body_vitality(hm->player,FALSE),ms=object_get_maximum_shield_vitality(hm->player,FALSE);
    if(mb+ms<=0)return p->object.body_vitality;
    return (hm_max(0,p->object.body_vitality)*mb+hm_min(1,hm_max(0,p->object.shield_vitality))*ms)/(mb+ms);
}
static int hm_mercy_jump;   /* set for one tick: she jumps (Halo's own jump) */
static void hm_mercy_drive(struct unit_datum *m,real_vector3d face,float throttle){
    face.k=0;face=hm_normal(face);if(hm_length(face)<.5f){face=m->object.forward;face.k=0;face=hm_normal(face);}
    if(hm_length(face)<.5f){face.i=1;face.j=face.k=0;}
    if(!TEST_FLAG(m->unit.flags,_unit_actively_controlled_bit))unit_set_actively_controlled(hm->mercy,TRUE);
    m->unit.desired_facing_vector=face;m->unit.desired_aiming_vector=face;m->unit.desired_looking_vector=face;
    m->unit.throttle.i=hm_max(0,hm_min(1,throttle));m->unit.throttle.j=m->unit.throttle.k=0;
    m->unit.control_flags=hm_mercy_jump?FLAG(_unit_control_jump_bit):0;m->unit.primary_trigger=0;hm_mercy_jump=0;
}
static void hm_mercy_place(struct unit_datum *m,real_point3d at,const real_vector3d *face){
    real_vector3d f={0,0,0};hm->mercy_position=at;
    if(face){f=*face;f.k=0;f=hm_normal(f);}
    object_set_position(hm->mercy,&at,face&&hm_length(f)>.5f?&f:NULL,NULL);
    memset(&m->object.translational_velocity,0,sizeof(real_vector3d));
}
/* Vehicles (no such thing in Overwatch): when you get in, Mercy takes a free seat of the same
   vehicle, and she gets out when you do. */
static void hm_mercy_ride(struct unit_datum *p){
    struct unit_datum *m=hm_unit(hm->mercy);long veh=p->object.parent_object_index,occ;short s;
    if(!hm_alive(m)||m->object.parent_object_index!=NONE||veh==NONE)return;
    if(hm->ride_cd>0){hm->ride_cd--;return;}
    hm->ride_cd=30;
    {short n=unit_definition_get(unit_get(veh)->definition_index)->unit.seats.count;   /* (Halo's seat checks don't bound the index) */
    for(s=0;s<n&&s<16;s++){occ=NONE;   /* any free seat but the driver's: she rides, she doesn't drive */
        if(unit_seat_is_driver(veh,s))continue;
        if(unit_can_enter_seat(hm->mercy,veh,s,&occ)&&occ==NONE&&unit_enter_seat(hm->mercy,veh,s)){
            fprintf(stderr,"[HM] Mercy rides along (seat %d)\n",s);fflush(stderr);hm_say(1,"mercy_vo_jump",.5f,0);break;}}}
}
/* When the AI pops Valkyrie, the way Mercy players use it: in a fight, not when you're already dead
   (Resurrect is for that). You're hurt (under 70%) while things are shooting, she's under fire, or
   it's been ready 10 s and you're trading hits (you hit something in the last 2 s). */
static float hm_valk_wait;
static int hm_valk_ready(struct unit_datum *player){
    float hp=hm_hp_frac(player);int trading=hm->ticks-hm_hit_tick<60&&hm_hit_tick>0;
    hm_valk_wait+=HM_DT;
    if((hp<.7f&&(hm->mercy_safe<4.f||trading))||hm->mercy_safe<1.f||(hm_valk_wait>10.f&&trading)){hm_valk_wait=0;return 1;}
    return 0;
}
/* Valkyrie: free flight, as in Overwatch - she doesn't need anyone to Guardian Angel to. She holds
   a spot ~2.6 m up, behind and to the right of where you aim, drifting a little, and flies there at
   8 m/s through open air (rising first if something's in the way; lower under a ceiling). Returns 0
   when she can't (too far, boxed in) and the normal movement takes over. */
static int hm_valk_fly(struct unit_datum *m,struct unit_datum *player,real_vector3d *face){
    real_vector3d aim,side,step,d;real_point3d tgt,me=hm->mercy_position,eye,base;struct collision_result c;float dist,sp=OW_PER_TICK(MC_VALK_FLY);
    static float sway;sway+=HM_DT;
    player_control_get_facing_direction(0,&aim);aim.k=0;aim=hm_length(aim)>.01f?hm_normal(aim):player->object.forward;
    side.i=aim.j;side.j=-aim.i;side.k=0;
    tgt=hm_add(player->object.position,aim,-2.f*OW_M);tgt=hm_add(tgt,side,(1.5f+1.2f*sinf(sway*.6f))*OW_M);
    base=tgt;base.z+=.3f;
    {real_vector3d upv;upv.i=upv.j=0;upv.k=(2.6f+.25f*sinf(sway*1.7f))*OW_M;
     if(collision_test_vector(HM_WORLD_FLAGS,&base,&upv,hm->mercy,&c))upv.k*=hm_max(0,c.t-.15f);   /* headroom */
     tgt=hm_add(base,upv,1);}
    d=hm_sub(tgt,me);dist=hm_length(d);
    if(dist>30.f*OW_M)return 0;
    if(dist>.01f){
        float s=hm_min(dist,sp);step=hm_normal(d);step.i*=s;step.j*=s;step.k*=s;
        eye=me;eye.z+=.25f;
        if(collision_test_pill(HM_WORLD_FLAGS,&eye,&step,.13f,hm->mercy,&c)){
            real_vector3d up;up.i=up.j=0;up.k=s;   /* blocked: rise first */
            if(collision_test_pill(HM_WORLD_FLAGS,&eye,&up,.13f,hm->mercy,&c))return 0;
            step=up;
        }
        me=hm_add(me,step,1);
    }
    *face=hm_sub(player->object.position,me);face->k=0;
    hm_mercy_place(m,me,face);
    return 1;
}
static void hm_mercy_tick(struct unit_datum *player){
    struct unit_datum *m=hm_unit(hm->mercy);real_point3d target,eye,peye,next;real_vector3d delta,step,face;struct collision_result c;float distance,speed,thr=0,dpl=0;int j,direct,fly=0,seesyou=1;
    static int ga,stuck;static real_point3d last;
    hm->mode=0;
    if(!hm_alive(m)){
        hm_sound_loop(0,NULL,0);hm->beam_was=0;
        if(hm->mercy!=NONE){object_delete(hm->mercy);hm->mercy=NONE;hm->respawn=240;}
        if(hm->respawn>0){hm->respawn--;return;}
        hm_spawn_mercy(player);return;
    }
    if(m->object.parent_object_index!=NONE){   /* riding in a vehicle */
        hm_sound_loop(0,NULL,0);hm->beam_was=0;ga=0;
        if(player->object.parent_object_index==NONE){if(hm->ride_cd<=0){hm->ride_cd=30;unit_scripting_exit_vehicle(hm->mercy);fprintf(stderr,"[HM] Mercy gets out\n");}else hm->ride_cd--;}
        return;
    }
    if(!ga)hm->mercy_position=m->object.position;   /* where physics put her */
    {   /* her health, Overwatch rules: 225 HP, no friendly fire (you, marines), and no single hit takes
           more than 100 HP - a melee or a headshot doesn't one-shot her. Halo's damage on her is
           converted from its own points; she dies when her HP runs out. */
        float now=m->object.body_vitality,was=hm->mercy_hp_was;
        if(now<was-.00005f){
            long who=NONE;unsigned long best=0;int k;struct object_datum *wo;
            for(k=0;k<MAXIMUM_ATTACKERS_PER_UNIT;k++)if(m->unit.attackers[k].object_index!=NONE&&m->unit.attackers[k].game_time_stamp!=(unsigned long)NONE&&m->unit.attackers[k].game_time_stamp>=best){best=m->unit.attackers[k].game_time_stamp;who=m->unit.attackers[k].object_index;}
            if(who!=NONE&&(unsigned long)game_time_get()-best>2)who=NONE;   /* not this hit */
            {   /* a vehicle that hits her counts as its driver; an empty one (spawned or parked on
                   her, or rolling) does no damage, like everything else that isn't an enemy */
                struct unit_datum *vu=who!=NONE&&!hm_unit(who)?unit_try_and_get(who):NULL;
                if(vu)who=vu->unit.driver_object_index==NONE?hm->player:vu->unit.driver_object_index;
            }
            wo=who!=NONE?object_try_and_get(who):NULL;
            if(who==hm->player||(wo&&!game_team_is_enemy(_game_team_human,wo->object.owner_team_index)))now=was;   /* friendly: no damage */
            else{
                float maxv=object_get_maximum_body_vitality(hm->mercy,FALSE),ow=(was-hm_max(0,now))*maxv/OW_HP;   /* OW HP lost */
                ow=hm_min(ow,100.f);now=was-ow/MC_HP;
                if(ow>.5f)fprintf(stderr,"[HM] Mercy hit %.0f HP (%s) -> %.0f\n",ow,who!=NONE?hm_unit_name(who):"?",hm_max(0,now)*MC_HP);
            }
            m->object.body_vitality=hm_max(0,now);
            if(now<=.001f){
                hm->mercy_dying=1;hm_mercy_unarm(m);unit_kill(hm->mercy);
                fprintf(stderr,"[HM] Mercy killed\n");fflush(stderr);
            }
        }
        if(hm->ticks%30==0)hm_mercy_unarm(m);
    }
    if(m->object.body_vitality<hm->mercy_hp_was-.0005f)hm->mercy_safe=0;else hm->mercy_safe+=HM_DT;
    if(m->object.body_vitality<hm->mercy_hp_was-.02f&&hm->vo_hurt_cd<=0){hm->vo_hurt_cd=12;hm_say(1,"mercy_vo_hurt",.7f,0);}
    /* Overwatch 2's passive health regeneration: out of damage for a few seconds she heals herself
       (mod numbers: after 3 s, 20 HP/s), so chip damage doesn't add up over a whole level */
    if(hm->mercy_safe>3.f&&m->object.body_vitality<1)m->object.body_vitality=hm_min(1,m->object.body_vitality+20.f/MC_HP*HM_DT);
    hm->mercy_hp_was=m->object.body_vitality;
    hm->mercy_fly=0;
    face=hm_sub(player->object.position,m->object.position);
    {int hold=getenv("HALO_HM_TEST")&&(hm->test_stage==7||(hm->test_stage==12&&hm->ticks-hm->test_tick<40));   /* hidden test showcase holds her in place */
    /* Valkyrie: 15 s, faster flight, longer and stronger beam. The AI pops it when you are hurt. */
    hm->mercy_ult=hm_min(MC_VALK_COST,hm->mercy_ult+MC_ULT_PASSIVE*HM_DT);
    if(hm->valk_time>0)hm->valk_time-=HM_DT;
    else if(hm->mercy_ult>=MC_VALK_COST && !hm->downed && hm_valk_ready(player)){
        hm->mercy_ult=0;hm->valk_time=MC_VALK_TIME;hm->valks++;hm_sound("mercy_valk",1);hm_say(1,"mercy_vo_valk",1,1);
        fprintf(stderr,"[HM] Mercy Valkyrie hp=%.2f\n",hm_hp_frac(player));
    }
    if(hm->res_cd>0)hm->res_cd-=HM_DT;
    if(hm->downed){
        /* fly to the body (Guardian Angel), then cast Resurrect within 5.5 m */
        real_point3d body=hm->down_at,me=hm->mercy_position;me.z+=.45f;body.z+=.3f;
        delta=hm_sub(hm->down_at,hm->mercy_position);distance=hm_length(delta);face=delta;
        if(distance<=MC_RES_RANGE*OW_M && hm_sees(me,body,hm->mercy,hm->player)){
            if(hm->res_cast==0)fprintf(stderr,"[HM] Mercy casting Resurrect\n");
            hm->res_cast+=HM_DT;
        }else if(distance>.3f){
            if(distance>MC_GA_TRIGGER*OW_M){
                speed=OW_PER_TICK(MC_GA_SPEED);
                step=hm_normal(delta);step.i*=hm_min(distance,speed);step.j*=hm_min(distance,speed);step.k*=hm_min(distance,speed);
                next=hm_add(hm->mercy_position,step,1);eye=hm->mercy_position;eye.z+=.25f;
                if(!collision_test_pill(HM_WORLD_FLAGS,&eye,&step,.13f,hm->mercy,&c)){hm_mercy_place(m,next,&delta);fly=1;hm->mercy_fly=fabsf(step.k)<.6f*hm_length(step)?1:2;}
            }else thr=1;   /* close: run to the body on her own feet */
        }
        hold=1;
    }
    if(!hold){
    /* Breadcrumbs are checkpointed with the object handle. We prefer visible recent
       player positions, never a straight line through a wall. */
    if(hm->ticks%5==0){hm->trail[hm->trail_head]=player->object.position;hm->trail_head=(hm->trail_head+1)%HM_TRAIL;if(hm->trail_count<HM_TRAIL)hm->trail_count++;}
    /* her spot: ~5 m behind your aim and 2 m to the right - where a pocket Mercy plays in Overwatch,
       inside her 15 m beam, out of your way */
    {real_vector3d aim;player_control_get_facing_direction(0,&aim);aim.k=0;aim=hm_length(aim)>.01f?hm_normal(aim):player->object.forward;
    target=player->object.position;target.x-=aim.i*1.8f;target.y-=aim.j*1.8f;
    target.x+=aim.j*.65f;target.y-=aim.i*.65f;
    if(!hm_safe(&target,hm->mercy))target=hm->trail_count?hm->trail[(hm->trail_head-1+HM_TRAIL)%HM_TRAIL]:player->object.position;}
    eye=hm->mercy_position;eye.z+=.3f;peye=target;peye.z+=.3f;
    direct=hm_sees(eye,peye,hm->mercy,hm->player);
    {real_point3d pe=player->object.position;pe.z+=.45f;seesyou=hm_sees(eye,pe,hm->mercy,hm->player);}
    if(!direct){
        for(j=1;j<=hm->trail_count;j++){
            real_point3d q=hm->trail[(hm->trail_head-j+HM_TRAIL)%HM_TRAIL];real_point3d qe=q;qe.z+=.3f;
            if(hm_sees(eye,qe,hm->mercy,hm->player)){target=q;break;}
        }
    }
    delta=hm_sub(target,hm->mercy_position);distance=hm_length(delta);
    if(hm->ga_cd>0)hm->ga_cd-=HM_DT;
    if(ga && (!direct || distance<.5f)){
        ga=0;memset(&m->object.translational_velocity,0,sizeof(real_vector3d));hm->ga_cd=MC_GA_COOLDOWN;   /* Guardian Angel ends on arrival or lost sight */
        /* the Mercy-player move: the momentum off the end of Guardian Angel into a jump, then gliding
           down with Angelic Descent */
        if(direct&&rand()%3==0){hm_mercy_jump=1;m->object.translational_velocity.k=OW_PER_TICK(6.5f);fprintf(stderr,"[HM] Mercy GA jump\n");}
    }
    if(hm->valk_time>0&&!ga&&hm->bsp==global_structure_bsp_index_get()&&hm_valk_fly(m,player,&face)){fly=1;hm->mercy_fly=1;}
    else if(distance>12 || hm->bsp!=global_structure_bsp_index_get()){
        if(hm_safe(&target,hm->mercy)){hm_mercy_place(m,target,&face);hm->trail_count=0;fly=1;fprintf(stderr,"[HM] Mercy safe catch-up\n");}
    }else{
        /* Guardian Angel: fly straight to the ally she can see, within range */
        {real_vector3d pr=hm_sub(player->object.position,hm->mercy_position);pr.k=0;dpl=hm_length(pr)/OW_M;}
        if(!ga && hm->ga_cd<=0 && direct && (dpl>MC_GA_TRIGGER || (hm->mercy_safe<.4f && dpl>8.f) || (target.z-hm->mercy_position.z>.9f && !TEST_FLAG(((struct biped_datum *)player)->biped.flags,_biped_airborne_bit))) && distance<=MC_GA_RANGE*OW_M){   /* (shot while away from you: she Guardian Angels back to you, as Mercy players do) */ga=1;fprintf(stderr,"[HM] Mercy Guardian Angel %.1fm\n",distance/OW_M);hm_sound("mercy_ga",1);}
        if(ga){
            speed=OW_PER_TICK(hm->valk_time>0?MC_VALK_GA:MC_GA_SPEED);
            step=hm_normal(delta);step.i*=hm_min(distance,speed);step.j*=hm_min(distance,speed);step.k*=hm_min(distance,speed);
            next=hm_add(hm->mercy_position,step,1);eye=hm->mercy_position;eye.z+=.25f;
            /* Guardian Angel flies straight at you in 3D (up onto ledges and roofs); only walls stop it */
            if(!collision_test_pill(HM_WORLD_FLAGS,&eye,&step,.13f,hm->mercy,&c)){hm_mercy_place(m,next,&delta);fly=1;hm->mercy_fly=fabsf(step.k)<.6f*hm_length(step)?1:2;}
            else ga=0;
        }else{
            /* Pocket Mercy spacing, as players do it in Overwatch: she holds her ground anywhere 5-9 m from
               you with you in sight (healing range is 15 m) and only moves when you get away from her
               (past 9 m: she runs to her spot ~6 m behind you and stops once inside 7 m) or come too
               close (under 4 m: she backs off until 5 m). Her spot no longer swings round you every
               time you turn. */
            real_vector3d flat=delta,rel=hm_sub(m->object.position,player->object.position);float d2,dp;
            flat.k=0;d2=hm_length(flat);rel.k=0;dp=hm_length(rel)/OW_M;
            /* (sight here means sight of YOU: your own body can hide her spot behind you, and she used
               to keep running into you trying to reach it) */
            if(dp>=4.f&&hm->mercy_moving==0&&(dp>9.f||!seesyou))hm->mercy_moving=1;
            if(hm->mercy_moving==1&&((dp<7.f&&seesyou)||dp<6.f||d2<.12f))hm->mercy_moving=0;   /* inside 5.5 m she stops even if a jump or a crate hides you for a moment */
            if(dp<4.f){   /* too close (you walked into her, or she ran into you): back off first */
                if(hm->mercy_moving!=2)fprintf(stderr,"[HM] Mercy backs off (%.1fm)\n",dp);
                hm->mercy_moving=2;face=hm_length(rel)>.01f?rel:player->object.forward;thr=.55f;
            }else if(hm->mercy_moving==1&&d2>.12f){face=flat;thr=hm_min(1.f,.4f+d2/.5f)*(MC_WALK_SPEED*OW_M/2.25f);}
            else if(hm->mercy_moving==2&&dp<5.f){face=rel;thr=.55f;}
            else if(hm->mercy_moving==2)hm->mercy_moving=0;
            else{
                /* holding her ground like a player does: every few seconds she repositions a couple of
                   metres sideways (staying 5-9 m from you, on solid ground, with you in sight),
                   sometimes with a hop, instead of standing frozen at a fixed point */
                static int wander_t=60,wandering;static real_point3d wander_to;
                /* in a fight (she's been shot in the last 3 s, you're hurt, or she has her blaster out)
                   she keeps moving like a player dodging - short side-steps every half second and more
                   hops - instead of the slow repositioning she does when it's quiet */
                int fight=hm->mercy_safe<3.f||hm_hp_frac(player)<.8f||hm->mercy_gun;
                if(fight&&wander_t>27)wander_t=12+rand()%16;
                if(wandering){
                    real_vector3d w=hm_sub(wander_to,m->object.position);w.k=0;
                    if(hm_length(w)<.1f||--wandering<=0)wandering=0;else{face=w;thr=fight?.9f:.45f;}
                }else if(--wander_t<=0){
                    real_vector3d side;float r=((rand()%2)?1.f:-1.f)*(fight?.8f+(rand()%80)/100.f:1.5f+(rand()%150)/100.f)*OW_M;real_point3d q,qe,pe;
                    wander_t=fight?12+rand()%16:45+rand()%60;
                    side.i=-rel.j;side.j=rel.i;side.k=0;side=hm_normal(side);
                    q=hm_add(m->object.position,side,r);
                    {real_vector3d qr=hm_sub(q,player->object.position);qr.k=0;float qd=hm_length(qr)/OW_M;   /* keep inside the band */
                     if(qd<5.5f||qd>8.5f){qr=hm_normal(qr);q=hm_add(player->object.position,qr,7.f*OW_M);}}
                    qe=q;qe.z+=.3f;pe=player->object.position;pe.z+=.4f;
                    if(hm_safe(&q,hm->mercy)&&hm_sees(qe,pe,hm->mercy,hm->player)){
                        wander_to=q;wandering=fight?20:60;if(rand()%(fight?3:4)==0){hm_mercy_jump=1;hm_say(1,"mercy_vo_jump",fight?.15f:.4f,0);}
                    }
                }
                if(!wandering){
                    /* standing: she doesn't stare at the back of your head - she glances where you're
                       aiming, around her, back at you. Kept within 35 degrees of you while her beam is
                       on you (it's locked to you), wider when it isn't. */
                    static int look_t;static float look_a;real_vector3d to=hm_sub(player->object.position,m->object.position),aim;float base,lim=hm->beam_was?.6f:1.2f;
                    to.k=0;to=hm_normal(to);base=atan2f(to.j,to.i);
                    if(--look_t<=0){int r=rand()%4;look_t=40+rand()%80;
                        if(r==0)look_a=0;
                        else if(r==1){player_control_get_facing_direction(0,&aim);look_a=atan2f(aim.j,aim.i)-base;while(look_a>3.1416f)look_a-=6.2832f;while(look_a<-3.1416f)look_a+=6.2832f;}
                        else look_a=((rand()%2)?1:-1)*(.3f+(rand()%90)/100.f);}
                    {float a=base+hm_max(-lim,hm_min(lim,look_a));face.i=cosf(a);face.j=sinf(a);face.k=0;}
                }
            }
            /* stuck on a ledge or a crate for 1.5 s: hop over it the way she does in Overwatch (Guardian Angel) */
            if(thr>.3f && hm_length(hm_sub(m->object.position,last))<.004f){if(++stuck>45 && direct){ga=1;stuck=0;fprintf(stderr,"[HM] Mercy unstuck: Guardian Angel\n");}}
            else stuck=0;
        }
    }
    hm->bsp=global_structure_bsp_index_get();
    }}
    last=m->object.position;
    if(!fly){
        /* Angelic Descent: when she drops off something she glides down slowly, as in Overwatch */
        struct biped_datum *mb=biped_try_and_get(hm->mercy);
        if(mb&&TEST_FLAG(mb->biped.flags,_biped_airborne_bit)&&m->object.translational_velocity.k<-OW_PER_TICK(2.5f))m->object.translational_velocity.k=-OW_PER_TICK(2.5f);
        hm_mercy_drive(m,face,thr);
    }
    else{m->unit.throttle.i=m->unit.throttle.j=m->unit.throttle.k=0;m->unit.primary_trigger=0;m->unit.control_flags=0;}
    eye=hm->mercy_position;eye.z+=.45f;unit_get_camera_position(hm->player,&peye);
    if(hm->valk_time>0)eye.z+=HM_VALK_LIFT;
    if(!hm->downed && hm_length(hm_sub(eye,peye))<(hm->valk_time>0?MC_VALK_RANGE:MC_RANGE)*OW_M && hm_sees(eye,peye,hm->mercy,hm->player)){
        /* Your 250 HP is Halo's body + shield together (the HUD shows both), so "hurt" means either
           is down. Healing fills body first, then shield, at 60 HP/s (65 in Valkyrie). Only a fully
           topped-up ally gets the blue damage boost, like a pocket Mercy in Overwatch. */
        float mb=object_get_maximum_body_vitality(hm->player,FALSE),ms=object_get_maximum_shield_vitality(hm->player,FALSE);
        float body=player->object.body_vitality,shield=player->object.shield_vitality;
        int hurt=body<.995f||(ms>0&&shield<.995f);
        if(hurt){
            float pts=(hm->valk_time>0?MC_VALK_HEAL:MC_HEAL_PER_S)*OW_HP*HM_DT,give,done=0;   /* Halo vitality points this tick */
            if(mb>0&&body<1){give=hm_min(pts,(1-body)*mb);player->object.body_vitality=body+give/mb;pts-=give;done+=give;}
            else if(mb<=0&&body<1){player->object.body_vitality=hm_min(1,body+.4f*HM_DT);}
            if(ms>0&&pts>0&&shield<1){give=hm_min(pts,(1-hm_max(0,shield))*ms);player->object.shield_vitality=hm_max(0,shield)+give/ms;done+=give;}
            if(hm->valk_time<=0)hm->mercy_ult=hm_min(MC_VALK_COST,hm->mercy_ult+done/OW_HP);
            /* Sympathetic Recovery (Overwatch 2 passive): she heals herself for 25% of the healing she does */
            if(m->object.body_vitality<1)m->object.body_vitality=hm_min(1,m->object.body_vitality+.25f*done/OW_HP/MC_HP);
            hm->mode=1;hm->healed++;
        }else hm->mode=2;
    }
    /* Valkyrie chains her beam: every ally within its 30 m that she can see (marines, crew) is
       healed at Valkyrie's 65 HP/s too, and the beams are drawn (hm_chain, hm_visuals.h). */
    hm_chain_n=0;
    if(hm->valk_time>0&&!hm->downed){
        struct object_iterator it;struct unit_datum *t;real_point3d me=hm->mercy_position;me.z+=.45f;
        object_iterator_new(&it,_object_mask_biped,0);
        while((t=object_iterator_next(&it))!=NULL&&hm_chain_n<HM_CHAIN){
            real_point3d c=t->object.position;float mb,ms,pts,give;
            if(it.index==hm->player||it.index==hm->mercy||hm_is_enemy(it.index)||!hm_alive(t))continue;
            if(t->unit.actor_index==NONE&&t->definition_index==player->definition_index)continue;   /* (test dummies) */
            c.z+=.3f;if(hm_length(hm_sub(c,me))>MC_VALK_RANGE*OW_M||!hm_sees(me,c,hm->mercy,it.index))continue;
            hm_chain[hm_chain_n++]=it.index;
            mb=object_get_maximum_body_vitality(it.index,FALSE);ms=object_get_maximum_shield_vitality(it.index,FALSE);pts=MC_VALK_HEAL*OW_HP*HM_DT;
            if(mb>0&&t->object.body_vitality<1){give=hm_min(pts,(1-t->object.body_vitality)*mb);t->object.body_vitality+=give/mb;pts-=give;}
            if(ms>0&&pts>0&&t->object.shield_vitality<1)t->object.shield_vitality=hm_min(1,hm_max(0,t->object.shield_vitality)+pts/ms);
        }
    }
    /* Caduceus Blaster. A pocket Mercy's job is the beam: while you're topped up she keeps damage-
       boosting you and only pulls her pistol for a threat that's on her (it shot her, or it's within
       ~10 m of her), or when you're out of her beam's reach. Threats only (hm_threat): never the
       Monitor, never someone who isn't fighting you. She shoots like a decent player, not an aimbot:
       0.5-0.9 s to react to a new target, bursts of 4-8 shots with short pauses, a 20-round clip
       with Overwatch's 1.4 s reload, and a hit chance that falls off with distance and target speed. */
    if(hm->gun_flash>0)hm->gun_flash--;
    {
        long best=NONE;float bd=1e9f;real_point3d me=m->object.position,bh,you=player->object.position;struct object_iterator it;struct unit_datum *t;int want,boosting=hm->mode==2;
        me.z+=.45f;
        if(hm->mode!=1&&hm->valk_time<=0&&!hm->downed&&!(hm->test_stage==7&&getenv("HALO_HM_TEST"))){   /* (not at the test showcase dummy) */
            object_iterator_new(&it,_object_mask_biped,0);
            while((t=object_iterator_next(&it))!=NULL){
                real_point3d h;float d,dm;int th=hm_threat(it.index,t,you);
                if(!th)continue;
                unit_get_head_position(it.index,&h);h.z-=.12f;d=hm_length(hm_sub(h,me));dm=d/OW_M;
                if(dm>MC_GUN_RANGE)continue;
                /* while she's boosting you, only something that's on HER is worth dropping the beam for */
                if(boosting&&!(hm_attacked_by(hm->mercy,it.index,90)||dm<10.f))continue;
                if(th==2)d*=.6f;   /* whoever is shooting at you two comes first */
                if(d<bd&&hm_sees(me,h,hm->mercy,it.index)){bd=d;best=it.index;bh=h;}
            }
        }
        want=best!=NONE;
        if(want!=hm->mercy_gun){hm->gun_swap+=HM_DT;if(hm->gun_swap>=.4f){hm->mercy_gun=want;hm->gun_swap=0;hm->gun_cd=.15f;
            fprintf(stderr,"[HM] Mercy %s\n",want?"Caduceus Blaster":"Caduceus Staff");}}
        else hm->gun_swap=0;
        if(best!=hm->gun_target){hm->gun_target=best;hm->gun_react=.5f+(rand()%40)/100.f;hm->gun_burst=4+rand()%5;}
        if(hm->gun_reload>0){hm->gun_reload-=HM_DT;if(hm->gun_reload<=0)hm->gun_used=0;}
        if(hm->mercy_gun){
            hm->mode=0;   /* no beam while she shoots */
            if(best!=NONE){
                real_vector3d d=hm_normal(hm_sub(bh,me));
                if(thr<.05f){real_vector3d f=d;f.k=0;f=hm_normal(f);m->unit.desired_facing_vector=f;}   /* standing: turn to the target */
                m->unit.desired_aiming_vector=d;m->unit.desired_looking_vector=d;
                if(hm->gun_react>0)hm->gun_react-=HM_DT;
                else if(hm->gun_pause>0)hm->gun_pause-=HM_DT;
                else if(hm->gun_reload<=0&&(hm->gun_cd-=HM_DT)<=0){
                    struct unit_datum *tu=hm_unit(best);
                    float dm=hm_length(hm_sub(bh,me))/OW_M,sp=tu?hm_length(tu->object.translational_velocity)*30.f/OW_M:0;   /* m, m/s */
                    float chance=.55f-.43f*hm_min(1,hm_max(0,(dm-5.f)/25.f));real_point3d at=bh;int hit;
                    if(sp>3.f)chance*=.65f;if(thr>.3f)chance*=.8f;   /* moving targets, and shooting on the move */
                    hit=rand()%1000<(int)(chance*1000);
                    hm->gun_cd=1.f/MC_GUN_RATE;hm->gun_shots++;hm->gun_used++;
                    if(hit){hm_by_mercy=1;hm_hurt(best,MC_GUN_DMG,0,1,hm->damage,NULL,me,d);hm_by_mercy=0;}
                    else{float sc=.004f+dm*.0004f;at.x+=((rand()%100)-50)*sc;at.y+=((rand()%100)-50)*sc;at.z+=((rand()%100)-50)*sc;}
                    hm->gun_from=me;hm->gun_to=at;hm->gun_flash=2;hm_sound("mercy_blaster",.6f);
                    if(hm->gun_used>=20){hm->gun_reload=1.4f;fprintf(stderr,"[HM] Mercy reloads\n");}
                    else if(--hm->gun_burst<=0){hm->gun_burst=4+rand()%5;hm->gun_pause=.35f+(rand()%55)/100.f;}
                }
            }
        }
    }
    /* her Caduceus Staff beam sounds. The hum used to come back over and over: every time the beam
       flickered (a frame without sight of you, heal <-> boost) it counted as a new connect and the
       loop restarted. Now the beam only "connects" after it has been off for 2 s: then the connect
       sound plays and the heal/boost hum runs for 1.2 s and fades out by 2 s. Staying on the beam,
       switching heal <-> boost, or a brief loss of sight makes no sound. */
    {
        static float off=10,env=10;static int was;float g=0;
        if(hm->mode){
            if(!was&&off>=2.f){env=0;hm_sound("mercy_beam_on",.5f);}
            off=0;
        }else off+=HM_DT;
        if(hm->mode==2&&hm->beam_was!=2&&hm->vo_boost_cd<=0){hm->vo_boost_cd=25;hm_say(0,"hanzo_vo_boosted",.4f,0);}   /* "The dragon stirs within me" */
        was=hm->mode!=0;hm->beam_was=hm->mode;
        env+=HM_DT;
        if(hm->mode&&env<2.f)g=env<1.2f?.15f:.15f*(2.f-env)/.8f;
        hm_sound_loop(0,g>0?(hm->mode==1?"mercy_heal_loop":"mercy_boost_loop"):NULL,g);
    }
}
static void hm_test(struct unit_datum *u){
    /* Opt-in hidden regression scenario; never inject OS keyboard/mouse input. */
    if(!getenv("HALO_HM_TEST"))return;
    if(hm->test_stage==0 && hm->ticks>60 && hm->mercy!=NONE){
        u->object.body_vitality=.35f;u->object.shield_vitality=.2f;hm->test_stage=1;hm->test_tick=hm->ticks;
        fprintf(stderr,"[HM_TEST] injury body=%.3f\n",u->object.body_vitality);
    }
    if(hm->test_stage==1 && hm->ticks-hm->test_tick==20)fprintf(stderr,"[HM_TEST] heal check mode=%d (1=heal 2=boost) body=%.2f shield=%.2f\n",hm->mode,u->object.body_vitality,u->object.shield_vitality);
    if(hm->test_stage==1 && u->object.body_vitality>=.999f && u->object.shield_vitality>=.99f){
        struct object_placement_data p;struct unit_datum *target;real_vector3d f;
        player_control_get_facing_direction(0,&f);f.k=0;f=hm_normal(f);
        object_placement_data_new(&p,u->definition_index,NONE);p.position=hm_add(u->object.position,f,2.2f);p.owner_team_index=_game_team_covenant;
        if(hm_safe(&p.position,hm->player)){
            hm->test_target=object_new(&p);target=hm_unit(hm->test_target);
            if(target){target->object.owner_team_index=_game_team_covenant;target->object.maximum_shield_vitality=0;target->object.shield_vitality=0;}
        }
        fprintf(stderr,"[HM_TEST] healed body=%.3f shield=%.2f heal_ticks=%ld target=%ld\n",u->object.body_vitality,u->object.shield_vitality,hm->healed,hm->test_target);
        hm->test_stage=2;hm->test_tick=hm->ticks;
    }
    if(hm->test_stage==2 && hm->ticks-hm->test_tick>30){
        struct unit_datum *target=hm_unit(hm->test_target);real_point3d p;real_vector3d f;
        if(target){unit_get_camera_position(hm->player,&p);f=hm_sub(target->object.position,p);f.k+=.38f;f=hm_normal(f);player_control_set_facing(0,&f);}
        hm_fire(u,1);hm->test_stage=3;hm->test_tick=hm->ticks;
    }
    if(hm->test_stage==3 && hm->ticks-hm->test_tick>60){
        fprintf(stderr,"[HM_TEST] RESULT shots=%ld hits=%ld healed_ticks=%ld boosted=%ld mercy=%ld body=%.3f\n",hm->shots,hm->hits,hm->healed,hm->boosted,hm->mercy,u->object.body_vitality);fflush(stderr);hm->test_stage=4;hm->test_tick=hm->ticks;
    }
    /* Then hold and release the trigger like a player (draw, hold, release, idle) on a
       120-tick cycle so periodic screenshots land on every viewmodel phase. */
    if(hm->test_stage==4){
        int phase=(hm->ticks-hm->test_tick)%120;hm->test_hold=phase<50;
        if(hm->ticks-hm->test_tick>=360){hm->test_stage=5;hm->test_tick=hm->ticks;hm->test_hold=0;}
    }
    /* Kit test: three enemy targets ahead, Storm Arrows into them, Sonic Arrow, a hop + Lunge,
       then Dragonstrike down the line. Inputs are injected through hm->test_in. */
    if(hm->test_stage==5){
        int t=hm->ticks-hm->test_tick,k;real_vector3d f;
        if(t==1){
            player_control_get_facing_direction(0,&f);f.k=0;f=hm_normal(f);
            for(k=0;k<3;k++){
                struct object_placement_data p;struct unit_datum *e;
                object_placement_data_new(&p,u->definition_index,NONE);
                p.position=hm_add(u->object.position,f,2.5f+1.2f*k);p.position.x+=(k-1)*.4f*f.j;p.position.y-=(k-1)*.4f*f.i;p.owner_team_index=_game_team_covenant;
                hm->test_targets[k]=NONE;
                if(hm_safe(&p.position,hm->player)){hm->test_targets[k]=object_new(&p);e=hm_unit(hm->test_targets[k]);
                    if(e){e->object.owner_team_index=_game_team_covenant;}}
            }
            hm->ult=HZ_ULT_COST;
            fprintf(stderr,"[HM_TEST] kit targets %ld %ld %ld\n",hm->test_targets[0],hm->test_targets[1],hm->test_targets[2]);
        }
        /* aim at the nearest live target */
        for(k=0;k<3;k++){struct unit_datum *e=hm_unit(hm->test_targets[k]);if(hm_alive(e)){real_point3d c,h;unit_get_camera_position(hm->player,&c);unit_get_head_position(hm->test_targets[k],&h);h.z-=.05f;f=hm_normal(hm_sub(h,c));player_control_set_facing(0,&f);break;}}
        hm->test_in=0;
        if(t==5)hm->test_in=2;                     /* E: Storm Arrows */
        hm->test_hold=(t>8&&t<75)||(t>95&&t<125);   /* fire storm arrows; then a charged sonic arrow */
        if(t==85)hm->test_in=1;                    /* Shift: Sonic Arrow */
        if(t==140){hm->test_mark=u->object.position;u->object.translational_velocity.k=OW_PER_TICK(5.f);} /* hop */
        if(t==146)hm->test_in=8;                   /* jump in the air: Lunge */
        if(t==170)fprintf(stderr,"[HM_TEST] lunge moved %.2f m horizontally\n",sqrtf((u->object.position.x-hm->test_mark.x)*(u->object.position.x-hm->test_mark.x)+(u->object.position.y-hm->test_mark.y)*(u->object.position.y-hm->test_mark.y))/OW_M);
        if(t==200)hm->test_in=4;                   /* Q: Dragonstrike */
        if(t==420){
            int alive=0;for(k=0;k<3;k++)alive+=hm_alive(hm_unit(hm->test_targets[k]));
            fprintf(stderr,"[HM_TEST] KIT RESULT shots=%ld hits=%ld heads=%ld kills=%ld targets_alive=%d sonic=%.1f ult=%.0f feed=%ld\n",hm->shots,hm->hits,hm->headshots,hm->kills,alive,hm->sonic_time,hm->ult,hm_feed_kills);fflush(stderr);
            hm->test_stage=6;hm->test_tick=hm->ticks;
        }
    }
    /* Guardian Angel test: every 120 ticks put Mercy 10-12 m away in plain view of the player,
       then watch her fly back. The camera faces her so screenshots catch the flight pose. */
    if(hm->test_stage==6){
        int t=hm->ticks-hm->test_tick,k,d;struct unit_datum *m=hm_unit(hm->mercy);
        if(hm_alive(m)){
            real_point3d c;real_vector3d f;unit_get_camera_position(hm->player,&c);
            if(t%120==1&&t<360){
                for(k=0;k<8;k++)for(d=0;d<3;d++){
                    float a=k*.785398f,r=(18.f-d*.5f)*OW_M;real_point3d q=u->object.position,qe;
                    q.x+=cosf(a)*r;q.y+=sinf(a)*r;qe=q;qe.z+=.3f;
                    if(hm_safe(&q,hm->mercy)&&hm_sees(qe,c,hm->mercy,hm->player)){
                        hm->mercy_position=q;object_set_position(hm->mercy,&q,NULL,NULL);
                        f=hm_normal(hm_sub(qe,c));player_control_set_facing(0,&f);   /* watch her fly in */
                        fprintf(stderr,"[HM_TEST] GA setup mercy %.1fm away\n",r/OW_M);goto placed;
                    }
                }
                fprintf(stderr,"[HM_TEST] GA setup: no clear spot\n");
                placed:;
            }
            if(t%120>1&&t%120<15&&t<360){real_point3d mp=hm->mercy_position;mp.z+=.4f;f=hm_normal(hm_sub(mp,c));player_control_set_facing(0,&f);} /* follow her launch */
            if(t%120==40&&t<360)fprintf(stderr,"[HM_TEST] GA after 40 ticks: mercy %.1fm from player\n",hm_length(hm_sub(hm->mercy_position,u->object.position))/OW_M);
        }
        if(t==360){fprintf(stderr,"[HM_TEST] GA RESULT done\n");fflush(stderr);hm->test_stage=7;hm->test_tick=hm->ticks;}
    }
    /* Showcase: Mercy held 2.4 m in front of the camera, facing it, idling with her staff,
       for 300 ticks so the periodic screenshots catch her from the front. */
    if(hm->test_stage==7){
        int t=hm->ticks-hm->test_tick;real_point3d c,q,qe;real_vector3d f;
        unit_get_camera_position(hm->player,&c);
        if(t==1){
            player_control_get_facing_direction(0,&f);f.k=0;f=hm_normal(f);
            q=hm_add(u->object.position,f,2.4f*OW_M);
            if(hm_safe(&q,hm->mercy)){real_vector3d back=f;back.i=-f.i;back.j=-f.j;hm->mercy_position=q;object_set_position(hm->mercy,&q,&back,NULL);}
            {   /* and a revealed enemy for the Sonic Arrow's x-ray outline: an unkillable dummy 5 m out to the left */
                struct object_placement_data p;struct unit_datum *e;real_vector3d l;l.i=-f.j;l.j=f.i;l.k=0;
                object_placement_data_new(&p,u->definition_index,NONE);p.position=hm_add(hm_add(u->object.position,f,5.f*OW_M),l,2.f*OW_M);p.owner_team_index=_game_team_covenant;
                hm->test_target=NONE;
                if(hm_safe(&p.position,hm->player)){hm->test_target=object_new(&p);e=hm_unit(hm->test_target);
                    if(e){e->object.owner_team_index=_game_team_covenant;SET_FLAG(e->object.damage_flags,_object_cannot_take_damage_bit,TRUE);
                        hm->sonic_point=hm_add(e->object.position,f,-1.f*OW_M);hm->sonic_dir=f;hm->sonic_time=6.f;}}
                fprintf(stderr,"[HM_TEST] showcase sonic dummy=%ld\n",hm->test_target);
            }
            fprintf(stderr,"[HM_TEST] showcase mercy\n");
        }
        qe=hm->mercy_position;qe.z+=.35f;f=hm_normal(hm_sub(qe,c));player_control_set_facing(0,&f);
        if(t==60||t==130)hm_screenshot_request();   /* Hanzo's cutscene body is drawn beside her (idle, then run) */
        if(t>=100&&t<=110){   /* combat feedback showcase: a critical hit marker, a damage arc from Mercy's side, low-health edges */
            hm_test_fx=1;hm_hit_tick=hm->ticks;hm_hit_crit=1;hm_hit_kill=0;hm_dmg[0].tick=hm->ticks;hm_dmg[0].from=hm->mercy;
            if(t==104)hm_screenshot_request();
        }else hm_test_fx=0;
        if(t>=150){if(hm->test_target!=NONE&&object_try_and_get(hm->test_target)){object_delete(hm->test_target);hm->test_target=NONE;}hm->sonic_time=0;
            hm->test_stage=8;hm->test_tick=hm->ticks;fprintf(stderr,"[HM_TEST] showcase done\n");fflush(stderr);}
    }
    /* Valkyrie: full ult + an injured player; she pops it, hovers and heals at 65/s. */
    if(hm->test_stage==8){
        int t=hm->ticks-hm->test_tick;real_point3d c,qe;real_vector3d f;
        unit_get_camera_position(hm->player,&c);
        if(t==1){hm->mercy_ult=MC_VALK_COST;u->object.body_vitality=.35f;u->object.shield_vitality=0;hm_hit_tick=hm->ticks;fprintf(stderr,"[HM_TEST] valkyrie setup body=.35 (in a fight)\n");}
        if(t==20||t==45){struct unit_datum *mm=hm_unit(hm->mercy);if(mm)fprintf(stderr,"[HM_TEST] valkyrie flight: mercy %.1fm above you\n",(mm->object.position.z-u->object.position.z)/OW_M);if(t==45)hm_screenshot_request();}
        if(t>=40&&t<=46){qe=hm->mercy_position;qe.z+=.35f;f=hm_normal(hm_sub(qe,c));player_control_set_facing(0,&f);}   /* look up at her for the shot */
        if(t==60)fprintf(stderr,"[HM_TEST] VALK RESULT valks=%ld valk_time=%.1f body=%.3f mode=%d\n",hm->valks,hm->valk_time,u->object.body_vitality,hm->mode);
        if(t>=200){hm->test_stage=9;hm->test_tick=hm->ticks;fflush(stderr);}
    }
    /* Resurrect: a lethal hit with Mercy nearby and Resurrect ready */
    if(hm->test_stage==9){
        int t=hm->ticks-hm->test_tick;real_point3d c,qe;real_vector3d f;
        unit_get_camera_position(hm->player,&c);
        qe=hm->mercy_position;qe.z+=.35f;f=hm_normal(hm_sub(qe,c));player_control_set_facing(0,&f);
        if(t==1&&hm->damage!=NONE){
            struct damage_data d;real_vector3d dir;dir.i=dir.j=0;dir.k=-1;hm->res_cd=0;
            damage_data_new(&d,hm->damage);d.multiplier=100.f;d.origin=u->object.position;d.epicenter=u->object.position;d.direction=dir;
            object_cause_damage(&d,hm->player,0,0,0,&dir);
            fprintf(stderr,"[HM_TEST] lethal hit downed=%d body=%.3f dead=%d\n",hm->downed,u->object.body_vitality,TEST_FLAG(u->object.damage_flags,_object_dead_bit)?1:0);
        }
        if(t==20)hm_screenshot_request();   /* down: the kill feed's skull entry, the Resurrect icon */
        if(t==150){fprintf(stderr,"[HM_TEST] RES RESULT resurrects=%ld downed=%d body=%.3f\n",hm->resurrects,hm->downed,u->object.body_vitality);fflush(stderr);hm->test_stage=10;hm->test_tick=hm->ticks;}
    }
    /* Wall Climb: stand at a wall within ~36 m, face it, hop and hold jump */
    if(hm->test_stage==10){
        int t=hm->ticks-hm->test_tick,k;static float zmax;
        if(t>1&&u->object.position.z>zmax)zmax=u->object.position.z;
        if(t==1){zmax=-1e9f;
            int found=0;
            for(k=0;k<48&&!found;k++){   /* 16 directions x 3 heights (rising sand hides low rays) */
                float a=(k%16)*.3927f;real_point3d p=u->object.position;real_vector3d d;struct collision_result c;
                d.i=cosf(a)*15.f;d.j=sinf(a)*15.f;d.k=0;p.z+=.6f+.6f*(k/16);
                int hit=collision_test_vector(HM_WORLD_FLAGS,&p,&d,hm->player,&c);
                if(hit&&c.type==_collision_result_object&&hm_unit(c.object_index))hit=0;   /* a rock or a wall, not a person */
                if(hit&&fabsf(c.plane.n.k)<.6f)fprintf(stderr,"[HM_TEST] climb probe dir=%d dist=%.1fm nz=%.2f\n",k,hm_length(hm_sub(c.point,p))/OW_M,c.plane.n.k);
                if(hit&&fabsf(c.plane.n.k)<.6f){
                    real_vector3d f=hm_normal(d);real_point3d q=c.point;q.x-=f.i*.22f;q.y-=f.j*.22f;
                    {struct collision_result g;real_vector3d down;down.i=down.j=0;down.k=-3.f;   /* stand on the ground below the hit */
                     if(collision_test_vector(HM_STRUCTURE_FLAGS,&q,&down,hm->player,&g))q.z=g.point.z+.05f;}
                    if(!hm_safe(&q,hm->player))fprintf(stderr,"[HM_TEST] climb probe dir=%d spot unsafe\n",k);
                    else{
                        object_set_position(hm->player,&q,&f,NULL);player_control_set_facing(0,&f);hm->test_mark=q;found=1;
                        fprintf(stderr,"[HM_TEST] climb wall found dir=%d at %.1fm\n",k,hm_length(hm_sub(c.point,p))/OW_M);
                    }
                }
            }
            if(!found){fprintf(stderr,"[HM_TEST] CLIMB RESULT no wall nearby\n");fflush(stderr);hm->test_stage=11;hm->test_tick=hm->ticks;}
        }
        if(t==4)u->object.translational_velocity.k=OW_PER_TICK(5.f);   /* hop */
        hm->test_in=(t>=6&&t<=45)?8:0;                             /* hold jump into the wall */
        if(t==14||t==26||t==38)hm_screenshot_request();            /* the first-person climb */
        if(t==50){fprintf(stderr,"[HM_TEST] CLIMB RESULT rose=%.2fm\n",(zmax-hm->test_mark.z)/OW_M);fflush(stderr);hm->test_stage=11;hm->test_tick=hm->ticks;}
    }
    /* Melee test: one press of Halo's melee button (injected through hm_input) */
    if(hm->test_stage==12){
        int t=hm->ticks-hm->test_tick;struct unit_datum *mm=hm_unit(hm->mercy);
        if(t<=10&&mm){   /* Mercy right in front of you: your punch must not hurt her (no friendly fire) */
            real_vector3d f;real_point3d q;player_control_get_facing_direction(0,&f);f.k=0;f=hm_normal(f);
            q=hm_add(u->object.position,f,.75f*OW_M);if(t==1)fprintf(stderr,"[HM_TEST] mercy in front hp=%.0f\n",mm->object.body_vitality*MC_HP);
            if(hm_safe(&q,hm->mercy)){real_vector3d back={-f.i,-f.j,0};hm_mercy_place(mm,q,&back);}
        }
        if(t==9||t==15)hm_screenshot_request();
        if(t==60){fprintf(stderr,"[HM_TEST] MELEE RESULT melees=%ld mercy_alive=%d mercy_hp=%.0f\n",hm->melees,hm_alive(mm),mm?mm->object.body_vitality*MC_HP:0.f);fflush(stderr);hm->test_stage=13;hm->test_tick=hm->ticks;}
    }
    /* Vehicle: a Warthog spawned 3 m ahead; you take the driver's seat, Mercy should take another
       seat; screenshots of Hanzo (and Mercy) seated in Halo's third-person vehicle camera; out again. */
    if(hm->test_stage==13){
        int t=hm->ticks-hm->test_tick;
        if(t==1){
            long def=tag_loaded('vehi',"vehicles\\warthog\\warthog");
            hm->test_vehicle=NONE;
            if(def!=NONE){struct object_placement_data p;real_vector3d f;player_control_get_facing_direction(0,&f);f.k=0;f=hm_normal(f);
                object_placement_data_new(&p,def,NONE);p.position=hm_add(u->object.position,f,4.f*OW_M);p.position.z+=.2f;p.forward=f;
                if(hm_safe(&p.position,hm->player))hm->test_vehicle=object_new(&p);}
            fprintf(stderr,"[HM_TEST] vehicle def=%ld obj=%ld\n",def,hm->test_vehicle);fflush(stderr);
            if(hm->test_vehicle==NONE){hm->test_stage=14;}
        }
        if(t==15&&hm->test_vehicle!=NONE){short sd=0,k;int ok;
            short n=unit_definition_get(unit_get(hm->test_vehicle)->definition_index)->unit.seats.count;
            for(k=0;k<n;k++){fprintf(stderr,"[HM_TEST] seat %d/%d driver=%d gunner=%d\n",k,n,unit_seat_is_driver(hm->test_vehicle,k),unit_seat_is_gunner(hm->test_vehicle,k));}
            for(k=0;k<n;k++)if(unit_seat_is_driver(hm->test_vehicle,k)){sd=k;break;}
            ok=unit_enter_seat(hm->player,hm->test_vehicle,sd);fprintf(stderr,"[HM_TEST] enter driver seat %d ok=%d\n",sd,ok);fflush(stderr);}
        if(t==120||t==165||t==196)hm_screenshot_request();
        /* swing Halo's vehicle camera round so the shots see the seats: from the left side (the
           driver's side), then from the front */
        if(t>=130&&t<200&&hm->test_vehicle!=NONE){struct object_datum *v=object_try_and_get(hm->test_vehicle);
            if(v){real_vector3d fw=v->object.forward,up=v->object.up,f;
                if(t<170){f.i=-(up.j*fw.k-up.k*fw.j);f.j=-(up.k*fw.i-up.i*fw.k);f.k=-(up.i*fw.j-up.j*fw.i);}   /* look right: camera sits on the left */
                else{f.i=-fw.i;f.j=-fw.j;f.k=-fw.k;}                                                      /* look back: camera sits in front */
                f.k-=.25f;f=hm_normal(f);player_control_set_facing(0,&f);}}
        if(t==125){struct unit_datum *m=hm_unit(hm->mercy);real_matrix4x3 *a=object_get_node_matrices(hm->player),*b=object_get_node_matrices(hm->mercy);
            if(a&&b)fprintf(stderr,"[HM_TEST] seated pelvis hanzo %.2f %.2f %.2f mercy %.2f %.2f %.2f perspective=%d\n",a[0].position.x,a[0].position.y,a[0].position.z,b[0].position.x,b[0].position.y,b[0].position.z,(int)director_get_perspective(0));
            {struct object_datum *vo=object_try_and_get(hm->test_vehicle);if(vo)fprintf(stderr,"[HM_TEST] vehicle body=%.3f shield=%.3f\n",vo->object.body_vitality,vo->object.shield_vitality);}
            fprintf(stderr,"[HM_TEST] VEHICLE RESULT in=%d mercy_in=%d\n",u->object.parent_object_index==hm->test_vehicle,m&&m->object.parent_object_index==hm->test_vehicle);fflush(stderr);}
        if(t==200)unit_scripting_exit_vehicle(hm->player);
        if(t==290){if(hm->test_vehicle!=NONE&&object_try_and_get(hm->test_vehicle))object_delete(hm->test_vehicle);hm->test_vehicle=NONE;hm->test_stage=14;
            fprintf(stderr,"[HM_TEST] vehicle done parent=%ld\n",u->object.parent_object_index);fflush(stderr);}
    }
    /* Follow test: the player jumps 6 m ahead three times and looks back; Mercy has to walk after
       him on her own feet (biped physics). Logs her gap to the ground and her speed; screenshots
       right after each move catch her walking. */
    if(hm->test_stage==11){
        int t=hm->ticks-hm->test_tick,k;struct unit_datum *m=hm_unit(hm->mercy);real_point3d c;real_vector3d f;
        static real_vector3d dir;static real_point3d prev;
        if(t==1){dir.i=dir.j=dir.k=0;
            for(k=0;k<16;k++){float a=k*.3927f;real_vector3d d;real_point3d p=u->object.position,q;p.z+=.3f;d.i=cosf(a)*2.2f;d.j=sinf(a)*2.2f;d.k=0;
                q=hm_add(u->object.position,d,1);
                if(hm_clear(p,hm_add(p,d,1),hm->player)&&hm_safe(&q,hm->player)){dir=hm_normal(d);break;}}
            fprintf(stderr,"[HM_TEST] follow dir=%.2f %.2f\n",dir.i,dir.j);
        }
        if(m&&hm_length(dir)>.5f&&t<=330){
            if(t%110==10){real_point3d q=hm_add(u->object.position,dir,6.f*OW_M);
                if(hm_safe(&q,hm->player)){object_set_position(hm->player,&q,&dir,NULL);fprintf(stderr,"[HM_TEST] follow: player moved 6 m\n");}
            }
            if(t%110==25||t%110==60)hm_screenshot_request();
            unit_get_camera_position(hm->player,&c);{real_point3d mc=m->object.position;mc.z+=.3f;f=hm_normal(hm_sub(mc,c));player_control_set_facing(0,&f);}
            if(t%10==0){
                struct collision_result g;real_point3d top=m->object.position;real_vector3d down;float gap=-1,spd;
                top.z+=.3f;down.i=down.j=0;down.k=-2.f;
                if(collision_test_vector(HM_STRUCTURE_FLAGS,&top,&down,hm->mercy,&g))gap=(m->object.position.z-g.point.z)/OW_M;
                spd=t>10?hm_length(hm_sub(m->object.position,prev))/OW_M*3.f:0;prev=m->object.position;
                fprintf(stderr,"[HM_TEST] follow t=%d mercy_to_player=%.1fm ground_gap=%.2fm speed=%.1fm/s throttle=%.2f\n",t,
                    hm_length(hm_sub(m->object.position,u->object.position))/OW_M,gap,spd,m->unit.throttle.i);
            }
        }
        if(t>=340){hm->test_tick=hm->ticks;fprintf(stderr,"[HM_TEST] FOLLOW RESULT mercy_to_player=%.1fm\n",m?hm_length(hm_sub(m->object.position,u->object.position))/OW_M:-1.f);fflush(stderr);hm->test_stage=12;}
    }
}
/* Skeleton dump for retargeting Overwatch meshes onto Halo's own animated skeletons:
   every node of a unit's model (name, parent, bind pose as the inverse of its default world
   matrix) plus its current animated world matrix. Read by tools/retarget_halo.py from halo.log. */
/* struct model / model_node are only forward-declared in this translation unit (prefix header),
   so mirror their tag layout (source/models/model_definitions.h) */
struct hm_model_node { char name[32]; short next_sibling,first_child,parent; short pad; real_point3d t; real_quaternion r; real dist; long unused[8]; real_matrix4x3 inv; };
struct hm_model_head { unsigned long flags,checksum; real cutoff[5]; short counts[5]; short pad; long u1[2]; real_vector2d map_scale; long u2[29]; struct tag_block markers,nodes; };
static void hm_dump_skeleton(long index,const char *label){
    struct object_datum *o=object_try_and_get(index);struct object_definition *d;struct hm_model_head *mdl;real_matrix4x3 *nm;short i;
    if(!o)return;d=object_definition_get(o->definition_index);if(!d||d->object.model.index==NONE)return;
    mdl=(struct hm_model_head *)tag_get('mode',d->object.model.index);nm=object_get_node_matrices(index);
    fprintf(stderr,"[HM_SKEL] %s def=%ld nodes=%d pos=%.4f %.4f %.4f\n",label,o->definition_index,(int)mdl->nodes.count,o->object.position.x,o->object.position.y,o->object.position.z);
    for(i=0;i<mdl->nodes.count;i++){
        struct hm_model_node *n=TAG_BLOCK_GET_ELEMENT(&mdl->nodes,i,struct hm_model_node);real_matrix4x3 *b=&n->inv,*c=nm?&nm[i]:NULL;
        fprintf(stderr,"[HM_SKEL] %s %d %s parent=%d inv=%.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f",label,i,n->name,n->parent,
            b->scale,b->forward.i,b->forward.j,b->forward.k,b->left.i,b->left.j,b->left.k,b->up.i,b->up.j,b->up.k,b->position.x,b->position.y,b->position.z);
        if(c)fprintf(stderr," cur=%.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f",c->scale,c->forward.i,c->forward.j,c->forward.k,c->left.i,c->left.j,c->left.k,c->up.i,c->up.j,c->up.k,c->position.x,c->position.y,c->position.z);
        fprintf(stderr,"\n");
    }
    fflush(stderr);
}
static void hm_dump_skeletons(void){
    struct object_iterator it;struct unit_datum *t;int marines=0;
    hm_dump_skeleton(hm->player,"player");
    object_iterator_new(&it,_object_mask_unit,0);
    while((t=object_iterator_next(&it))!=NULL&&marines<1){
        long idx=it.index;
        if(idx==hm->player||idx==hm->mercy||t->object.owner_team_index!=_game_team_human)continue;
        if(object_try_and_get(idx)&&object_try_and_get(hm->player)&&object_try_and_get(idx)->definition_index==object_try_and_get(hm->player)->definition_index)continue;
        hm_dump_skeleton(idx,"marine");marines++;
    }
}
/* Every other death (marines, Covenant, Mercy, you): watched each tick; the killer is whoever Halo
   recorded as the victim's latest attacker. Deaths already reported by hm_hurt are skipped. */
#define HM_TRACK 128
static struct { long index; int alive, ally; const char *name; } hm_trk[HM_TRACK];static int hm_trk_n;
static void hm_track_deaths(void){
    struct object_iterator it;struct unit_datum *t;int i,k;
    for(i=0;i<hm_trk_n;i++)hm_trk[i].alive|=2;   /* 2 = not seen this tick */
    object_iterator_new(&it,_object_mask_biped,0);
    while((t=object_iterator_next(&it))!=NULL){
        int alive=hm_alive(t),slot=-1;
        for(i=0;i<hm_trk_n;i++)if(hm_trk[i].index==it.index){slot=i;break;}
        if(slot<0){
            if(!alive)continue;
            if(hm_trk_n>=HM_TRACK){for(i=k=0;i<hm_trk_n;i++)if(hm_trk[i].alive&1)hm_trk[k++]=hm_trk[i];hm_trk_n=k;if(hm_trk_n>=HM_TRACK)continue;}
            slot=hm_trk_n++;hm_trk[slot].index=it.index;hm_trk[slot].alive=1;
        }
        if(alive){hm_trk[slot].alive=1;hm_trk[slot].name=hm_unit_name(it.index);hm_trk[slot].ally=!hm_is_enemy(it.index);continue;}
        if(hm_trk[slot].alive&1){   /* just died */
            long killer=NONE;unsigned long best=0;const char *icon=NULL;int you=0;
            hm_trk[slot].alive=0;
            for(k=0;k<8;k++)if(hm_reported[k]==it.index)break;
            if(k<8)continue;
            if(it.index==hm->player&&hm->ticks-hm_down_feed_tick<600)continue;   /* already shown going down */
            for(k=0;k<MAXIMUM_ATTACKERS_PER_UNIT;k++)
                if(t->unit.attackers[k].object_index!=NONE&&t->unit.attackers[k].game_time_stamp>=best&&t->unit.attackers[k].game_time_stamp>0){best=t->unit.attackers[k].game_time_stamp;killer=t->unit.attackers[k].object_index;}
            if(killer!=NONE&&killer==hm->player){you=1;icon=hm->ticks-hm->melee_tick<20?"melee":"bow";}
            hm_feed_add(killer==NONE?NULL:hm_unit_name(killer),killer==NONE?1:!hm_is_enemy(killer),hm_trk[slot].name?hm_trk[slot].name:"ENEMY",hm_trk[slot].ally,icon,0,0,you);
            if(it.index==hm->player||it.index==hm->mercy)hm_feed_deaths++;
        }else hm_trk[slot].alive&=1;
    }
    for(i=0;i<hm_trk_n;i++)if(hm_trk[i].alive&2)hm_trk[i].alive=0;   /* gone without dying (deleted) */
}
void hm_tick(void){
    struct unit_datum *u;long index;int held;
    if(!hm_enabled())return;
    if(cinematic_in_progress()){hm->draw=0;hm->held=0;hm->mode=0;hm_sound_loop(0,NULL,0);if(getenv("HALO_HM_TEST") && game_time_get()%90==0)main_skip_cinematic();return;}
    index=player_control_get_unit_index(0);u=hm_unit(index);
    if(hm->ready)hm_track_deaths();
    if(!hm_alive(u)){hm->draw=0;hm->held=0;hm->mode=0;hm_sound_loop(0,NULL,0);return;}
    if(!hm->ready){static const char *pre[]={"hanzo_vo_kill","hanzo_vo_multi","hanzo_vo_ult","hanzo_vo_jump","hanzo_vo_melee","hanzo_vo_res","hanzo_vo_thanks","hanzo_vo_boosted","hanzo_vo_needheal","hanzo_vo_fall","hanzo_vo_respawn",
        "mercy_vo_kill","mercy_vo_valk","mercy_vo_res","mercy_vo_hurt","mercy_vo_come","mercy_vo_jump","mercy_vo_respawn","hanzo_fire","hanzo_fire_b","hanzo_draw","hanzo_arrow_impact","mercy_blaster","mercy_res","mercy_valk","hm_hit","hm_hit_crit","hm_elim"};unsigned i;
        hm_resolve_damage();hm->ready=1;for(i=0;i<sizeof(pre)/sizeof(*pre);i++)hm_sound_preload(pre[i]);}
    if(hm->player!=index){hm->player=index;hm->draw=0;hm->held=0;hm_sound("hanzo_raise",.6f);hm_say(0,"hanzo_vo_respawn",1,0);}
    hm->ticks++;hm_tick_wall=hm_now();hm->cooldown=hm_max(0,hm->cooldown-HM_DT);
    if(u->object.parent_object_index!=NONE){hm->draw=0;hm->held=0;hm->mode=0;hm_sound_loop(0,NULL,0);hm_mercy_ride(u);hm_test(u);return;}
    {struct biped_datum *b=biped_try_and_get(hm->player);int air=b&&TEST_FLAG(b->biped.flags,_biped_airborne_bit);
     if(air){if(!hm->air_was||u->object.position.z>hm->air_top)hm->air_top=u->object.position.z;}
     else if(hm->air_was){hm->land_drop=(hm->air_top-u->object.position.z)/OW_M;hm->land_tick=hm->ticks;}
     if(air&&!hm->air_was&&hm->in_jump&&!hm->climbing)hm_say(0,"hanzo_vo_jump",.7f,0);   /* jump grunt */
     if(!air)hm->fell_scream=0;
     else if(!hm->fell_scream&&hm->air_top-u->object.position.z>12.f*OW_M&&u->object.translational_velocity.k<-OW_PER_TICK(12.f)){hm->fell_scream=1;hm_say(0,"hanzo_vo_fall",1,1);}
     hm->air_was=air;}
    hm_mercy_tick(u);
    hm->vo_boost_cd=hm_max(0,hm->vo_boost_cd-HM_DT);hm->vo_heal_cd=hm_max(0,hm->vo_heal_cd-HM_DT);hm->vo_hurt_cd=hm_max(0,hm->vo_hurt_cd-HM_DT);
    if(hm->res_line>0&&--hm->res_line==0)hm_say(0,"hanzo_vo_res",1,1);   /* "This time I will not fail!" */
    {   /* hit from somewhere: point an Overwatch damage arc at the attacker Halo recorded */
        float hpn=hm_hp_frac(u);
        if(hm_hp_was>=0&&hpn<hm_hp_was-.003f){
            long from=NONE;unsigned long best=0;int k,slot=0;
            for(k=0;k<MAXIMUM_ATTACKERS_PER_UNIT;k++)if(u->unit.attackers[k].object_index!=NONE&&u->unit.attackers[k].game_time_stamp>=best&&u->unit.attackers[k].game_time_stamp>0){best=u->unit.attackers[k].game_time_stamp;from=u->unit.attackers[k].object_index;}
            for(k=0;k<HM_DMGDIR;k++){if(hm_dmg[k].from==from&&hm->ticks-hm_dmg[k].tick<60){slot=k;break;}if(hm_dmg[k].tick<hm_dmg[slot].tick)slot=k;}
            hm_dmg[slot].tick=hm->ticks;hm_dmg[slot].from=from;
        }
        hm_hp_was=hpn;
        {int k;for(k=0;k<HM_DMGDIR;k++){struct object_datum *o;   /* follow the attacker while the arc shows */
            if(hm->ticks-hm_dmg[k].tick>45||hm_dmg[k].from==NONE||!(o=object_try_and_get(hm_dmg[k].from)))continue;
            {real_vector3d f,d=hm_sub(o->object.position,u->object.position);player_control_get_facing_direction(0,&f);
             hm_dmg[k].angle=-atan2f(f.i*d.j-f.j*d.i,f.i*d.i+f.j*d.j);}}}
    }
    if(!hm->downed){float hp=hm_hp_frac(u);
     if(hp<.5f)hm->hurt_low=1;
     if(hm->hurt_low&&hp>.99f){hm->hurt_low=0;hm_say(0,"hanzo_vo_thanks",.6f,0);}   /* healed back to full: "You honor me" */
     if(hp<.35f&&hm->mode!=1&&hm->vo_heal_cd<=0){hm->vo_heal_cd=15;hm_say(0,"hanzo_vo_needheal",1,0);hm->come_line=40;}
     if(hm->come_line>0&&--hm->come_line==0&&hm->mode!=1&&hm_alive(hm_unit(hm->mercy)))hm_say(1,"mercy_vo_come",1,0);}
    if(hm->ticks==90)hm_dump_skeletons();
    if(hm->downed){hm_downed_tick(u);hm_test(u);return;}
    held=u->unit.primary_trigger>.1f || TEST_FLAG(u->unit.control_flags,_unit_control_weapon_primary_trigger_bit) || hm->test_hold;
    hm_abilities_tick(u);
    if(hm->storm_left){
        /* Storm Arrows: instant full-power shots at 4 per second while the trigger is held */
        hm->draw=0;
        if(held && hm->storm_refire<=0){
            hm_launch(u,HM_ARROW_STORM,1);hm->storm_left--;hm->storm_refire=HZ_STORM_INTERVAL;
            if(!hm->storm_left)hm->cd_storm=HZ_STORM_COOLDOWN;
        }
    }else{
        if(held && hm->cooldown<=0){if(hm->draw<=0)hm_sound("hanzo_draw",.75f);hm->draw=hm_min(1,hm->draw+HM_DT/HZ_CHARGE_TIME);}
        if(!held && hm->held && hm->draw>0){hm_fire(u,hm->draw);hm->cooldown=.2f;hm->draw=0;}
    }
    /* Halo's own melee (its damage, lunge and timing) with Overwatch's 1P strike and sounds */
    {struct biped_datum *bp=biped_try_and_get(hm->player);int mt=bp?bp->biped.player_melee_ticks:0;   /* a player's melee runs on these ticks */
     if(mt>0 && !hm->melee_was){hm->melees++;hm->melee_tick=hm->ticks;hm_sound("hanzo_melee",.9f);hm_say(0,"hanzo_vo_melee",1,1);fprintf(stderr,"[HM] melee\n");}
     hm->melee_was=mt>0;}
    hm->held=held;hm_arrows_tick();hm_test(u);
    if(hm->ticks%150==0){fprintf(stderr,"[HM] state ticks=%ld mercy=%ld mode=%d body=%.3f shots=%ld hits=%ld heads=%ld kills=%ld ult=%.0f cd storm=%.1f sonic=%.1f lunge=%.1f\n",hm->ticks,hm->mercy,hm->mode,u->object.body_vitality,hm->shots,hm->hits,hm->headshots,hm->kills,hm->ult,hm->cd_storm,hm->cd_sonic,hm->cd_lunge);fflush(stderr);}
}

/* Draw original procedural character meshes through Halo's depth-tested triangle
   rasterizer. The mesh positions are in Halo world units (about 3 metres). */
#include "hm_visuals.h"

