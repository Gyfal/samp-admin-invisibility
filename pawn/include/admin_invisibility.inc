#if defined _ADMIN_INVISIBILITY_INCLUDED
	#endinput
#endif
#define _ADMIN_INVISIBILITY_INCLUDED

/// @system AdminInvisibility
/// @desc Pawn API for the admin_invisibility component.

/// Enable invisibility on foot or turn it off. Returns true on success.
native bool:Invis_SetEnabled(playerid, bool:enabled);

/// Returns true if the connected player is invisible.
native bool:Invis_IsEnabled(playerid);
