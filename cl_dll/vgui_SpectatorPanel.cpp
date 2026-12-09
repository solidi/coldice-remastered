// vgui_SpectatorPanel.cpp: implementation of the SpectatorPanel class.
//
//////////////////////////////////////////////////////////////////////

#include "hud.h"
#include "cl_util.h"
#include "const.h"
#include "entity_state.h"
#include "cl_entity.h"
#include "pm_shared.h"
#include "vgui_TeamFortressViewport.h"
#include "vgui_SpectatorPanel.h"
#include "vgui_ScorePanel.h"

#include "Exports.h"

/*
==========================
HUD_ChatInputPosition

Sets the location of the input for chat text
==========================
*/

void CL_DLLEXPORT HUD_ChatInputPosition( int *x, int *y )
{
//	RecClChatInputPosition( x, y );

	if ( g_iUser1 != 0 || gEngfuncs.IsSpectateOnly() )
	{
		if ( gHUD.m_Spectator.m_pip->value == INSET_OFF )
		{
			*y = YRES( PANEL_HEIGHT );
		}
		else
		{
			*y = YRES( gHUD.m_Spectator.m_OverviewData.insetWindowHeight + 5 );
		}
	}
}

//////////////////////////////////////////////////////////////////////
// Construction/Destruction
//////////////////////////////////////////////////////////////////////

SpectatorPanel::SpectatorPanel(int x,int y,int wide,int tall) : Panel(x,y,wide,tall)
{
}

SpectatorPanel::~SpectatorPanel()
{

}

void SpectatorPanel::ActionSignal(int cmd)
{
	switch (cmd)
	{
		case SPECTATOR_PANEL_CMD_NONE :			break;

		case SPECTATOR_PANEL_CMD_OPTIONS :		gViewPort->ShowCommandMenu( gViewPort->m_SpectatorOptionsMenu );
												break;

		case SPECTATOR_PANEL_CMD_NEXTPLAYER :	gHUD.m_Spectator.FindNextPlayer(true);
												break;

		case SPECTATOR_PANEL_CMD_PREVPLAYER :	gHUD.m_Spectator.FindNextPlayer(false);
												break;

		case SPECTATOR_PANEL_CMD_PLAYERS :		gViewPort->ShowCommandMenu( gViewPort->m_PlayerMenu );
												break;

		case SPECTATOR_PANEL_CMD_HIDEMENU	:	ShowMenu(false); 
												break;

		case SPECTATOR_PANEL_CMD_CAMERA :		gViewPort->ShowCommandMenu( gViewPort->m_SpectatorCameraMenu );
												break;
		
		case SPECTATOR_PANEL_CMD_TOGGLE_INSET : gHUD.m_Spectator.SetModes( -1, 
													gHUD.m_Spectator.ToggleInset(false) );
												break;
		

		default : 	gEngfuncs.Con_DPrintf("Unknown SpectatorPanel ActionSingal %i.\n",cmd); break;
	}

}


