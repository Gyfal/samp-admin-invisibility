/// @system AdminInvisibility
/// @desc RCON command for the admin_invisibility component.
/// @state filterscript

#define FILTERSCRIPT
#include <open.mp>
#include <admin_invisibility>

#if defined RUN_TESTS
	#include <YSI_Core\y_testing>
#endif

public OnFilterScriptInit()
{
	print("invisibility filterscript loaded");
	return 1;
}

public OnPlayerCommandText(playerid, cmdtext[])
{
	if (cmdtext[0] != '/' || strcmp(cmdtext, "/invisibility", true) != 0)
	{
		return 0;
	}

	if (!IsPlayerAdmin(playerid))
	{
		SendClientMessage(playerid, 0xFF5555FF, "Only an RCON administrator can use /invisibility.");
		return 1;
	}

	new bool:enabled = !Invis_IsEnabled(playerid);
	if (!Invis_SetEnabled(playerid, enabled))
	{
		SendClientMessage(playerid, 0xFF5555FF, "You must be on foot to enable invisibility.");
		return 1;
	}

	if (enabled)
	{
		SendClientMessage(playerid, 0x55FF55FF, "Invisibility enabled.");
	}
	else
	{
		SendClientMessage(playerid, 0x55FF55FF, "Invisibility disabled.");
	}
	return 1;
}

#if defined RUN_TESTS

@test(.group = "admin_invisibility") Invis_TestInvalidPlayers()
{
	ASSERT(!Invis_SetEnabled(INVALID_PLAYER_ID, true));
	ASSERT(!Invis_SetEnabled(-1, false));
	ASSERT(!Invis_IsEnabled(INVALID_PLAYER_ID));
	ASSERT(!Invis_IsEnabled(-1));
}

@test(.group = "admin_invisibility") Invis_TestUnusedSlot()
{
	for (new playerid = 0; playerid < MAX_PLAYERS; ++playerid)
	{
		if (!IsPlayerConnected(playerid))
		{
			ASSERT(!Invis_SetEnabled(playerid, true));
			ASSERT(!Invis_SetEnabled(playerid, false));
			ASSERT(!Invis_IsEnabled(playerid));
			break;
		}
	}
}

#endif
