
#include "VGUI_Font.h"
#include <VGUI_TextImage.h>

#include "hud.h"
#include "cl_util.h"
#include "camera.h"
#include "kbutton.h"
#include "cvardef.h"
#include "usercmd.h"
#include "const.h"
#include "camera.h"
#include "in_defs.h"
#include "parsemsg.h"

#include "vgui_int.h"
#include "vgui_TeamFortressViewport.h"
#include "vgui_ServerBrowser.h"

// Game Menu Dimensions
#define GAMEMENU_TITLE_X				XRES(40)
#define GAMEMENU_TITLE_Y				YRES(32)
#define GAMEMENU_TOPLEFT_BUTTON_X		XRES(40)
#define GAMEMENU_TOPLEFT_BUTTON_Y		YRES(80)
#define GAMEMENU_BUTTON_SIZE_X			XRES(128)
#define GAMEMENU_BUTTON_SIZE_Y			YRES(31)
#define GAMEMENU_BUTTON_SPACER_Y		YRES(8)
#define GAMEMENU_WINDOW_X				XRES(176)
#define GAMEMENU_WINDOW_Y				YRES(80)
#define GAME2MENU_TOPLEFT_BUTTON_X		XRES(480)
#define GAMEMENU_WINDOW_SIZE_X			XRES(292)
#define GAMEMENU_WINDOW_SIZE_Y			YRES(382)
#define GAMEMENU_WINDOW_TEXT_X			XRES(150)
#define GAMEMENU_WINDOW_TEXT_Y			YRES(80)
#define GAMEMENU_WINDOW_NAME_X			XRES(150)
#define GAMEMENU_WINDOW_NAME_Y			YRES(8)

static const float kRTVVotePanelCloseDelay = 2.0f;