void SpectatorPanel::Initialize()
{
	int x,y,wide,tall;
	
	getBounds(x,y,wide,tall);

	CSchemeManager * pSchemes = gViewPort->GetSchemeManager();

	SchemeHandle_t hSmallScheme = pSchemes->getSchemeHandle( "Team Info Text" );
	SchemeHandle_t hLargeScheme = pSchemes->getSchemeHandle( "Title Font" );
	
	m_TopBorder = new CTransparentPanel(64, 0, 0, ScreenWidth, PANEL_HEIGHT);
	m_TopBorder->setParent(this);
	m_PinLine = new Panel( 0, PANEL_HEIGHT, ScreenWidth, 1);
	m_PinLine->setParent( this );
	int r, g, b;
	UnpackRGB(r, g, b, HudColor());
	m_PinLine->setFgColor( r, g, b, 0 );
	m_PinLine->setBgColor( r, g, b, 0 );

	m_TopLeftTitle = new Label( "", 10, 10, wide, PANEL_HEIGHT - 10 );
	m_TopLeftTitle->setParent(m_TopBorder);
	m_TopLeftTitle->setFont( pSchemes->getFont(hLargeScheme) );
	m_TopLeftTitle->setPaintBackgroundEnabled(false);
	m_TopLeftTitle->setFgColor( 255, 255, 255, 0 );
	m_TopLeftTitle->setContentAlignment( vgui::Label::a_northwest );
	m_TopLeftTitle->setText(CHudTextMessage::BufferedLocaliseTextString( "#You_Dead" ));

	m_TopLeftSummary = new Label( "", 10, 0, wide, PANEL_HEIGHT - 10 );
	m_TopLeftSummary->setParent(m_TopBorder);
	m_TopLeftSummary->setFont( pSchemes->getFont(hSmallScheme) );
	m_TopLeftSummary->setPaintBackgroundEnabled(false);
	m_TopLeftSummary->setFgColor( 255, 255, 255, 0 );
	m_TopLeftSummary->setContentAlignment( vgui::Label::a_southwest );
	m_TopLeftSummary->setText(CHudTextMessage::BufferedLocaliseTextString( "#Next_Round" ));

	Label *commands = new Label( "", 0, 0, wide - 10, PANEL_HEIGHT );
	commands->setParent(m_TopBorder);
	commands->setFont( pSchemes->getFont(hSmallScheme) );
	commands->setPaintBackgroundEnabled(false);
	commands->setFgColor( 255, 255, 255, 0 );
	commands->setContentAlignment( vgui::Label::a_east );
	commands->setText(CHudTextMessage::LookupText("CI_Spec_Commands", "Switch targets [ +ATTACK ]\nSwitch mode [ +JUMP ]\nView inset [ +USE ]"));

	setPaintBackgroundEnabled(false);

	m_ExtraInfo = new Label( "Extra Info", 0, 0, wide, PANEL_HEIGHT );
	//m_ExtraInfo->setParent(m_TopBorder);
	m_ExtraInfo->setFont( pSchemes->getFont(hSmallScheme) );

	m_ExtraInfo->setPaintBackgroundEnabled(false);
	m_ExtraInfo->setFgColor( 143, 143, 54, 0 );
	m_ExtraInfo->setContentAlignment( vgui::Label::a_west );

	

	m_TimerImage = new CImageLabel( "timer", 0, 0, 14, 14 );
	//m_TimerImage->setParent(m_TopBorder);

	m_TopBanner = new CImageLabel( "banner", 0, 0, XRES(BANNER_WIDTH), YRES(BANNER_HEIGHT) );
	m_TopBanner->setParent(this);

	m_CurrentTime = new Label( "00:00", 0, 0, wide, PANEL_HEIGHT );
	//m_CurrentTime->setParent(m_TopBorder);
	m_CurrentTime->setFont( pSchemes->getFont(hSmallScheme) );
	m_CurrentTime->setPaintBackgroundEnabled(false);
	m_CurrentTime->setFgColor( 143, 143, 54, 0 );
	m_CurrentTime->setContentAlignment( vgui::Label::a_west );

	m_Separator = new Panel( 0, 0, XRES( 64 ), YRES( 96 ));
	//m_Separator->setParent( m_TopBorder );
	m_Separator->setFgColor( 59, 58, 34, 48 );
	m_Separator->setBgColor( 59, 58, 34, 48 );
	
	for ( int j= 0; j < TEAM_NUMBER; j++ )
	{
		m_TeamScores[j] = new Label( "   ", 0, 0, wide, PANEL_HEIGHT );
		//m_TeamScores[j]->setParent( m_TopBorder );
		m_TeamScores[j]->setFont( pSchemes->getFont(hSmallScheme) );
		m_TeamScores[j]->setPaintBackgroundEnabled(false);
		m_TeamScores[j]->setFgColor( 143, 143, 54, 0 );
		m_TeamScores[j]->setContentAlignment( vgui::Label::a_west );
		m_TeamScores[j]->setVisible ( false );
	}
	
	
	// Initialize command buttons.
//	m_OptionButton = new ColorButton( CHudTextMessage::BufferedLocaliseTextString( "#SPECT_OPTIONS" ), XRES(15), YRES(6), XRES(OPTIONS_BUTTON_X), YRES(20), false, false );
	m_OptionButton = new DropDownButton( CHudTextMessage::BufferedLocaliseTextString( "#SPECT_OPTIONS" ), XRES(15), YRES(6), XRES(OPTIONS_BUTTON_X), YRES(20), false, false );
	m_OptionButton->setContentAlignment( vgui::Label::a_center );
	m_OptionButton->setBoundKey( (char)255 );	// special no bound to avoid leading spaces in name 
	m_OptionButton->addActionSignal( new CSpectatorHandler_Command(this,SPECTATOR_PANEL_CMD_OPTIONS) );
	m_OptionButton->setUnArmedBorderColor ( 59, 58, 34, 48 );
	m_OptionButton->setArmedBorderColor ( 194, 202, 54, 0 );
	m_OptionButton->setUnArmedColor ( 143, 143, 54, 0 );
	m_OptionButton->setArmedColor ( 194, 202, 54, 0 );

	m_CamButton = new DropDownButton( CHudTextMessage::BufferedLocaliseTextString( "#CAM_OPTIONS" ),  ScreenWidth - ( XRES ( CAMOPTIONS_BUTTON_X ) + 15 ), YRES(6), XRES ( CAMOPTIONS_BUTTON_X ), YRES(20), false, false );
	m_CamButton->setContentAlignment( vgui::Label::a_center );
	m_CamButton->setBoundKey( (char)255 );	// special no bound to avoid leading spaces in name 
	m_CamButton->addActionSignal( new CSpectatorHandler_Command( this, SPECTATOR_PANEL_CMD_CAMERA ) );
	m_CamButton->setUnArmedBorderColor ( 59, 58, 34, 48 );
	m_CamButton->setArmedBorderColor ( 194, 202, 54, 0 );
	m_CamButton->setUnArmedColor ( 143, 143, 54, 0 );
	m_CamButton->setArmedColor ( 194, 202, 54, 0 );

//	m_PrevPlayerButton= new ColorButton("<", XRES( 15 + OPTIONS_BUTTON_X + 15 ), YRES(6), XRES(24), YRES(20), false, false );
	m_PrevPlayerButton= new CImageButton("arrowleft", XRES( 15 + OPTIONS_BUTTON_X + 15 ), YRES(6), XRES(24), YRES(20), false, false );
	m_PrevPlayerButton->setContentAlignment( vgui::Label::a_center );
	m_PrevPlayerButton->setBoundKey( (char)255 );	// special no bound to avoid leading spaces in name 
	m_PrevPlayerButton->addActionSignal( new CSpectatorHandler_Command(this,SPECTATOR_PANEL_CMD_PREVPLAYER) );
	m_PrevPlayerButton->setUnArmedBorderColor ( 59, 58, 34, 48 );
	m_PrevPlayerButton->setArmedBorderColor ( 194, 202, 54, 0 );
	m_PrevPlayerButton->setUnArmedColor ( 143, 143, 54, 0 );
	m_PrevPlayerButton->setArmedColor ( 194, 202, 54, 0 );

//	m_NextPlayerButton= new ColorButton(">", (ScreenWidth - (XRES ( CAMOPTIONS_BUTTON_X ) + 15)) - XRES ( 24 + 15 ), YRES(6), XRES(24), YRES(20),false, false );
	m_NextPlayerButton= new CImageButton("arrowright", (ScreenWidth - (XRES ( CAMOPTIONS_BUTTON_X ) + 15)) - XRES ( 24 + 15 ), YRES(6), XRES(24), YRES(20),false, false );
	m_NextPlayerButton->setContentAlignment( vgui::Label::a_center );
	m_NextPlayerButton->setBoundKey( (char)255 );	// special no bound to avoid leading spaces in name 
	m_NextPlayerButton->addActionSignal( new CSpectatorHandler_Command(this,SPECTATOR_PANEL_CMD_NEXTPLAYER) );
	m_NextPlayerButton->setUnArmedBorderColor ( 59, 58, 34, 48 );
	m_NextPlayerButton->setArmedBorderColor ( 194, 202, 54, 0 );
	m_NextPlayerButton->setUnArmedColor ( 143, 143, 54, 0 );
	m_NextPlayerButton->setArmedColor ( 194, 202, 54, 0 );

	// Initialize the bottom title.

	float flLabelSize = ( (ScreenWidth - (XRES ( CAMOPTIONS_BUTTON_X ) + 15)) - XRES ( 24 + 15 ) ) - XRES( (15 + OPTIONS_BUTTON_X + 15) + 38 );

	m_BottomMainButton = new DropDownButton("Spectator Bottom", 
		 XRES( ( 15 + OPTIONS_BUTTON_X + 15 ) + 31 ), YRES(6), flLabelSize, YRES(20), 
		false, false );

	m_BottomMainButton->setPaintBackgroundEnabled(false);
	m_BottomMainButton->setFgColor( Scheme::sc_primary1 );
	m_BottomMainButton->setContentAlignment( vgui::Label::a_center );
	m_BottomMainButton->setBorder( new LineBorder( Color( 59, 58, 34, 48 ) ) );
	m_BottomMainButton->setBoundKey( (char)255 );	// special no bound to avoid leading spaces in name 
	m_BottomMainButton->addActionSignal( new CSpectatorHandler_Command(this,SPECTATOR_PANEL_CMD_PLAYERS) );
	m_BottomMainButton->setUnArmedBorderColor ( 59, 58, 34, 48 );
	m_BottomMainButton->setArmedBorderColor ( 194, 202, 54, 0 );
	m_BottomMainButton->setUnArmedColor ( 143, 143, 54, 0 );
	m_BottomMainButton->setArmedColor ( 194, 202, 54, 0 );
	m_BottomMainButton->setFgColor( r, g, b, 0 );

	m_BottomMainLabel = new Label("", 0, 0, wide, PANEL_HEIGHT);

	m_BottomMainLabel->setParent(m_TopBorder);
	m_BottomMainLabel->setPaintBackgroundEnabled(false);
	//m_BottomMainLabel->setFgColor( Scheme::sc_primary1 );
	m_BottomMainLabel->setFont( pSchemes->getFont(hLargeScheme) );
	m_BottomMainLabel->setFgColor(r, g, b, 0);
	m_BottomMainLabel->setContentAlignment( vgui::Label::a_center );
	m_BottomMainLabel->setBorder( NULL );
	m_BottomMainLabel->setVisible(false);
	
	m_InsetViewButton = new ColorButton("", XRES(2), YRES(2), XRES(240), YRES(180), false, false );
	m_InsetViewButton->setParent( this );
	m_InsetViewButton->setBoundKey( (char)255 );
	m_InsetViewButton->addActionSignal( new CSpectatorHandler_Command(this,SPECTATOR_PANEL_CMD_TOGGLE_INSET) );
	m_InsetViewButton->setUnArmedBorderColor ( r, g, b, 0 );
	m_InsetViewButton->setArmedBorderColor ( 255, 255, 255, 0 );
	m_InsetViewButton->setUnArmedColor ( r, g, b, 0 );
	m_InsetViewButton->setArmedColor ( 255, 255, 255, 0 );
	m_InsetViewButton->setBgColor( r, g, b, 200 );
	//m_InsetViewButton->setArmed(TRUE);

	m_menuVisible = false;
	m_insetVisible = false;
//	m_HideButton->setVisible(false);
	m_CamButton->setVisible(false);
	m_OptionButton->setVisible(false);
	m_NextPlayerButton->setVisible(false);
	m_PrevPlayerButton->setVisible(false);
	m_TopBanner->setVisible( false );
	m_ExtraInfo->setVisible( false );
	m_Separator->setVisible( false );
	m_TimerImage->setVisible( false );

	// Create team selection options panel - vertical layout, centered on screen
	int btnWidth = ScreenWidth / 8;
	int btnHeight = YRES(35);
	int btnSpacing = YRES(5);
	int panelWidth = btnWidth + XRES(20); // button + left and right margins
	int panelHeight = (btnHeight * 4) + (btnSpacing * 5); // 4 buttons + 5 margins (top, 3 between, bottom)
	int panelX = (ScreenWidth - panelWidth) / 2;  // Centered horizontally
	int panelY = (ScreenHeight - panelHeight) / 2;  // Centered vertically

	m_OptionsPanel = new CTransparentPanel(200, panelX, panelY, panelWidth, panelHeight);
	m_OptionsPanel->setParent(this);
	m_OptionsPanel->setVisible(false);

	int btnX = XRES(10);
	int btnY = btnSpacing;

	// Get HudColor for button styling
	UnpackRGB(r, g, b, HudColor());

	// Auto Assign button (top)
	m_AutoAssignButton = new ColorButton(CHudTextMessage::LookupLine("CI_Spec_AutoJoin", "Auto Join"), btnX, btnY, btnWidth, btnHeight, false, false);
	m_AutoAssignButton->setParent(m_OptionsPanel);
	m_AutoAssignButton->addActionSignal(new CMenuHandler_StringCommand("auto_join"));
	m_AutoAssignButton->setBoundKey((char)255);  // Disable key prefix spacing
	m_AutoAssignButton->setContentAlignment(vgui::Label::a_center);
	m_AutoAssignButton->setUnArmedColor(r, g, b, 0);  // HudColor text when not armed
	m_AutoAssignButton->setArmedColor(255, 255, 255, 0);  // White text when armed
	m_AutoAssignButton->setUnArmedBorderColor(r, g, b, 0);  // HudColor border
	m_AutoAssignButton->setArmedBorderColor(255, 255, 255, 0);  // White border when armed
	m_AutoAssignButton->setBgColor(r, g, b, 0);
	
	// Join Blue button
	btnY += btnHeight + btnSpacing;
	m_JoinBlueButton = new ColorButton(CHudTextMessage::LookupLine("CI_Spec_JoinBlue", "Join Blue"), btnX, btnY, btnWidth, btnHeight, false, false);
	m_JoinBlueButton->setParent(m_OptionsPanel);
	m_JoinBlueButton->addActionSignal(new CMenuHandler_StringCommand("join_blue"));
	m_JoinBlueButton->setBoundKey((char)255);  // Disable key prefix spacing
	m_JoinBlueButton->setContentAlignment(vgui::Label::a_center);
	m_JoinBlueButton->setUnArmedColor(r, g, b, 0);  // HudColor text when not armed
	m_JoinBlueButton->setArmedColor(255, 255, 255, 0);  // White text when armed
	m_JoinBlueButton->setUnArmedBorderColor(r, g, b, 0);  // HudColor border
	m_JoinBlueButton->setArmedBorderColor(255, 255, 255, 0);  // White border when armed
	m_JoinBlueButton->setBgColor(r, g, b, 0);

	// Join Red button
	btnY += btnHeight + btnSpacing;
	m_JoinRedButton = new ColorButton(CHudTextMessage::LookupLine("CI_Spec_JoinRed", "Join Red"), btnX, btnY, btnWidth, btnHeight, false, false);
	m_JoinRedButton->setParent(m_OptionsPanel);
	m_JoinRedButton->addActionSignal(new CMenuHandler_StringCommand("join_red"));
	m_JoinRedButton->setBoundKey((char)255);  // Disable key prefix spacing
	m_JoinRedButton->setContentAlignment(vgui::Label::a_center);
	m_JoinRedButton->setUnArmedColor(r, g, b, 0);  // HudColor text when not armed
	m_JoinRedButton->setArmedColor(255, 255, 255, 0);  // White text when armed
	m_JoinRedButton->setUnArmedBorderColor(r, g, b, 0);  // HudColor border
	m_JoinRedButton->setArmedBorderColor(255, 255, 255, 0);  // White border when armed
	m_JoinRedButton->setBgColor(r, g, b, 0);

	// Surprise Me button (third)
	btnY += btnHeight + btnSpacing;
	m_SurpriseMeButton = new ColorButton(CHudTextMessage::LookupLine("CI_Spec_SurpriseMe", "Surprise Me"), btnX, btnY, btnWidth, btnHeight, false, false);
	m_SurpriseMeButton->setParent(m_OptionsPanel);
	m_SurpriseMeButton->addActionSignal(new CSpectatorHandler_SurpriseMe(this));
	m_SurpriseMeButton->setBoundKey((char)255);  // Disable key prefix spacing
	m_SurpriseMeButton->setContentAlignment(vgui::Label::a_center);
	m_SurpriseMeButton->setUnArmedColor(r, g, b, 0);  // HudColor text when not armed
	m_SurpriseMeButton->setArmedColor(255, 255, 255, 0);  // White text when armed
	m_SurpriseMeButton->setUnArmedBorderColor(r, g, b, 0);  // HudColor border
	m_SurpriseMeButton->setArmedBorderColor(255, 255, 255, 0);  // White border when armed
	m_SurpriseMeButton->setBgColor(r, g, b, 0);

	// Spectate button (bottom)
	btnY += btnHeight + btnSpacing;
	m_SpectateButton = new ColorButton(CHudTextMessage::LookupLine("CI_Spec_Spectate", "Spectate"), btnX, btnY, btnWidth, btnHeight, false, false);
	m_SpectateButton->setParent(m_OptionsPanel);
	m_SpectateButton->addActionSignal(new CMenuHandler_StringCommand("spectate"));
	m_SpectateButton->setBoundKey((char)255);  // Disable key prefix spacing
	m_SpectateButton->setContentAlignment(vgui::Label::a_center);
	m_SpectateButton->setUnArmedColor(r, g, b, 0);  // HudColor text when not armed
	m_SpectateButton->setArmedColor(255, 255, 255, 0);  // White text when armed
	m_SpectateButton->setUnArmedBorderColor(r, g, b, 0);  // HudColor border
	m_SpectateButton->setArmedBorderColor(255, 255, 255, 0);  // White border when armed
	m_SpectateButton->setBgColor(r, g, b, 0);

	m_optionsVisible = false;
	m_flSurpriseMeCooldown = 0.0f;
		
}

