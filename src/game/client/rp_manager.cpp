// ============== Copyright (c) 2025 Monochrome Games ============== \\

#include "extdll.h"
#include "util.h"
#include "cbase.h"

#include "hud.h"
#include "rp_manager.h"

// Steam API Support
#include "steam/steam_api.h"
// Dialog Support
#define DIALOG_BOT_USE_STATIC
#include <dialog_bot.hpp>

static dialog::Bot *dialog_bot = nullptr;

struct StringTable_s
{
	const char *Key;
	const char *Value;
};

StringTable_s GameModes[] = {
	{ "zp_", "Survival" },
	{ "zpo", "Objective" },
	{ "zph", "Hardcore" }
};

StringTable_s OfficialMaps[] = {
	{ "clubzombo", "Club Zombo" },
	{ "contingency", "Contingency" },
	{ "eastside", "East Side" },
	{ "haunted", "Haunted" },
	{ "industry", "Industry" },
	{ "santeria", "Santeria" },
	{ "thelabs", "The Labs" },
	{ "hotel", "Hotel" },
	{ "keretti", "Keretti" },
	{ "mansion", "Mansion" }
};

const char *GetGameMode( const char *szMap )
{
	// Only read the first 3 characters.
	char buf[4];
	buf[0] = 0;
	V_strcpy_safe( buf, szMap );

	// Loop through our array
	for ( size_t i = 0; i < ARRAYSIZE( GameModes ); i++ )
	{
		StringTable_s table = GameModes[ i ];
		if ( FStrEq( buf, table.Key ) )
			return table.Value;
	}

	// We found nothing, return dev mode.
	return "Dev";
}

const char *GetMapName( const char *szMap )
{
	// Strip away the first 3 characters.
	char buf[32];
	buf[0] = 0;
	V_strcpy_safe( buf, szMap + 3 );
	// If we find _, just increase it by 1 more character.
	if ( buf[0] == '_' )
		V_strcpy_safe( buf, szMap + 4 );

	// Loop through our array
	for ( size_t i = 0; i < ARRAYSIZE( OfficialMaps ); i++ )
	{
		StringTable_s table = OfficialMaps[ i ];
		if ( FStrEq( buf, table.Key ) )
			return table.Value;
	}

	// We found nothing, return the map
	return szMap;
}

CRichPresenceManager *g_RPManagerInstance = nullptr;

CRichPresenceManager::CRichPresenceManager()
{
	dialog_bot = new dialog::Bot( "chat.wuffesan.com", "YOUR_USER_TOKEN" );
	dialog_bot->app( "9328D55CED2A" );
	g_RPManagerInstance = this;
	Reset();
}

CRichPresenceManager::~CRichPresenceManager()
{
	ClearRichPresence();
	if ( dialog_bot ) delete dialog_bot;
	dialog_bot = nullptr;
}

CRichPresenceManager *CRichPresenceManager::GetInstance()
{
	return g_RPManagerInstance;
}

void CRichPresenceManager::Reset()
{
	m_szLevelName[0] = 0;
	m_iCurrentRounds = -1;
	m_LastTimeCheck = 0.0;
}

void CRichPresenceManager::ClearRichPresence()
{
	if ( dialog_bot )
	{
		// Make sure we are authorized so we can clear our activity.
		dialog_bot->AuthUser( dialog_bot->getClientKey( "Zombie Panic!" ) );
		dialog_bot->clearActivity();
	}
}

void CRichPresenceManager::SetRichPresence( const char *szIcon, const char *szState, const char *szDetails )
{
	if ( dialog_bot )
	{
		// Make sure we are authorized, always.
		dialog_bot->AuthUser( dialog_bot->getClientKey( "Zombie Panic!" ) );

		dialog::json activity;
		activity["type"] = "playing";
		activity["name"] = "Zombie Panic!";
		activity["icon"] = szIcon;
		activity["details"] = szDetails;
		activity["state"] = szState;
		activity["clear"] = false;
		dialog_bot->setActivity( activity );
	}
}

void CRichPresenceManager::UpdatePresence( double delta )
{
	// Notify the app client we are alive, but only after 1 second
	if ( m_LastTimeCheck <= 0.0 )
	{
		m_LastTimeCheck = 1.0;
		if ( dialog_bot )
			dialog_bot->NotifyAppClient();
	}
	else
		m_LastTimeCheck -= delta;

	char buf[64];
	buf[0] = 0;
	V_FileBase( gEngfuncs.pfnGetLevelName(), buf, sizeof(buf) );

	// Are we connected or not?
	bool bNotConnected = false;
	if ( FStrEq( buf, "" ) )
		bNotConnected = true;

	// Are we allowed to update?
	bool bShouldUpdate = false;

	// We have a map name, but we aren't connected no more.
	if ( ( m_szLevelName && m_szLevelName[0] ) && bNotConnected )
		bShouldUpdate = true;
	// Check if the map isn't the same
	else if ( !FStrEq( buf, m_szLevelName ) )
		bShouldUpdate = true;
	// Check our current rounds.
	else if ( gHUD.m_MapRounds != m_iCurrentRounds )
		bShouldUpdate = true;

	// Only update if we require one.
	if ( !bShouldUpdate ) return;

	// Save our data
	m_iCurrentRounds = gHUD.m_MapRounds;
	V_strcpy_safe( m_szLevelName, buf );

	const char *szGameMode = GetGameMode( m_szLevelName );
	const char *szMap = GetMapName( m_szLevelName );
	char szBuffState[32];
	Q_snprintf( szBuffState, sizeof( szBuffState ), "Round %i", gHUD.m_MapRounds );

	char szBuffDetails[32];
	Q_snprintf( szBuffDetails, sizeof( szBuffDetails ), "%s: %s", szGameMode, szMap );

	// Steam Rich Presence
	if ( GetSteamAPI() )
	{
		// Set our round state
		GetSteamAPI()->SteamFriends()->SetRichPresence( "zp:rounds", szBuffState );

		//V_strcpy_safe( szBuffDetails, "%game:map_name%" );
		//V_strcpy_safe( szBuffDetails, "%game:raw_map_name%" );
		GetSteamAPI()->SteamFriends()->SetRichPresence( "zp:info", szBuffDetails );

		// Apply our presence
		GetSteamAPI()->SteamFriends()->SetRichPresence( "steam_display", bNotConnected ? "#HL_RP_MainMenu" : "#HL_RP_TeamplayUnknown" );

		// Update it
		gEngfuncs.pfnClientCmd( "richpresence_update\n" );
	}

	// Discord Rich Presence
	// NOTE: Should we add it?

	// Dialog Rich Presence
	SetRichPresence( bNotConnected ? "game_icon" : m_szLevelName, bNotConnected ? "Main Menu" : szBuffState, bNotConnected ? "" : szBuffDetails );
}