CVoteGameplayPanel::CVoteGameplayPanel(int iTrans, int iRemoveMe, int x,int y,int wide,int tall) : CMenuPanel(iTrans, iRemoveMe, x,y,wide,tall)
{
	// don't show graphics atm
	bool bShowClassGraphic = false;

	//memset( m_pClassImages, 0, sizeof(m_pClassImages) );

	// Get the scheme used for the Titles
	CSchemeManager *pSchemes = gViewPort->GetSchemeManager();

	// schemes
	SchemeHandle_t hTitleScheme = pSchemes->getSchemeHandle( "Title Font" );
	SchemeHandle_t hPlayWindowText = pSchemes->getSchemeHandle( "Scoreboard Title Text" );
	SchemeHandle_t hClassWindowText = pSchemes->getSchemeHandle( "Briefing Text" );

	// color schemes
	int r, g, b, a;

	// Create the title
	pTitleLabel = new Label( "", GAMEMENU_TITLE_X, GAMEMENU_TITLE_Y );
	pTitleLabel->setParent( this );
	pTitleLabel->setFont( pSchemes->getFont(hTitleScheme) );
	pSchemes->getFgColor( hTitleScheme, r, g, b, a );
	pTitleLabel->setFgColor( r, g, b, a );
	pSchemes->getBgColor( hTitleScheme, r, g, b, a );
	pTitleLabel->setBgColor( r, g, b, a );
	pTitleLabel->setContentAlignment( vgui::Label::a_west );
	pTitleLabel->setText(gHUD.m_TextMessage.BufferedLocaliseTextString("#Title_VoteGameplay"));

	// Create the Scroll panel
	m_pScrollPanel = new CTFScrollPanel( GAMEMENU_WINDOW_X, GAMEMENU_WINDOW_Y, GAMEMENU_WINDOW_SIZE_X, GAMEMENU_WINDOW_SIZE_Y );
	m_pScrollPanel->setParent(this);
	//force the scrollbars on, so after the validate clientClip will be smaller
	m_pScrollPanel->setScrollBarAutoVisible(false, false);
	m_pScrollPanel->setScrollBarVisible(true, true);
	UnpackRGB(r, g, b, HudColor());
	m_pScrollPanelBorder = new LineBorder( Color(r, g, b, 0) );
	m_pScrollPanel->setBorder( m_pScrollPanelBorder );
	m_pScrollPanel->validate();

	int clientWide=m_pScrollPanel->getClient()->getWide();

	//turn scrollpanel back into auto show scrollbar mode and validate
	m_pScrollPanel->setScrollBarAutoVisible(false,true);
	m_pScrollPanel->setScrollBarVisible(false,false);
	m_pScrollPanel->validate();

	// Create the gameplay buttons
	for (int i = 0; i <= MAX_MODES; i++)
	{
		m_pButtonBorders[i] = NULL;
		char sz[256];
		int shift = i+1;
		int iXPos = GAMEMENU_TOPLEFT_BUTTON_X;

		// Half way
		if (i >= ((MAX_MODES) / 2))
		{
			shift -= ((MAX_MODES) / 2) + 1;
			iXPos = GAME2MENU_TOPLEFT_BUTTON_X;
		}

		// Random button
		if (i == MAX_MODES)
		{
			shift = 0;
			iXPos = GAMEMENU_TOPLEFT_BUTTON_X;
		}

		int iYPos = GAMEMENU_TOPLEFT_BUTTON_Y + ( (GAMEMENU_BUTTON_SIZE_Y + GAMEMENU_BUTTON_SPACER_Y) * shift );
		char voteCommand[16];
		sprintf(voteCommand, "vote %d", i+1);
		ActionSignal *pASignal = new CMenuHandler_StringCommandClassSelect(voteCommand, false );

		vgui::Font *font = pSchemes->getFont(hTitleScheme);
		int delta = XRES(15), deltaY = YRES(9);
		if (ScreenWidth <= 1024)
		{
			font = pSchemes->getFont(hClassWindowText);
			delta = XRES(25);
			deltaY = YRES(5);
		}
	
		// gameplay button
		sprintf(sz, "%s", sGameplayModes[i]);
		char* localName = CHudTextMessage::BufferedLocaliseTextString( sz );
		sprintf(sz, "%s", localName );
		m_pButtons[i] = new ColorButton( sz, iXPos, iYPos, GAMEMENU_BUTTON_SIZE_X, GAMEMENU_BUTTON_SIZE_Y, false, true);
		m_pButtonBorders[i] = new LineBorder( Color(r, g, b, a) );
		m_pButtons[i]->setBorder( m_pButtonBorders[i] );
		m_pButtons[i]->setBoundKey( (char)255 );
		m_pButtons[i]->setContentAlignment( vgui::Label::a_west );
		m_pButtons[i]->addActionSignal( pASignal );
		m_pButtons[i]->addInputSignal( new CHandler_MenuButtonOver(this, i) );
		m_pButtons[i]->setFont( font );
		m_pButtons[i]->setParent( this );
		
		// Add vote tally label (right-aligned, vertically centered)
		m_pVoteTallyLabels[i] = new Label( "0", GAMEMENU_BUTTON_SIZE_X - delta, deltaY );
		m_pVoteTallyLabels[i]->setParent( m_pButtons[i] );
		m_pVoteTallyLabels[i]->setFont( font );
		m_pVoteTallyLabels[i]->setContentAlignment( vgui::Label::a_east );
		m_pVoteTallyLabels[i]->setSize( XRES(10), YRES(18) );
		pSchemes->getFgColor( hTitleScheme, r, g, b, a );
		m_pVoteTallyLabels[i]->setFgColor( r, g, b, a );
		m_pVoteTallyLabels[i]->setBgColor( 0, 0, 0, 255 );

		// Create the game Info Window
		m_pGameInfoPanel[i] = new CTransparentPanel( 255, 0, 0, clientWide, GAMEMENU_WINDOW_SIZE_Y );
		m_pGameInfoPanel[i]->setParent( m_pScrollPanel->getClient() );

		// don't show class pic in lower resolutions
		int textOffs = XRES(8);

		if ( bShowClassGraphic )
		{
			textOffs = GAMEMENU_WINDOW_NAME_X;
		}

		// Create the Gameplay Name Label
		sprintf(sz, "#%s", sGameplayModes[i]);
		localName = CHudTextMessage::BufferedLocaliseTextString( sz );
		pNameLabel[i] = new Label( "", textOffs, GAMEMENU_WINDOW_NAME_Y );
		pNameLabel[i]->setFont( pSchemes->getFont(hTitleScheme) ); 
		pNameLabel[i]->setParent( m_pGameInfoPanel[i] );
		pSchemes->getFgColor( hTitleScheme, r, g, b, a );
		pNameLabel[i]->setFgColor( r, g, b, a );
		pSchemes->getBgColor( hTitleScheme, r, g, b, a );
		pNameLabel[i]->setBgColor( r, g, b, a );
		pNameLabel[i]->setContentAlignment( vgui::Label::a_west );
		pNameLabel[i]->setBorder(new LineBorder());
		pNameLabel[i]->setText( "%s", localName);

		// Create the Class Image
		/*
		if ( bShowClassGraphic )
		{
			for ( int team = 0; team < 2; team++ )
			{
				if ( team == 1 )
				{
					sprintf( sz, "%sred", sTFClassSelection[i] );
				}
				else
				{
					sprintf( sz, "%sblue", sTFClassSelection[i] );
				}

				m_pClassImages[team][i] = new CImageLabel( sz, 0, 0, GAMEMENU_WINDOW_TEXT_X, GAMEMENU_WINDOW_TEXT_Y );

				CImageLabel *pLabel = m_pClassImages[team][i];
				pLabel->setParent( m_pGameInfoPanel[i] );
				//pLabel->setBorder(new LineBorder());

				if ( team != 1 )
				{
					pLabel->setVisible( false );
				}
				
				// Reposition it based upon it's size
				int xOut, yOut;
				pNameLabel->getTextSize( xOut, yOut );
				pLabel->setPos( (GAMEMENU_WINDOW_TEXT_X - pLabel->getWide()) / 2, yOut /2 );
			}
		}
		*/

		// Open up the game Briefing File
		sprintf(sz, "modes/%s.txt", sGameplayModes[i]);
		char *cText = (char *)CHudTextMessage::LookupLine("CI_Vote_NoModeDesc", "Gamemode description not available.");
		char *pfile = (char *)gEngfuncs.COM_LoadFile( sz, 5, NULL );
		if (pfile)
		{
			cText = pfile;
		}
		
		// Create the Text info window
		pTextWindow[i] = new TextPanel(cText, textOffs, YRES(40), (GAMEMENU_WINDOW_SIZE_X - textOffs)-5, GAMEMENU_WINDOW_SIZE_Y - GAMEMENU_WINDOW_TEXT_Y);
		pTextWindow[i]->setParent( m_pGameInfoPanel[i] );
		pTextWindow[i]->setFont( pSchemes->getFont(hPlayWindowText) );
		pSchemes->getFgColor( hClassWindowText, r, g, b, a );
		pTextWindow[i]->setFgColor( r, g, b, a );
		pSchemes->getBgColor( hClassWindowText, r, g, b, a );
		pTextWindow[i]->setBgColor( r, g, b, a );

		// Resize the Info panel to fit it all
		int wide,tall;
		pTextWindow[i]->getTextImage()->getTextSizeWrapped( wide,tall);
		pTextWindow[i]->setSize(wide,tall);

		int xx,yy;
		pTextWindow[i]->getPos(xx,yy);
		int maxX=xx+wide;
		int maxY=yy+tall;

		//check to see if the image goes lower than the text
		//just use the red teams [0] images
		/*
		if (m_pClassImages[0][i]!=null)
		{
			m_pClassImages[0][i]->getPos(xx,yy);
			if ((yy+m_pClassImages[0][i]->getTall())>maxY)
			{
				maxY=yy+m_pClassImages[0][i]->getTall();
			}
		}
		*/

		m_pGameInfoPanel[i]->setSize( maxX , maxY );
		if (pfile) gEngfuncs.COM_FreeFile( pfile );
	}

	m_iCurrentInfo = 0;
	m_fAutoCloseTime = 0;
}