void SpectatorPanel::ShowMenu(bool isVisible)
{
//	m_HideButton->setVisible(isVisible);	m_HideButton->setArmed( false );
	m_OptionButton->setVisible(isVisible);		m_OptionButton->setArmed( false );
	m_CamButton->setVisible(isVisible);			m_CamButton->setArmed( false );
	m_NextPlayerButton->setVisible(isVisible);	m_NextPlayerButton->setArmed( false );
	m_PrevPlayerButton->setVisible(isVisible);	m_PrevPlayerButton->setArmed( false );

	if ( !isVisible )
	{
		//int iLabelSizeX, iLabelSizeY;
		m_BottomMainLabel->setVisible(true);
		m_BottomMainButton->setVisible(false);

		//m_BottomMainLabel->getSize( iLabelSizeX, iLabelSizeY );
		//m_BottomMainLabel->setPos( ( ScreenWidth / 2 ) - (iLabelSizeX/2), YRES(6) );
	}
	else
	{
		//m_BottomMainButton->setPos( XRES( ( 15 + OPTIONS_BUTTON_X + 15 ) + 31 ), YRES(6) );
		m_BottomMainLabel->setVisible(false);
		m_BottomMainButton->setVisible(true);
	}

	if ( !isVisible )
	{
		gViewPort->HideCommandMenu();

		// if switching from visible menu to invisible menu, show help text
		if ( m_menuVisible && this->isVisible() )
		{
			char string[ 64 ];

			_snprintf( string, sizeof( string ) - 1, "%c%s", HUD_PRINTCENTER, CHudTextMessage::BufferedLocaliseTextString( "#Spec_Duck" ) );
			string[ sizeof( string ) - 1 ] = '\0';

			// gHUD.m_TextMessage.MsgFunc_TextMsg( NULL, strlen( string ) + 1, string );
		}
	}

	m_menuVisible = isVisible;

	gViewPort->UpdateCursorState();
}

