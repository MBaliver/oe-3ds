// The frames of the last half second, in the corner of the upper screen beside the captions: the game's own counter
// (vgui_fpspanel.cpp) is a panel, which is not painted. In its colours.
#include "client.h"
#include "cbase.h"
#include "icvar.h"
#include "ui.h"

void FPS_Draw()
{
	static double s_since;
	static int s_frames, s_fps;
	static const ConVar *s_pShow;
	double now = Plat_FloatTime();
	if ( ++s_frames, now - s_since >= 0.5 )
	{
		s_fps = (int)( s_frames / ( now - s_since ) + 0.5 );
		s_since = now;
		s_frames = 0;
	}
	if ( !s_pShow )
		s_pShow = cvar->FindVar( "cl_showfps" );
	if ( !s_pShow || !s_pShow->GetInt() )
		return;
	char text[16];
	Q_snprintf( text, sizeof( text ), "%d", s_fps );
	UiColor color = s_fps >= 60 ? UI_RGB( 102, 239, 157 ) : s_fps >= 30 ? UI_RGB( 255, 207, 86 ) : UI_RGB( 255, 100, 98 );
	Ui_Shaded( UI_BOLD, UI_UPPER_WIDE - 28, UI_TALL - 18, 24, color, text, UI_RIGHT );
}
