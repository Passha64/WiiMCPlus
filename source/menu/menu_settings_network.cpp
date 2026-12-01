/****************************************************************************
 * WiiMC
 * Tantric 2009-2012
 *
 * menu_settings_network.cpp
 * The network settings screens - SMB shares and FTP sites
 * Split from menu.cpp
 ***************************************************************************/

#include <gccore.h>
#include <ogcsys.h>
#include <stdio.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <wchar.h>

#include "libwiigui/gui.h"
#include "menu.h"
#include "messages.h" // MessageShow, MessageAskRetry (docs/ERRORS.md)
#include "look/look.h" // new look (docs/LOOK.md)
#include "menu_internal.h"
#include "menu_settings.h" // names shared with menu.cpp
#include "wiimc.h"         // SILENT
#include "settings.h"
#include "settings_table.h" // SettingNext
#include "networkop.h"     // CloseShare, CloseFTP
#include "utils/gettext.h"
#include "filelist.h"
#include "pointer.h"       // ListTextSize
#include "menu_screenarea.h"

// current index of FTP/SMB share being edited
static int netEditIndex = 0;

void MenuSettingsNetwork()
{
	int ret;
	int i = 0;
	OptionList options;
	
	// find all currently set SMB/FTP entries
	int map[MAX_OPTIONS];

	// the drafts (sec-Rete-B): a section DLNA with one row (its meaning under
	// the name), a section of the shares (the address under the name), Add
	// SMB / Add FTP as two pills under them
	char shareAddr[MAX_OPTIONS][60];

	// first line: when the network starts (user 27/11: from General); map -2
	snprintf(options.name[i], sizeof(options.name[0]), "Start Network");
	snprintf(options.value[i], sizeof(options.value[0]), "%s", WiiSettings.networkStart ? "When Needed" : "At Start");
	options.icon[i] = 0;
	map[i] = -2;
	i++;

	// then: DLNA Folder Memory, switched with A (fix322); map -1
	snprintf(options.name[i], sizeof(options.name[0]), "Remember the DLNA folders");
	snprintf(options.value[i], sizeof(options.value[0]), "%s", WiiSettings.dlnaFolderMemory ? "On" : "Off");
	options.icon[i] = 0;
	map[i] = -1;
	i++;
	
	for(int j=0; j < MAX_SHARES; j++)
	{
		if(WiiSettings.smbConf[j].share[0] != 0)
		{
			options.icon[i] = ICON_SMB;
			map[i] = j;
			// under the name: where it is (the value: "›" on the right)
			if(WiiSettings.smbConf[j].ip[0])
				snprintf(shareAddr[i], sizeof(shareAddr[0]), "%s \xc2\xb7 %s", WiiSettings.smbConf[j].ip, WiiSettings.smbConf[j].share);
			else
				snprintf(shareAddr[i], sizeof(shareAddr[0]), "%s", WiiSettings.smbConf[j].share);
			snprintf(options.value[i], sizeof(options.value[0]), "%s", shareAddr[i]);

			if(WiiSettings.smbConf[j].displayname[0] != 0)
				snprintf(options.name[i], sizeof(options.name[0]), "%s", WiiSettings.smbConf[j].displayname);
			else
				snprintf(options.name[i], 60, "%s", WiiSettings.smbConf[j].share);
			i++;
		}
	}
	for(int j=0; j < MAX_SHARES; j++)
	{
		if(WiiSettings.ftpConf[j].ip[0] != 0)
		{
			options.icon[i] = ICON_FTP;
			map[i] = j + MAX_SHARES;
			if(WiiSettings.ftpConf[j].port > 0)
				snprintf(shareAddr[i], sizeof(shareAddr[0]), "%s \xc2\xb7 %s %d", WiiSettings.ftpConf[j].ip, gettext("port"), WiiSettings.ftpConf[j].port);
			else
				snprintf(shareAddr[i], sizeof(shareAddr[0]), "%s", WiiSettings.ftpConf[j].ip);
			snprintf(options.value[i], sizeof(options.value[0]), "%s", shareAddr[i]);

			if(WiiSettings.ftpConf[j].displayname[0] != 0)
				snprintf(options.name[i], sizeof(options.name[0]), "%s", WiiSettings.ftpConf[j].displayname);
			else
				snprintf(options.name[i], 60, "%s@%s/%s", WiiSettings.ftpConf[j].user[0] ? WiiSettings.ftpConf[j].user : "anonymous", WiiSettings.ftpConf[j].ip, WiiSettings.ftpConf[j].folder);
			i++;
		}
	}

	options.length = i;

	// the drafts: "Settings › Network" as the other settings (menu_settings.cpp),
	// "Settings › " lighter, made of translated pieces
	char title[100];
	snprintf(title, sizeof(title), "%s \xe2\x80\xba ", gettext("Settings"));
	GuiText titleTxt(title, LOOK_PATH, look.text2);
	titleTxt.SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
	titleTxt.SetPosition(LOOK_MARGIN, LOOK_NAV_Y + 20 - screenheight / 2);
	GuiText lastTxt("Network", LOOK_PATH, look.text);
	lastTxt.SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
	lastTxt.SetPosition(LOOK_MARGIN + titleTxt.GetTextWidth(), LOOK_NAV_Y + 20 - screenheight / 2);


	LookBackBar backBtn("Go back"); // drawn, new look (docs/LOOK.md)
	backBtn.SetTrigger(trigA);
	backBtn.SetTrigger(trigB);

	// Add SMB / Add FTP: two pills 264x46 at y 362, a "+" before the words
	GuiImageData plusData(look_plus_png);
	GuiText addsmbBtnTxt("Add SMB", 19, look.text);
	GuiImage addsmbPlus(&plusData);
	LookBox addsmbBtnImg(264, 46, look.button, 23); addsmbBtnImg.SetRing(look.buttonRing, 2); // the drafts: the colour of the chosen row, a light ring
	LookBox addsmbBtnImgOver(264, 46, look.button, 23); addsmbBtnImgOver.SetRing(look.buttonRing, 4); // pointed at: a thicker ring
	GuiButton addsmbBtn(264, 46);
	addsmbBtn.SetPosition(LOOK_MARGIN, 362);
	addsmbBtn.SetImage(&addsmbBtnImg);
	addsmbBtn.SetImageOver(&addsmbBtnImgOver);
	addsmbBtn.SetTrigger(trigA);
	addsmbBtn.SetEffectGrow();

	GuiText addftpBtnTxt("Add FTP", 19, look.text);
	GuiImage addftpPlus(&plusData);
	LookBox addftpBtnImg(264, 46, look.button, 23); addftpBtnImg.SetRing(look.buttonRing, 2);
	LookBox addftpBtnImgOver(264, 46, look.button, 23); addftpBtnImgOver.SetRing(look.buttonRing, 4);
	GuiButton addftpBtn(264, 46);
	addftpBtn.SetPosition(screenwidth - LOOK_MARGIN - 264, 362);
	addftpBtn.SetImage(&addftpBtnImg);
	addftpBtn.SetImageOver(&addftpBtnImgOver);
	addftpBtn.SetTrigger(trigA);
	addftpBtn.SetEffectGrow();

	// a translation longer than the button ran over its edge (photo, fix202):
	// smaller letters until it fits; the "+" and the words together in the middle
	FitTextWidth(&addsmbBtnTxt, 264 - 60);
	FitTextWidth(&addftpBtnTxt, 264 - 60);
	GuiText *addTxt[2] = { &addsmbBtnTxt, &addftpBtnTxt };
	GuiImage *addPlus[2] = { &addsmbPlus, &addftpPlus };
	GuiButton *addBtn[2] = { &addsmbBtn, &addftpBtn };
	for(int k = 0; k < 2; k++)
	{
		int tw = 22 + 8 + addTxt[k]->GetTextWidth(), x0 = (264 - tw) / 2;
		addPlus[k]->SetTint(look.text);
		addPlus[k]->SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
		addPlus[k]->SetPosition(x0, 0);
		addTxt[k]->SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
		addTxt[k]->SetPosition(x0 + 30, -1);
		addBtn[k]->SetIcon(addPlus[k]);
		addBtn[k]->SetLabel(addTxt[k]);
	}

	// the titles of the two sections, small capitals in the accent colour

	// the meaning of the DLNA row under its name
	const char *dlnaOn = "Yes: back to the last folder";
	const char *dlnaOff = "No: it starts from the beginning";

	// rows 56 (two lines whatever the Row Size), 3 shown: DLNA and 2 shares;
	// 30 px under DLNA for the shares' title (sec-Rete-B: rows at 140 / 226)
	GuiOptionBrowser optionBrowser(screenwidth, 6, &options, 56);
	// the section titles of the list (user 28/11: as every settings page)
	optionBrowser.SetSectionTitle(0, "Connection");
	optionBrowser.SetSectionTitle(1, "DLNA");
	if(options.length > 2)
		optionBrowser.SetSectionTitle(2, "Your shares");
	optionBrowser.SetListHeight(362 - 6 - LOOK_LIST_TOP); // over Add SMB / Add FTP
	optionBrowser.SetSubText(1, WiiSettings.dlnaFolderMemory ? dlnaOn : dlnaOff);
	optionBrowser.SetPosition(0, LOOK_LIST_TOP);
	optionBrowser.SetCol1Position(optionBrowser.IconTextX()); // after the icons, which grow with Row Size (fix322)
	optionBrowser.SetAlignment(ALIGN_LEFT, ALIGN_TOP);
	optionBrowser.TriggerUpdate();
	SettingsPlaceRestore(MENU_SETTINGS_NETWORK, &optionBrowser); // back from a share: where it was

	SuspendGui();
	GuiWindow w(screenwidth, screenheight);
	w.Append(&backBtn);
	w.Append(&addsmbBtn);
	w.Append(&addftpBtn);
	if(options.length > 0)
		mainWindow->Append(&optionBrowser);
	mainWindow->Append(&w);
	mainWindow->Append(&titleTxt);
	mainWindow->Append(&lastTxt);
	ResumeGui();

	while(menuCurrent == MENU_SETTINGS_NETWORK && !guiShutdown)
	{
		usleep(THREAD_SLEEP);
		SIM_FRAME();

		ret = optionBrowser.GetClickedOption();

		if(ret >= 0 && map[ret] == -2)
		{
			SettingNext("networkStart");
			snprintf(options.value[ret], sizeof(options.value[0]), "%s", WiiSettings.networkStart ? "When Needed" : "At Start");
			optionBrowser.TriggerUpdate();
			SaveSettings(SILENT);
			continue;
		}

		if(ret >= 0 && map[ret] == -1)
		{
			WiiSettings.dlnaFolderMemory ^= 1;
			snprintf(options.value[ret], sizeof(options.value[0]), "%s", WiiSettings.dlnaFolderMemory ? "On" : "Off");
			optionBrowser.SetSubText(1, WiiSettings.dlnaFolderMemory ? dlnaOn : dlnaOff);
			optionBrowser.TriggerUpdate();
			SaveSettings(SILENT);
			continue;
		}

		if((ret >= 0 && map[ret] < MAX_SHARES) || addsmbBtn.GetState() == STATE_CLICKED)
		{
			if(ret >= 0) netEditIndex = map[ret];
			else netEditIndex = -1;
			ChangeMenuNoHistory(MENU_SETTINGS_NETWORK_SMB);
		}
		else if((ret >= 0 && map[ret] >= MAX_SHARES) || addftpBtn.GetState() == STATE_CLICKED)
		{
			if(ret >= 0) netEditIndex = map[ret] - MAX_SHARES;
			else netEditIndex = -1;
			ChangeMenuNoHistory(MENU_SETTINGS_NETWORK_FTP);
		}

		if(backBtn.GetState() == STATE_CLICKED)
		{
			ChangeMenuNoHistory(MENU_SETTINGS);
		}
	}
	SettingsPlaceSave(MENU_SETTINGS_NETWORK, &optionBrowser);
	SuspendGui();
	mainWindow->Remove(&optionBrowser);
	mainWindow->Remove(&w);
	mainWindow->Remove(&titleTxt);
	mainWindow->Remove(&lastTxt);
}