void SpectatorPanel::ShowOptions(bool isVisible)
{
	if (!isVisible)
	{
		m_OptionsPanel->setVisible(false);
		m_AutoAssignButton->setArmed(false);
		m_JoinBlueButton->setArmed(false);
		m_JoinRedButton->setArmed(false);
		m_SurpriseMeButton->setArmed(false);
		m_SpectateButton->setArmed(false);
		m_optionsVisible = false;
		gViewPort->UpdateCursorState();
		return;
	}

	m_TopLeftTitle->setText(CHudTextMessage::BufferedLocaliseTextString( "#Select_Mode" ));
	m_TopLeftSummary->setText(CHudTextMessage::BufferedLocaliseTextString( "#Choose_Option" ));

	// Show/hide buttons based on menu mode 
	int menuMode = g_iUser3;

	// Reset all buttons to hidden first
	m_AutoAssignButton->setVisible(false);
	m_JoinBlueButton->setVisible(false);
	m_JoinRedButton->setVisible(false);
	m_SurpriseMeButton->setVisible(false);
	m_SpectateButton->setVisible(false);

	int visibleButtonCount = 0;

	switch (menuMode)
	{
	case OBS_UNDECIDED_SIMPLE:
		// Show: Auto Assign, Surprise Me, Spectate
		m_AutoAssignButton->setVisible(true);
		m_SurpriseMeButton->setVisible(true);
		m_SpectateButton->setVisible(true);
		visibleButtonCount = 3;
		break;

	case OBS_UNDECIDED_BLUE:
		// Show: Auto Assign, Join Blue, Spectate
		m_AutoAssignButton->setVisible(true);
		m_JoinBlueButton->setVisible(true);
		m_SpectateButton->setVisible(true);
		visibleButtonCount = 3;
		break;

	case OBS_UNDECIDED_RED:
		// Show: Auto Assign, Join Red, Spectate
		m_AutoAssignButton->setVisible(true);
		m_JoinRedButton->setVisible(true);
		m_SpectateButton->setVisible(true);
		visibleButtonCount = 3;
		break;

	case OBS_UNDECIDED_BOTH:
		// Show: All buttons
		m_AutoAssignButton->setVisible(true);
		m_JoinBlueButton->setVisible(true);
		m_JoinRedButton->setVisible(true);
		m_SpectateButton->setVisible(true);
		visibleButtonCount = 4;
		break;

	default:
		// Don't show the panel for other modes
		m_OptionsPanel->setVisible(false);
		m_optionsVisible = false;
		gViewPort->UpdateCursorState();
		return;
	}

	// Resize panel to fit only visible buttons
	int btnWidth = ScreenWidth / 8;
	int btnHeight = YRES(35);
	int btnSpacing = YRES(5);
	int panelWidth = btnWidth + XRES(20);
	int panelHeight = (btnHeight * visibleButtonCount) + (btnSpacing * (visibleButtonCount + 1));
	int panelX = (ScreenWidth - panelWidth) / 2;
	int panelY = (ScreenHeight - panelHeight) / 2;
	
	m_OptionsPanel->setBounds(panelX, panelY, panelWidth, panelHeight);

	// Reposition visible buttons sequentially
	int btnX = XRES(10);
	int currentY = btnSpacing;
	
	if (m_AutoAssignButton->isVisible())
	{
		m_AutoAssignButton->setPos(btnX, currentY);
		currentY += btnHeight + btnSpacing;
	}
	
	if (m_JoinBlueButton->isVisible())
	{
		m_JoinBlueButton->setPos(btnX, currentY);
		currentY += btnHeight + btnSpacing;
	}
	
	if (m_JoinRedButton->isVisible())
	{
		m_JoinRedButton->setPos(btnX, currentY);
		currentY += btnHeight + btnSpacing;
	}
	
	if (m_SurpriseMeButton->isVisible())
	{
		m_SurpriseMeButton->setPos(btnX, currentY);
		currentY += btnHeight + btnSpacing;
	}
	
	if (m_SpectateButton->isVisible())
	{
		m_SpectateButton->setPos(btnX, currentY);
		currentY += btnHeight + btnSpacing;
	}

	m_OptionsPanel->setVisible(true);
	m_optionsVisible = true;
	gViewPort->UpdateCursorState();
}


