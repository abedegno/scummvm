MODULE := engines/telltale

MODULE_OBJS = \
	agent_pose.o \
	animation.o \
	blowfish.o \
	build_admission.o \
	cinematic.o \
	dialog_graph.o \
	fonts.o \
	foundation.o \
	game.o \
	game_view.o \
	input_map.o \
	lua_chunk.o \
	lua50/lapi.o \
	lua50/lauxlib.o \
	lua50/lbaselib.o \
	lua50/lcode.o \
	lua50/ldebug.o \
	lua50/ldo.o \
	lua50/lfunc.o \
	lua50/lgc.o \
	lua50/llex.o \
	lua50/lmathlib.o \
	lua50/lmem.o \
	lua50/lobject.o \
	lua50/lopcodes.o \
	lua50/lparser.o \
	lua50/lstate.o \
	lua50/lstring.o \
	lua50/lstrlib.o \
	lua50/ltable.o \
	lua50/ltablib.o \
	lua50/ltm.o \
	lua50/lvm.o \
	lua50/lzio.o \
	legal_card.o \
	legal_fade.o \
	legal_preview.o \
	menu_idle.o \
	menu_timeline.o \
	menu_view.o \
	metaengine.o \
	replay.o \
	resources.o \
	scenes.o \
	skeleton.o \
	scene_inline.o \
	chores.o \
	preferences.o \
	property_sets.o \
	script_animation.o \
	script_audit.o \
	script_containers.o \
	script_dialog.o \
	script_input.o \
	script_menu.o \
	script_navigation.o \
	script_saves.o \
	script_scheduler.o \
	script_vm.o \
	sound.o \
	script_sound.o \
	script_timeline.o \
	script_walking.o \
	script_world.o \
	telltale.o \
	timeline_mixer.o \
	textures.o \
	texture_decode.o \
	ttarch.o \
	ui_mesh.o \
	ui_raster.o \
	ui_text.o \
	vector_track.o \
	walk_boxes.o \
	walk_cycle.o \
	world_raster.o \
	cinematic_sound.o \
	inventory_view.o \
	skeletal_pose.o \
	hud_view.o \
	world_gl.o \
	world_motion.o \
	world_light.o \
	lip_sync.o \
	opening_run.o \
	observation.o \
	world_texture.o \
	acting_style.o \
	world_shadow.o \
	world_glow.o \
	world_mesh.o \
	world_view.o

# This module can be built as a plugin
ifeq ($(ENABLE_TELLTALE), DYNAMIC_PLUGIN)
PLUGIN := 1
endif

include $(srcdir)/rules.mk

DETECT_OBJS += $(MODULE)/detection.o