// Update
void CVoteGameplayPanel::Update()
{
	// Time
	float minutes = fmax( 0, (int)( m_iTime + m_fStartTime - gHUD.m_flTime ) / 60);
	float seconds = fmax( 0, ( m_iTime + m_fStartTime - gHUD.m_flTime ) - (minutes * 60));

	int votes[MAX_MODES + 1];
	int myVote = -1;

	// Count votes
	int highest = -1, hi = -1;
	for (int j = 0; j <= MAX_MODES; j++)
		m_pButtons[j]->setArmed(false);

	for ( int i = 0; i <= MAX_MODES; i++ )
	{
		votes[i] = 0;
		for ( int j = 1; j <= MAX_PLAYERS; j++ )
		{
			//if ( g_PlayerInfoList[j].name == NULL )
			//	continue; // empty player slot, skip
			if ( g_PlayerInfoList[j].thisplayer )
				myVote = g_PlayerExtraInfo[j].vote;

			if (g_PlayerExtraInfo[j].vote == (i + 1))
				votes[i] += 1;
		}

		for ( int j = 1; j <= MAX_PLAYERS; j++ )
		{
			if (highest < votes[i])
			{
				highest = votes[i];
				hi = i;
			}
		}
	}

	int r, g, b, a = 0;
	UnpackRGB(r, g, b, HudColor());
	if ( m_pScrollPanelBorder )
	{
		m_pScrollPanelBorder->setLineColor(r, g, b, 0);
		m_pScrollPanel->setBorder( m_pScrollPanelBorder );
	}

	for ( int i = 0; i <= MAX_MODES; i++ )
	{
		if (m_pButtons[i])
		{
			// Update button text (without vote count)
			char sz[256];
			sprintf(sz, "#%s", sGameplayModes[i]);
			char* localName = CHudTextMessage::BufferedLocaliseTextString( sz );
			sprintf(sz, " %s", localName);
			m_pButtons[i]->setText(sz);
			
			// Update vote tally label
			if (m_pVoteTallyLabels[i])
			{
				char voteSz[16];
				sprintf(voteSz, "%d", votes[i]);
				m_pVoteTallyLabels[i]->setText(voteSz);
				m_pVoteTallyLabels[i]->setFgColor(r, g, b, 0);
			}

			Color borderColor;
			if ((myVote - 1) == i)
			{
				m_pButtons[i]->setArmed(true);
				borderColor = Color( 255, 255, 255, a );
				m_pVoteTallyLabels[i]->setFgColor(255, 255, 255, 0);
			}
			else
			{
				// Update vote tally color to match button state
				if (votes[i] == highest && votes[i] > 0)
				{
					borderColor = Color( 0, 255, 0, a );
					m_pVoteTallyLabels[i]->setFgColor(0, 255, 0, 0);
				}
				else
				{
					borderColor = Color( r, g, b, a );
				}
			}
			if ( m_pButtonBorders[i] )
			{
				int br, bg, bb, ba;
				borderColor.getColor(br, bg, bb, ba);
				m_pButtonBorders[i]->setLineColor(br, bg, bb, ba);
				m_pButtons[i]->setBorder( m_pButtonBorders[i] );
			}

			m_pButtons[i]->setUnArmedColor(r, g, b, 0);
			pTitleLabel->setFgColor( r, g, b, 0 );

			// Continue setting colors
			pNameLabel[i]->setFgColor( r, g, b, a );
			pTextWindow[i]->setFgColor( r, g, b, a );

			if (votes[i] > 0)
			{
				m_pButtons[i]->setArmed(true);
				m_pButtons[i]->setBgColor(r, g, b, 255);
				if ((myVote - 1) == i)
					m_pButtons[i]->setArmedColor(255, 255, 255, 0);
				else if (votes[i] == highest && votes[i] > 0)
					m_pButtons[i]->setArmedColor(0, 255, 0, 0);
				else
					m_pButtons[i]->setArmedColor(r, g, b, 0);
			}
			else
			{
				if ( m_pButtonBorders[i] )
				{
					m_pButtonBorders[i]->setLineColor(r, g, b, a);
					m_pButtons[i]->setBorder( m_pButtonBorders[i] );
				}
			}
		}
	}

	if ( !gHUD.m_iIntermission && myVote > 0 )
	{
		if ( m_fAutoCloseTime <= 0 )
			m_fAutoCloseTime = gHUD.m_flTime + kRTVVotePanelCloseDelay;
		else if ( gHUD.m_flTime >= m_fAutoCloseTime )
		{
			gViewPort->HideVGUIMenu();
			return;
		}
	}
	else
	{
		m_fAutoCloseTime = 0;
	}

	char szTimeLeft[16];
	sprintf( szTimeLeft, "%.1f", seconds );
	pTitleLabel->setText(CHudTextMessage::LookupLine("CI_VoteHdr", "%s | Your Vote: %s | Time Left: %s"), gHUD.m_TextMessage.BufferedLocaliseTextString("#Title_VoteGameplay"), myVote > 0 ? sGameplayModes[myVote-1] : CHudTextMessage::LookupLine("CI_Vote_None", "None"), szTimeLeft);
}