void MenuSettingsNetworkSMB()
{
	int ret;
	int i = 0;
	bool firstRun = true;
	OptionList options;
	char shareName[100];
	bool ip_failed = false; //try to use disp name for IP lookup

	snprintf(options.name[i++], sizeof(options.name[0]), "Display Name");
	snprintf(options.name[i++], sizeof(options.name[0]), "Share IP");
	snprintf(options.name[i++], sizeof(options.name[0]), "Share Name");
	snprintf(options.name[i++], sizeof(options.name[0]), "Username");
	snprintf(options.name[i++], sizeof(options.name[0]), "Password");

	options.length = i;
	
	for(i=0; i < options.length; i++)
	{
		options.value[i][0] = 0;
		options.icon[i] = 0;
	}
	
	if(netEditIndex < 0)
		snprintf(shareName, sizeof(shareName), "New Share");
	else if(WiiSettings.smbConf[netEditIndex].displayname[0] != 0)
		snprintf(shareName, sizeof(shareName), "%s", WiiSettings.smbConf[netEditIndex].displayname);
	else
		snprintf(shareName, sizeof(shareName), "%s", WiiSettings.smbConf[netEditIndex].share);

	// the drafts: "Settings › Network › name" as the other settings, the
	// path lighter (menu_settings.cpp)
	char title[100];
	snprintf(title, sizeof(title), "%s \xe2\x80\xba %s \xe2\x80\xba ", gettext("Settings"), gettext("Network"));
	GuiText titleTxt(title, LOOK_PATH, look.text2);
	titleTxt.SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
	titleTxt.SetPosition(LOOK_MARGIN, LOOK_NAV_Y + 20 - screenheight / 2);
	GuiText lastTxt(shareName, LOOK_PATH, look.text);
	lastTxt.SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
	lastTxt.SetPosition(LOOK_MARGIN + titleTxt.GetTextWidth(), LOOK_NAV_Y + 20 - screenheight / 2);
	lastTxt.SetMaxWidth(screenwidth - 2 * LOOK_MARGIN - titleTxt.GetTextWidth());


	LookBackBar backBtn("Go back"); // drawn, new look (docs/LOOK.md)
	backBtn.SetTrigger(trigA);
	backBtn.SetTrigger(trigB);
	
	GuiText deleteBtnTxt("Delete", 20, look.text);
	LookBox deleteBtnImg(LOOK_BTN_W, LOOK_BTN_H, look.button, LOOK_BTN_H / 2); deleteBtnImg.SetRing(look.buttonRing, 2); // the drafts: the colour of the chosen row, a light ring
	LookBox deleteBtnImgOver(LOOK_BTN_W, LOOK_BTN_H, look.button, LOOK_BTN_H / 2); deleteBtnImgOver.SetRing(look.buttonRing, 4); // pointed at: a thicker ring
	GuiButton deleteBtn(LOOK_BTN_W, LOOK_BTN_H);
	deleteBtn.SetAlignment(ALIGN_CENTRE, ALIGN_BOTTOM);
	deleteBtn.SetPosition(0, -90);
	deleteBtn.SetLabel(&deleteBtnTxt);
	deleteBtn.SetImage(&deleteBtnImg);
	deleteBtn.SetImageOver(&deleteBtnImgOver);
	deleteBtn.SetTrigger(trigA);
	deleteBtn.SetEffectGrow();

	GuiOptionBrowser optionBrowser(screenwidth, 6, &options);
	optionBrowser.SetPosition(0, LOOK_LIST_TOP);
	optionBrowser.SetAlignment(ALIGN_LEFT, ALIGN_TOP);

	SuspendGui();
	GuiWindow w(screenwidth, screenheight);
	w.Append(&backBtn);

	if(netEditIndex < 0)
	{
		// find a share to put the data into
		for(i=0; i < MAX_SHARES; i++)
		{
			if(WiiSettings.smbConf[i].share[0] == 0)
			{
				netEditIndex = i;
				break;
			}
		}
	}
	else
	{
		w.Append(&deleteBtn);
	}
	
	mainWindow->Append(&optionBrowser);
	mainWindow->Append(&w);
	mainWindow->Append(&titleTxt);
	mainWindow->Append(&lastTxt);
	ResumeGui();

	while(menuCurrent == MENU_SETTINGS_NETWORK_SMB && !guiShutdown)
	{
		usleep(THREAD_SLEEP);

		ret = optionBrowser.GetClickedOption();

		switch (ret)
		{
			case 0:
				OnScreenKeyboard(WiiSettings.smbConf[netEditIndex].displayname, 40);
				break;

			case 1:
				if(WiiSettings.smbConf[netEditIndex].displayname[0] != 0 && wiiIP[0] != 0)
				{
					u32 useDisp = getipbyname(WiiSettings.smbConf[netEditIndex].displayname);
					u8 oct1 = useDisp >> 24;
					u8 oct2 = useDisp >> 16;
					u8 oct3 = useDisp >> 8;
					u8 oct4 = useDisp;
					//printf("DEV IP: 0x%X,,", useDisp);
					
					if(oct1 == 0 && oct2 == 0 && oct3 == 0 && oct4 == 0) {
						ip_failed = true;
						WiiSettings.smbConf[netEditIndex].ip[0] = 0;
					}
					
					char dispIP[16] = {0};
					snprintf(dispIP, sizeof(dispIP), "%d.%d.%d.%d", oct1, oct2, oct3, oct4);
					
					strcpy(WiiSettings.smbConf[netEditIndex].ip, dispIP);
				}
				//if getting the IP from display name failed, IP will be 0.0.0.
				if(WiiSettings.smbConf[netEditIndex].ip[0] == 0 || ip_failed)
				{
					// pre-populate IP
					if(wiiIP[0] != 0)
					{
						strcpy(WiiSettings.smbConf[netEditIndex].ip, wiiIP);
						char *dot = strrchr(WiiSettings.smbConf[netEditIndex].ip,'.');
						if (dot != NULL) *++dot = 0; // strip last octet
					}
				}

				OnScreenKeyboard(WiiSettings.smbConf[netEditIndex].ip, 80);
				break;

			case 2:
				OnScreenKeyboard(WiiSettings.smbConf[netEditIndex].share, 40);
				break;

			case 3:
				OnScreenKeyboard(WiiSettings.smbConf[netEditIndex].user, 20);
				break;

			case 4:
				char tmp[15] = { 0 };
				if(OnScreenKeyboard(tmp, 14))
					strcpy(WiiSettings.smbConf[netEditIndex].pwd, tmp);
				break;
		}

		if(ret >= 0 || firstRun)
		{
			firstRun = false;
			snprintf(options.value[0], 40, "%s", WiiSettings.smbConf[netEditIndex].displayname);
			snprintf(options.value[1], 40, "%s", WiiSettings.smbConf[netEditIndex].ip);
			snprintf(options.value[2], 40, "%s", WiiSettings.smbConf[netEditIndex].share);
			snprintf(options.value[3], 40, "%s", WiiSettings.smbConf[netEditIndex].user);
			snprintf(options.value[4], sizeof(options.value[0]), "********");
			optionBrowser.TriggerUpdate();
		}

		if(backBtn.GetState() == STATE_CLICKED)
		{
			ChangeMenuNoHistory(MENU_SETTINGS_NETWORK);
		}
		if(deleteBtn.GetState() == STATE_CLICKED)
		{
			deleteBtn.ResetState();
			if (WindowPrompt("Delete Share", gettext("Are you sure that you want to delete this share?"), "OK", "Cancel"))
			{
				WiiSettings.smbConf[netEditIndex].displayname[0] = 0;
				WiiSettings.smbConf[netEditIndex].ip[0] = 0;
				WiiSettings.smbConf[netEditIndex].share[0] = 0;
				WiiSettings.smbConf[netEditIndex].user[0] = 0;
				WiiSettings.smbConf[netEditIndex].pwd[0] = 0;
				ChangeMenuNoHistory(MENU_SETTINGS_NETWORK);
			}
		}
	}
	SuspendGui();
	mainWindow->Remove(&optionBrowser);
	mainWindow->Remove(&w);
	mainWindow->Remove(&titleTxt);
	mainWindow->Remove(&lastTxt);
	CloseShare(netEditIndex+1);
	// a changed network site is saved now, also with "only save on exit":
	// otherwise it was lost if the program did not get to a clean exit
	SaveSettings(SILENT);
}

