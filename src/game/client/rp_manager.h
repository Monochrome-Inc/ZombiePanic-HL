// ============== Copyright (c) 2025 Monochrome Games ============== \\

#ifndef RICH_PRESENCE_MANAGER_H
#define RICH_PRESENCE_MANAGER_H

class CRichPresenceManager
{
public:
	CRichPresenceManager();
	~CRichPresenceManager();

	static CRichPresenceManager *GetInstance();
	void UpdatePresence( double delta );
	void Reset();
	void ClearRichPresence();
	void SetRichPresence( const char *szIcon, const char *szState, const char *szDetails );

private:
	char m_szLevelName[64];
	int m_iCurrentRounds;
	double m_LastTimeCheck = 0.0f;
};

#endif