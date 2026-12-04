/*
Doom 3 Chosen: bots for multiplayer (MIT license, see LICENSE next to this file).

The engine (framework/async/AsyncServer.cpp, "addbot") gives a bot a client slot like the host's own
player, with "ui_bot" "1" in its user info. Every game frame on the server, before the players think,
ChosenBots_Think fills in each bot's usercmd the way a player's keys and mouse would: it turns towards
the nearest enemy it can see, fires when it faces it, strafes and keeps its distance; without an enemy
it runs on and turns away from walls. A dead bot presses fire to come back.

This file is compiled into both game libraries (game/ for Doom 3, d3xp/ for Resurrection of Evil);
Each library builds it with its own game headers (the include path of that library).
*/

#include "sys/platform.h"
#include "framework/UsercmdGen.h"
#include "gamesys/SysCvar.h"
#include "Player.h"
#include "Game_local.h"

#include "ChosenBots.h"

static idCVar bot_skill( "bot_skill", "1", CVAR_GAME | CVAR_INTEGER | CVAR_ARCHIVE, "how well the bots aim and react (0 easy - 3 nightmare)", 0, 3 );

static bool IsBot( int i ) {
	return gameLocal.userInfo[i].GetBool( "ui_bot" );
}

static bool Visible( idPlayer *self, idPlayer *other ) {
	trace_t tr;
	gameLocal.clip.TracePoint( tr, self->GetEyePosition(), other->GetEyePosition(), MASK_SHOT_RENDERMODEL, self );
	return tr.fraction >= 1.0f || ( tr.c.entityNum == other->entityNumber );
}

static idPlayer *FindEnemy( idPlayer *self ) {
	idPlayer *best = NULL;
	float bestDist = 4096.0f;
	for ( int i = 0; i < gameLocal.numClients; i++ ) {
		idEntity *ent = gameLocal.entities[i];
		if ( !ent || ent == self || !ent->IsType( idPlayer::Type ) ) {
			continue;
		}
		idPlayer *p = static_cast<idPlayer *>( ent );
		if ( p->spectating || p->health <= 0 ) {
			continue;
		}
		if ( gameLocal.gameType == GAME_TDM && p->team == self->team ) {
			continue;
		}
		float d = ( p->GetPhysics()->GetOrigin() - self->GetPhysics()->GetOrigin() ).LengthFast();
		if ( d < bestDist && Visible( self, p ) ) {
			best = p;
			bestDist = d;
		}
	}
	return best;
}

// can the bot run `dist` units towards yaw? (its bounds, no walls or ledges in the way)
static bool PathClear( idPlayer *self, float yaw, float dist ) {
	trace_t tr;
	idVec3 start = self->GetPhysics()->GetOrigin() + idVec3( 0, 0, 24 );
	idVec3 dir = idAngles( 0, yaw, 0 ).ToForward();
	idBounds bounds( idVec3( -16, -16, 0 ), idVec3( 16, 16, 40 ) );
	gameLocal.clip.TraceBounds( tr, start, start + dir * dist, bounds, MASK_PLAYERSOLID, self );
	if ( tr.fraction < 1.0f ) {
		return false;
	}
	// ground under the step
	idVec3 ahead = start + dir * dist;
	gameLocal.clip.TracePoint( tr, ahead, ahead - idVec3( 0, 0, 160 ), MASK_PLAYERSOLID, self );
	return tr.fraction < 1.0f;
}

static short AngleShort( float a ) {
	return (short)ANGLE2SHORT( a );
}

// how a bot turns: towards `want`, at most `maxTurn` degrees this frame
static void Aim( idPlayer *self, usercmd_t &cmd, const idAngles &want, float maxTurn ) {
	idAngles cur = self->viewAngles;
	idAngles d = ( want - cur ).Normalize180();
	d.yaw = idMath::ClampFloat( -maxTurn, maxTurn, d.yaw );
	d.pitch = idMath::ClampFloat( -maxTurn, maxTurn, d.pitch );
	idAngles next = cur + d;
	next.pitch = idMath::ClampFloat( -80.0f, 80.0f, next.pitch );
	// usercmd angles are absolute, relative to the player's delta view angles
	idAngles delta = self->GetDeltaViewAngles();
	cmd.angles[PITCH] = AngleShort( next.pitch - delta.pitch );
	cmd.angles[YAW] = AngleShort( next.yaw - delta.yaw );
	cmd.angles[ROLL] = 0;
}

void ChosenBots_Think( usercmd_t *cmds ) {
	if ( !gameLocal.isMultiplayer || !gameLocal.isServer ) {
		return;
	}
	int const skill = bot_skill.GetInteger();
	float const maxTurn = 6.0f + skill * 4.0f;     // degrees per frame (60 frames a second)
	float const aimError = ( 3 - skill ) * 2.5f;    // degrees a bot may be off when it fires

	for ( int i = 0; i < gameLocal.numClients; i++ ) {
		if ( !IsBot( i ) ) {
			continue;
		}
		idEntity *ent = gameLocal.entities[i];
		if ( !ent || !ent->IsType( idPlayer::Type ) ) {
			continue;
		}
		idPlayer *self = static_cast<idPlayer *>( ent );
		usercmd_t &cmd = cmds[i];
		int const frame = cmd.gameFrame, time = cmd.gameTime;
		memset( &cmd, 0, sizeof( cmd ) );
		cmd.gameFrame = frame;
		cmd.gameTime = time;
		cmd.buttons = BUTTON_RUN;
		Aim( self, cmd, self->viewAngles, 0.0f );

		if ( self->spectating || self->health <= 0 ) {
			// back in: press fire now and then
			if ( ( gameLocal.time / 500 + i ) & 1 ) {
				cmd.buttons |= BUTTON_ATTACK;
			}
			continue;
		}

		idPlayer *enemy = FindEnemy( self );
		if ( enemy ) {
			idVec3 to = enemy->GetEyePosition() - self->GetEyePosition();
			float dist = to.LengthFast();
			idAngles want = to.ToAngles();
			// weaker bots aim beside the target, a little differently every second
			int const wobble = ( ( gameLocal.time / 1000 + i * 7 ) % 5 ) - 2;
			want.yaw += wobble * aimError * 0.5f;
			Aim( self, cmd, want, maxTurn );
			if ( idMath::Fabs( ( want - self->viewAngles ).Normalize180().yaw ) < 6.0f + aimError ) {
				cmd.buttons |= BUTTON_ATTACK;
			}
			cmd.forwardmove = dist > 600.0f ? 127 : dist < 200.0f ? -100 : 0;
			cmd.rightmove = ( ( gameLocal.time / ( 700 + 100 * skill ) + i ) & 1 ) ? 110 : -110;
			continue;
		}

		// nothing to fight: run on, turn where a wall or a drop is ahead
		float yaw = self->viewAngles.yaw;
		if ( !PathClear( self, yaw, 96.0f ) ) {
			static const float tries[] = { 45, -45, 90, -90, 135, -135, 180 };
			float const sign = ( ( gameLocal.time / 3000 + i ) & 1 ) ? 1.0f : -1.0f;
			for ( int t = 0; t < (int)( sizeof( tries ) / sizeof( tries[0] ) ); t++ ) {
				if ( PathClear( self, yaw + sign * tries[t], 96.0f ) ) {
					yaw += sign * tries[t];
					break;
				}
			}
		}
		Aim( self, cmd, idAngles( 0, yaw, 0 ), maxTurn );
		cmd.forwardmove = 127;
	}
}