//======================================
// Key inputs for the Class Menu
bool CVoteGameplayPanel::SlotInput( int iSlot )
{
	if ( (iSlot < 0) || (iSlot > 9) )
		return false;

	if ( !m_pButtons[ iSlot ] )
		return false;

	// Do nothing.
	return false;
}

//======================================
// Update the Class menu before opening it
void CVoteGameplayPanel::Open( void )
{
	SetActiveInfo(0);
	Update();
	CMenuPanel::Open();
}

//-----------------------------------------------------------------------------
// Purpose: Called each time a new level is started.
//-----------------------------------------------------------------------------
void CVoteGameplayPanel::Initialize( void )
{
	setVisible( false );
	m_pScrollPanel->setScrollValue( 0, 0 );
}

//======================================
// Mouse is over a class button, bring up the class info
void CVoteGameplayPanel::SetActiveInfo( int iInput )
{
	// Remove all the Info panels and bring up the specified one
	for (int i = 0; i <= MAX_MODES; i++)
	{
		//m_pButtons[i]->setArmed( false );
		m_pGameInfoPanel[i]->setVisible( false );
	}

	if ( iInput > MAX_MODES || iInput < 0 )
		iInput = 0;

	//m_pButtons[iInput]->setArmed( true );
	m_pGameInfoPanel[iInput]->setVisible( true );
	m_iCurrentInfo = iInput;

	m_pScrollPanel->setScrollValue(0,0);
	m_pScrollPanel->validate();
}
