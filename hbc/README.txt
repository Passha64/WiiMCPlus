WiiMC+ 1.0.0 - media player for the Nintendo Wii (based on WiiMC 3.1.0)
=======================================================================

WiiMC+ is based on WiiMC 3.1.0 (version 3.1 by Passha64, made with the help
of artificial intelligence), which is based on WiiMC by Tantric and rodries,
and on WiiMC-SS by Diego A.

Installation
------------
Copy the "apps" folder to the root of your SD card or USB drive and start
WiiMC+ from the Homebrew Channel. WiiMC+ lives in apps/wiimcplus, so it can
stay next to an old WiiMC in apps/wiimc.

The first time it starts, if it finds apps/wiimc on the same device, WiiMC+
copies onlinemedia.xml and the lists folder from it to apps/wiimcplus.

To start WiiMC+ from the Wii Menu, install the WiiMC+ channel with the
"WiiMC+ Channel Installer". An old WiiMC channel can stay: it keeps opening
the old WiiMC in apps/wiimc.

Controls, radios and TV channels
--------------------------------
The user guide is in this folder: WiiMCPlus-Guide-EN.pdf (English),
WiiMCPlus-Guida-IT.pdf (Italian), WiiMCPlus-Guia-ES.pdf (Spanish).

Support
-------
WiiMC+ is free. To support me or buy me a coffee:
https://www.patreon.com/cw/Passha64
News, questions and bug reports: https://www.reddit.com/user/Passha64/

Notes
-----
* Some lists contain YouTube links. They go through third-party services
  (for example RiiTube), not through WiiMC+: if one stops working, the
  service is the cause.
* DVD playback is untested. It needs the Hollywood registers open, so start
  WiiMC+ from the WiiMC+ channel or from its Homebrew Channel entry.

Files you can edit (in apps/wiimcplus)
--------------------------------------
settings.default.xml
    Starting settings. WiiMC+ reads it only on the first start, when
    settings.xml doesn't exist yet. settings.xml is saved when you leave a
    settings screen where you changed something, and on exit.
    You can add your SMB / FTP shares here before the first start.
    To go back to these settings, delete settings.xml.

onlinemedia.default.xml
    Starting list for the "Online Media" area. On the first start it is
    copied to onlinemedia.xml: edit onlinemedia.xml. Delete it to get the
    starting list back.

Updating WiiMC+ never overwrites settings.xml or onlinemedia.xml.

fonts/ (cyr.ttf, jp.ttf, cjk.ttf)
    Fonts for Cyrillic (cyr: the Russian, Ukrainian and Bulgarian menu and
    names), Japanese (jp) and Japanese, Chinese and Korean (cjk) names and
    titles, and for the Japanese menu (Exo 2 and Noto Sans CJK, SIL Open
    Font License, fonts/LICENSE-fonts.txt). WiiMC+ loads the smallest one
    that is needed, only when something on screen needs it. Without them
    those characters are not shown.

cacert.pem
    Certificates of the authorities that vouch for https sites (Mozilla's
    list, LICENSE-cacert.txt). Read at the first https connection. Without
    it https still works, but no site can be checked. To update it, replace
    it with a newer cacert.pem (for example from curl.se/ca/cacert.pem).
    Settings - Online Media and Radio - Check Certificates (advanced):
    Off (default) opens a site whose certificate is not valid anyway, On
    refuses it.

Licenses
--------
WiiMC+ is free software under the GNU General Public License version 3
(LICENSE.txt). It includes MPlayer and FFmpeg (GPL) and, for SMB2/SMB3,
libsmb2 by Ronnie Sahlberg (GNU LGPL 2.1, LICENSE-libsmb2.txt) and, for
https, Mbed TLS (Apache License 2.0, LICENSE-mbedtls.txt).