const char *GetSpectatorLabel ( int iMode )
{
	switch ( iMode )
	{
		case OBS_CHASE_LOCKED:
			return "#OBS_CHASE_LOCKED";

		case OBS_CHASE_FREE:
			return "#OBS_CHASE_FREE";

		case OBS_ROAMING:
			return "#OBS_ROAMING";
		
		case OBS_IN_EYE:
			return "#OBS_IN_EYE";

		case OBS_MAP_FREE:
			return "#OBS_MAP_FREE";

		case OBS_MAP_CHASE:
			return "#OBS_MAP_CHASE";

		case OBS_NONE:
		default:
			return "#OBS_NONE";
	}

	return "";
}

void SpectatorPanel::EnableInsetView(bool isEnabled)
{
	int x = gHUD.m_Spectator.m_OverviewData.insetWindowX;
	int y = gHUD.m_Spectator.m_OverviewData.insetWindowY;
	int wide = gHUD.m_Spectator.m_OverviewData.insetWindowWidth;
	int tall = gHUD.m_Spectator.m_OverviewData.insetWindowHeight;
	int offset = x + wide + 2;
	
	if ( isEnabled )
	{
		// short black bar to see full inset
		// m_TopBorder->setBounds(	XRES(offset), 0, XRES(640 - offset ), PANEL_HEIGHT );

		//if ( gEngfuncs.IsSpectateOnly() )
		//{
		//	m_TopBanner->setVisible( true );
		//	m_TopBanner->setPos( XRES(offset), 0 );
		//}
		//else
		//	m_TopBanner->setVisible( false );
		
		m_InsetViewButton->setBounds(	x -1, y, 
										XRES( wide +2), YRES( tall - 1 ) );
		m_InsetViewButton->setVisible(true);
	}
	else
	{	
		// full black bar, no inset border
		// show banner only in real HLTV mode
		if ( gEngfuncs.IsSpectateOnly() )
		{
			m_TopBanner->setVisible( true );
			m_TopBanner->setPos( 0,0 );
		}
		else
			m_TopBanner->setVisible( false );

		m_TopBorder->setBounds( 0, 0, ScreenWidth, PANEL_HEIGHT );
						
		m_InsetViewButton->setVisible(false);
	}

	m_insetVisible = isEnabled;

	Update();

	m_CamButton->setText( CHudTextMessage::BufferedLocaliseTextString( GetSpectatorLabel( g_iUser1 ) ) );
}