static bool isnumeric(char *str)
{
	while(*str)
	{
		if(!isdigit(*str)) return false;
		str++;
	}
	return true;
}

void MenuSettingsNetworkFTP()
{
	int ret;
	int i = 0;
	bool firstRun = true;
	OptionList options;
	char siteName[100];

	snprintf(options.name[i++], sizeof(options.name[0]), "Display Name");
	snprintf(options.name[i++], sizeof(options.name[0]), "IP");
	snprintf(options.name[i++], sizeof(options.name[0]), "Folder");
	snprintf(options.name[i++], sizeof(options.name[0]), "Username");
	snprintf(options.name[i++], sizeof(options.name[0]), "Password");
	snprintf(options.name[i++], sizeof(options.name[0]), "Port");
	snprintf(options.name[i++], sizeof(options.name[0]), "Mode");

	options.length = i;
		
	for(i=0; i < options.length; i++)
	{
		options.value[i][0] = 0;
		options.icon[i] = 0;
	}

	if(netEditIndex < 0)
		snprintf(siteName, sizeof(siteName), "New Site");
	else if(WiiSettings.ftpConf[netEditIndex].displayname[0] != 0)
		snprintf(siteName, sizeof(siteName), "%s", WiiSettings.ftpConf[netEditIndex].displayname);
	else
		snprintf(siteName, 100, "%s@%s:%d/%s", 
		WiiSettings.ftpConf[netEditIndex].user, 
		WiiSettings.ftpConf[netEditIndex].ip,
		WiiSettings.ftpConf[netEditIndex].port,
		WiiSettings.ftpConf[netEditIndex].folder);

	// the drafts: "Settings › Network › name" as the other settings, the
	// path lighter (menu_settings.cpp)
	char title[100];
	snprintf(title, sizeof(title), "%s \xe2\x80\xba %s \xe2\x80\xba ", gettext("Settings"), gettext("Network"));
	GuiText titleTxt(title, LOOK_PATH, look.text2);
	titleTxt.SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
	titleTxt.SetPosition(LOOK_MARGIN, LOOK_NAV_Y + 20 - screenheight / 2);
	GuiText lastTxt(siteName, LOOK_PATH, look.text);
	lastTxt.SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
	lastTxt.SetPosition(LOOK_MARGIN + titleTxt.GetTextWidth(), LOOK_NAV_Y + 20 - screenheight / 2);
	lastTxt.SetMaxWidth(screenwidth - 2 * LOOK_MARGIN - titleTxt.GetTextWidth());


	LookBackBar backBtn("Go back"); // drawn, new look (docs/LOOK.md)
	backBtn.SetTrigger(trigA);
	backBtn.SetTrigger(trigB);
	
	GuiText deleteBtnTxt("Delete", 20, look.text);
	LookBox deleteBtnImg(LOOK_BTN_W, LOOK_BTN_H, look.button, LOOK_BTN_H / 2); deleteBtnImg.SetRing(look.buttonRing, 2); // the drafts: the colour of the chosen row, a light ring
	LookBox deleteBtnImgOver(LOOK_BTN_W, LOOK_BTN_H, look.button, LOOK_BTN_H / 2); deleteBtnImgOver.SetRing(look.buttonRing, 4); // pointed at: a thicker ring
	GuiButton deleteBtn(LOOK_BTN_W, LOOK_BTN_H);
	deleteBtn.SetAlignment(ALIGN_CENTRE, ALIGN_BOTTOM);
	deleteBtn.SetPosition(0, -90);
	deleteBtn.SetLabel(&deleteBtnTxt);
	deleteBtn.SetImage(&deleteBtnImg);
	deleteBtn.SetImageOver(&deleteBtnImgOver);
	deleteBtn.SetTrigger(trigA);
	deleteBtn.SetEffectGrow();

	int size = 7;

	if(netEditIndex >= 0)
		size = 6;

	GuiOptionBrowser optionBrowser(screenwidth, size, &options);
	optionBrowser.SetPosition(0, LOOK_LIST_TOP);
	optionBrowser.SetAlignment(ALIGN_LEFT, ALIGN_TOP);

	SuspendGui();
	GuiWindow w(screenwidth, screenheight);
	w.Append(&backBtn);
	
	if(netEditIndex < 0)
	{
		// find a site to put the data into
		for(i=0; i < MAX_SHARES; i++)
		{
			if(WiiSettings.ftpConf[i].ip[0] == 0)
			{
				netEditIndex = i;
				break;
			}
		}
	}
	else
	{
		w.Append(&deleteBtn);
	}
	mainWindow->Append(&optionBrowser);
	mainWindow->Append(&w);
	mainWindow->Append(&titleTxt);
	mainWindow->Append(&lastTxt);
	ResumeGui();

	while(menuCurrent == MENU_SETTINGS_NETWORK_FTP && !guiShutdown)
	{
		usleep(THREAD_SLEEP);

		ret = optionBrowser.GetClickedOption();

		switch (ret)
		{
			case 0:
				OnScreenKeyboard(WiiSettings.ftpConf[netEditIndex].displayname, 40);
				break;
			case 1:
				OnScreenKeyboard(WiiSettings.ftpConf[netEditIndex].ip, 80);
				break;
			case 2:
				OnScreenKeyboard(WiiSettings.ftpConf[netEditIndex].folder, 80);
				break;
			case 3:
				OnScreenKeyboard(WiiSettings.ftpConf[netEditIndex].user, 20);
				break;
			case 4:
				char tmp[21];
				tmp[0] = 0;
				if(OnScreenKeyboard(tmp, 20))
					strcpy(WiiSettings.ftpConf[netEditIndex].pwd, tmp);
				break;
			case 5:
				char tmpPort[6];
				snprintf(tmpPort, sizeof(tmpPort), "%d", WiiSettings.ftpConf[netEditIndex].port);
				if(OnScreenKeypad(tmpPort, 5))
				{
					if(tmpPort[0] == 0)
						MessageShow(MSG_PORT_BLANK);
					else if(!isnumeric(tmpPort))
						MessageShow(MSG_PORT_NOT_NUMBER);
					else
					{
						int port = atoi(tmpPort);
						if(port < 4 || port > 49151)
							MessageShow(MSG_PORT_RANGE);
						else
							WiiSettings.ftpConf[netEditIndex].port = port;
					}
				}
				break;
			case 6: // active / passive data connections
				WiiSettings.ftpConf[netEditIndex].passive ^= 1;
				break;
		}

		if(ret >= 0 || firstRun)
		{
			firstRun = false;
			snprintf(options.value[0], 40, "%s", WiiSettings.ftpConf[netEditIndex].displayname);
			snprintf(options.value[1], 40, "%s", WiiSettings.ftpConf[netEditIndex].ip);
			snprintf(options.value[2], 40, "%s", WiiSettings.ftpConf[netEditIndex].folder);
			// fix320: empty is an anonymous site, and it says so
			if(WiiSettings.ftpConf[netEditIndex].user[0])
				snprintf(options.value[3], 40, "%s", WiiSettings.ftpConf[netEditIndex].user);
			else
				snprintf(options.value[3], 40, "%s", gettext("Anonymous"));
			snprintf(options.value[4], sizeof(options.value[0]), "********");
			snprintf(options.value[5], sizeof(options.value[0]), "%d", WiiSettings.ftpConf[netEditIndex].port);
			snprintf(options.value[6], sizeof(options.value[0]), "%s", WiiSettings.ftpConf[netEditIndex].passive ? "Passive" : "Active");
			optionBrowser.TriggerUpdate();
		}

		if(backBtn.GetState() == STATE_CLICKED)
		{
			ChangeMenuNoHistory(MENU_SETTINGS_NETWORK);
		}
		if(deleteBtn.GetState() == STATE_CLICKED)
		{
			deleteBtn.ResetState();
			if (WindowPrompt("Delete Site", gettext("Are you sure that you want to delete this site?"), "OK", "Cancel"))
			{
				WiiSettings.ftpConf[netEditIndex].displayname[0] = 0;
				WiiSettings.ftpConf[netEditIndex].ip[0] = 0;
				WiiSettings.ftpConf[netEditIndex].folder[0] = 0;
				WiiSettings.ftpConf[netEditIndex].user[0] = 0;
				WiiSettings.ftpConf[netEditIndex].pwd[0] = 0;
				WiiSettings.ftpConf[netEditIndex].port = 21;
				WiiSettings.ftpConf[netEditIndex].passive = 0;
				ChangeMenuNoHistory(MENU_SETTINGS_NETWORK);
			}
		}
	}
	SuspendGui();
	mainWindow->Remove(&optionBrowser);
	mainWindow->Remove(&w);
	mainWindow->Remove(&titleTxt);
	mainWindow->Remove(&lastTxt);
	CloseFTP(netEditIndex+1);
	SaveSettings(SILENT); // see the SMB site editor
}
