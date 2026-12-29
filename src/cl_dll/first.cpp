// A new card's settings (cfg/first.cfg) run once: config.cfg keeps that they have, so what the player chooses in the
// options afterwards stays. cfg/valve.rc calls n3ds_first at every start, after config.cfg.
#include "cbase.h"
#include "icvar.h"

static ConVar n3ds_first_done( "n3ds_first_done", "0", FCVAR_ARCHIVE, "cfg/first.cfg has run on this card" );

CON_COMMAND( n3ds_first, "Runs cfg/first.cfg, the first time only" )
{
	// What the options change (menu.cpp) is kept in config.cfg, which the game's own variables are not
	static const char *const kept[] = { "cl_showfps", "joy_xinput_yawspeed", "joy_xinput_pitchspeed", "joy_xinput_invert", "joy_xinput_aim_assist" };
	for ( int i = 0; i < ARRAYSIZE( kept ); i++ )
		const_cast<ConVar *>( cvar->FindVar( kept[i] ) )->AddFlags( FCVAR_ARCHIVE );
	if ( n3ds_first_done.GetBool() )
		return;
	n3ds_first_done.SetValue( 1 );
	engine->ClientCmd( "exec first.cfg\n" );
}
