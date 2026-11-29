/*
 * title_mod.h -- the Amiga's title music as a ProTracker module (src/title_mod.c).
 *
 * OPTIONS' TITLE MUSIC (menus.c, save/OPTIONS.INI title_music): HERO, the game's own RJP1 tune, or
 * Sensible Soccer's title music, a 4-channel ProTracker module the player puts in the drawer
 * himself -- sound/SENSI11.MOD (European Champions v1.1, the 1992 original's music too) or
 * sound/SENSI12.MOD (International Edition v1.2). Never in git: Sensible Software's music.
 * Amiga only: the PC plays MP3s for its title (loader_intro.c, [audio] title_music).
 */
#ifndef TITLE_MOD_H
#define TITLE_MOD_H

#include <stdint.h>

enum { TITLE_MUSIC_HERO, TITLE_MUSIC_SENSI11, TITLE_MUSIC_SENSI12, TITLE_MUSIC_COUNT };

#ifndef SWOS_SDL_BUILD
/* The file a choice plays, NULL for HERO. */
const char *TitleMod_File(int32_t which);

/* Start the module at `mod` (`size` bytes, in CHIP RAM: Paula plays the samples from where they
 * are). 0 when it is not a 4-channel module this can play. Driven from then on by TitleMod_Tick,
 * at the VBlank (interrupts.c), each channel's volume scaled by _audioState.channelVolume so the
 * game's fades (AudioBeepAllShort) fade it too. */
int32_t TitleMod_Start(uint8_t *mod, uint32_t size);
void    TitleMod_Stop(void);
int32_t TitleMod_Playing(void);
void    TitleMod_Tick(void);
#endif

#endif /* TITLE_MOD_H */
