"""Install this project's original source overlays and narrowly anchored engine hooks."""
from pathlib import Path
import shutil

project = Path(__file__).resolve().parents[1]
engine = project / 'engine'
for src in (project / 'mod').glob('*.h'):
    shutil.copyfile(src, engine / 'port/linux/game' / src.name)
for src in (project / 'mod').glob('*.c'):
    shutil.copyfile(src, engine / 'port/linux/game' / src.name)
for src in list((project / 'mod/platform').glob('*.c')) + list((project / 'mod/platform').glob('*.h')):
    shutil.copyfile(src, engine / 'port/linux/src' / src.name)

def hook(file, anchor, replacement):
    path = engine / file
    text = path.read_text()
    if replacement in text:
        return
    if text.count(anchor) != 1:
        raise RuntimeError(f'Expected one hook anchor in {file}: {anchor!r}')
    path.write_text(text.replace(anchor, replacement))

for file in ['source/game/game.c', 'source/units/units.c', 'source/game/player_control.c',
             'source/render/render.c', 'source/interface/first_person_weapons.c',
             'source/render/render_objects.c', 'source/interface/hud.c', 'source/objects/damage.c']:
    anchor = '#include "cseries/cseries.h"' if file in ['source/game/game.c', 'source/interface/first_person_weapons.c', 'source/interface/hud.c'] else '#include "cseries.h"'
    hook(file, anchor, anchor + '\n#include "hanzo_mercy.h"')
# Resurrect: a lethal hit on the player leaves them down for Mercy to revive (falls through to a real death)
hook('source/objects/damage.c', '\t\tobject->object.body_vitality -= actual_damage;\n\t}',
     '\t\tobject->object.body_vitality -= actual_damage;\n\t\tif (object->object.body_vitality <= 0.f && hm_prevent_death(object_index)) object->object.body_vitality = .001f;\n\t}')
hook('source/objects/damage.c', '\t\t\t\tif (force_kill &&\n\t\t\t\t\t(friendly_damage',
     '\t\t\t\tif (force_kill && hm_prevent_death(current_object_index)) force_kill = FALSE;\n\t\t\t\tif (force_kill &&\n\t\t\t\t\t(friendly_damage')
hook('source/game/game.c', '\tgame_time_initialize();', '\tgame_time_initialize();\n\thm_initialize();')
hook('source/game/game.c', '\tobjects_initialize_for_new_map();', '\tobjects_initialize_for_new_map();\n\thm_new_map();')
hook('source/game/game.c', '\tplayers_update_after_game();', '\tplayers_update_after_game();\n\thm_tick();')
hook('source/units/units.c', '\t\t\tweapon_owner_update(unit_get_current_weapon_index(unit_index), flags, primary_trigger);',
     '\t\t\tif (hm_player(unit_index) && unit->object.parent_object_index == NONE) { flags = 0; primary_trigger = 0; }\n\t\t\tweapon_owner_update(unit_get_current_weapon_index(unit_index), flags, primary_trigger);')
hook('source/interface/first_person_weapons.c', '\t\t\tfirst_person_weapon_set_visibility(render.local_player_index, visible);',
     '\t\t\tif (hm_player(first_person_weapon->unit_index)) visible = FALSE;\n\t\t\tfirst_person_weapon_set_visibility(render.local_player_index, visible);')
hook('source/render/render.c', '\tbink_playback_render();\n\trender_camera_debug_frustum', '\thm_render();\n\tbink_playback_render();\n\trender_camera_debug_frustum')
hook('source/render/render_objects.c', 'if (!TEST_FLAG(object->object.flags, _object_invisible_bit))',
     'if (!TEST_FLAG(object->object.flags, _object_invisible_bit) && !hm_replace_model(object_index))')
hook('source/game/player_control.c',
     '\t\t\t\tif (player->unit_index != NONE)\n\t\t\t\t{\n\t\t\t\t\tstruct biped_datum *biped = biped_try_and_get(player->unit_index);',
     '\t\t\t\thm_input(gamepad_index, player->unit_index, effective_buttons);\n\t\t\t\tif (player->unit_index != NONE)\n\t\t\t\t{\n\t\t\t\t\tstruct biped_datum *biped = biped_try_and_get(player->unit_index);')
hook('source/interface/hud.c', '\t\t\t\thud_render_weapon_interface(player);',
     '\t\t\t\tif (!hm_hide_hud()) hud_render_weapon_interface(player);')
# Halo's unit HUD (shields, motion sensor, vehicle panel) is hidden in vehicles too (hm_hide_unit_hud);
# an engine tree hooked by an older version of this script is converted in place
_hud = engine / 'source/interface/hud.c'
_old_unit_hook = '\t\t\t\tif (!hm_hide_hud()) hud_render_unit_interface(player);'
if _old_unit_hook in _hud.read_text():
    _hud.write_text(_hud.read_text().replace(_old_unit_hook, '\t\t\t\tif (!hm_hide_unit_hud()) hud_render_unit_interface(player);'))
hook('source/interface/hud.c', '\t\t\t\thud_render_unit_interface(player);',
     '\t\t\t\tif (!hm_hide_unit_hud()) hud_render_unit_interface(player);')
# hidden test: extra frames right after a shot (hm_screenshot_take, mod/platform/hm_skin_gl.c)
hook('port/linux/src/d3d8_gl.c', 'void WINAPI D3DDevice_Present(', 'int hm_screenshot_take(void);\nvoid WINAPI D3DDevice_Present(')
hook('port/linux/src/d3d8_gl.c', 'if (screenshot_every > 0 && device.frame % (unsigned long)screenshot_every == 0)',
     'if ((screenshot_every > 0 && device.frame % (unsigned long)screenshot_every == 0) || hm_screenshot_take())')
print('Hanzo / Mercy source hooks installed')
