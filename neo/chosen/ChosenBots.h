// Doom 3 Chosen: bots for multiplayer (MIT license, see LICENSE next to this file); see ChosenBots.cpp.
#ifndef __CHOSEN_BOTS_H__
#define __CHOSEN_BOTS_H__

class usercmd_t;

// the server, every game frame after the usercmds are copied: the bots' input
void ChosenBots_Think( usercmd_t *cmds );

#endif
