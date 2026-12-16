#ifndef HANZO_MERCY_H
#define HANZO_MERCY_H
void hm_initialize(void);
void hm_new_map(void);
void hm_tick(void);
void hm_render(void);
int hm_player(long object_index);
int hm_replace_model(long object_index);
int hm_enabled(void);
int hm_hide_hud(void);
int hm_hide_unit_hud(void);
void hm_sound(const char *name,float gain);
void hm_input(short gamepad,long unit,unsigned char *buttons);
void hm_sound_loop(int slot,const char *name,float gain);
int hm_prevent_death(long object_index);
int hm_voice(int who,const char *name,float gain,int interrupt);
void hm_sound_preload(const char *name);
#endif