void SpectatorPanel::Update()
{
	int iTextWidth, iTextHeight;
	int iTimeHeight, iTimeWidth;
	int offset,j;

	if ( m_insetVisible )
		offset = gHUD.m_Spectator.m_OverviewData.insetWindowX + gHUD.m_Spectator.m_OverviewData.insetWindowWidth + 2;
	else
		offset = 0;

	bool visible = gHUD.m_Spectator.m_drawstatus->value != 0;
	
	m_ExtraInfo->setVisible( visible );
	m_TimerImage->setVisible( visible );
	m_CurrentTime->setVisible( visible );
	m_Separator->setVisible( visible );

	for ( j= 0; j < TEAM_NUMBER; j++ )
		m_TeamScores[j]->setVisible( visible );

	if ( !visible )
		return;
		
	m_ExtraInfo->getTextSize( iTextWidth, iTextHeight );
	m_CurrentTime->getTextSize( iTimeWidth, iTimeHeight );

	iTimeWidth += XRES ( SEPERATOR_WIDTH*2 + 1 ); // +timer icon
	iTimeWidth += ( SEPERATOR_WIDTH-(iTimeWidth%SEPERATOR_WIDTH) );

	if ( iTimeWidth > iTextWidth )
		iTextWidth = iTimeWidth;

	int xPos = ScreenWidth - ( iTextWidth + XRES ( SEPERATOR_WIDTH + offset ) );

	m_ExtraInfo->setBounds( xPos, YRES( SEPERATOR_HEIGHT ), iTextWidth, iTextHeight );

	m_TimerImage->setBounds( xPos, YRES( SEPERATOR_HEIGHT ) + iTextHeight , XRES(SEPERATOR_WIDTH*2 + 1), YRES(SEPERATOR_HEIGHT + 1) );
	
	m_CurrentTime->setBounds( xPos + XRES ( SEPERATOR_WIDTH*2 + 1 ), YRES( SEPERATOR_HEIGHT ) + iTextHeight , iTimeWidth, iTimeHeight );

	m_Separator->setPos( ScreenWidth - ( iTextWidth + XRES ( 2*SEPERATOR_WIDTH+SEPERATOR_WIDTH/2+offset ) ) , YRES( 5 ) );
	m_Separator->setSize( XRES( 1 ),  PANEL_HEIGHT - 10  );

	int r, g, b;
	UnpackRGB(r, g, b, HudColor());
	m_PinLine->setFgColor( r, g, b, 0 );
	m_PinLine->setBgColor( r, g, b, 0 );

	m_AutoAssignButton->setUnArmedColor(r, g, b, 0);
	m_AutoAssignButton->setUnArmedBorderColor(r, g, b, 0);
	m_AutoAssignButton->setBgColor(r, g, b, 0);
	m_SurpriseMeButton->setUnArmedColor(r, g, b, 0);
	m_SurpriseMeButton->setUnArmedBorderColor(r, g, b, 0);
	m_SurpriseMeButton->setBgColor(r, g, b, 0);
	m_JoinBlueButton->setUnArmedColor(r, g, b, 0);
	m_JoinBlueButton->setUnArmedBorderColor(r, g, b, 0);
	m_JoinBlueButton->setBgColor(r, g, b, 0);
	m_JoinRedButton->setUnArmedColor(r, g, b, 0);
	m_JoinRedButton->setUnArmedBorderColor(r, g, b, 0);
	m_JoinRedButton->setBgColor(r, g, b, 0);
	m_SpectateButton->setUnArmedColor(r, g, b, 0);
	m_SpectateButton->setUnArmedBorderColor(r, g, b, 0);
	m_SpectateButton->setBgColor(r, g, b, 0);

	if (!g_iUser3)
	{
		if (gHUD.m_Teamplay == GAME_ARENA ||
			gHUD.m_Teamplay == GAME_LMS ||
			gHUD.m_Teamplay == GAME_CHILLDEMIC ||
			gHUD.m_Teamplay == GAME_HORDE ||
			gHUD.m_Teamplay == GAME_ICEMAN ||
			gHUD.m_Teamplay == GAME_PROPHUNT ||
			gHUD.m_Teamplay == GAME_SHIDDEN)
		{
			m_TopLeftTitle->setText(CHudTextMessage::BufferedLocaliseTextString( "#You_Dead" ));
			m_TopLeftSummary->setText(CHudTextMessage::BufferedLocaliseTextString( "#Next_Round" ));
		}
		else
		{
			m_TopLeftTitle->setText(CHudTextMessage::BufferedLocaliseTextString( "#You_Spec" ));
			m_TopLeftSummary->setText(CHudTextMessage::BufferedLocaliseTextString( "#Spec_Menu" ));
		}
	}
	else
	{
		char title[80];
		sprintf( title, "#%s", sGameplayModes[gHUD.m_Teamplay] );
		m_TopLeftTitle->setText(CHudTextMessage::BufferedLocaliseTextString(title));
		m_TopLeftSummary->setText(CHudTextMessage::BufferedLocaliseTextString( "#Choose_Option" ));
	}

	for ( j= 0; j < TEAM_NUMBER; j++ )
	{
		int iwidth, iheight;
			
		m_TeamScores[j]->getTextSize( iwidth, iheight );
		m_TeamScores[j]->setBounds( ScreenWidth - ( iTextWidth + XRES ( 2*SEPERATOR_WIDTH+2*SEPERATOR_WIDTH/2+offset ) + iwidth ), YRES( SEPERATOR_HEIGHT ) + ( iheight * j ), iwidth, iheight );
	}
}

void CSpectatorHandler_SurpriseMe::actionPerformed( Panel * panel )
{
	float currentTime = gEngfuncs.GetClientTime();
	
	// Check if cooldown has expired
	if (currentTime >= m_pParent->m_flSurpriseMeCooldown)
	{
		// Array of funny sounds - easy to add more!
		const char* surpriseSounds[] = {
			"handgun_selected.wav",
			"fart.wav",
			"chicken.wav",
			"hohoho.wav",
			"shart.wav",
			"barney/c1a2_ba_4zomb.wav",
		};
		const int numSounds = sizeof(surpriseSounds) / sizeof(surpriseSounds[0]);
		
		// Pick a random sound
		int randomIndex = gEngfuncs.pfnRandomLong(0, numSounds - 1);
		
		// Play the randomly selected sound
		gEngfuncs.pfnPlaySoundByName((char*)surpriseSounds[randomIndex], 1.0f);
		
		// Set cooldown for 3 seconds from now
		m_pParent->m_flSurpriseMeCooldown = currentTime + 3.0f;
	}
}
