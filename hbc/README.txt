WiiMC+ 1.1.2 - media player for the Nintendo Wii (based on WiiMC 3.1.0)
=======================================================================

WiiMC+ is made by Passha64 with the help of artificial intelligence. It is
based on WiiMC 3.1.0 by Tantric and rodries, and on WiiMC-SS by Diego A.

WiiMC+ is not related to the older "WIIMC+ Enhancement Pack" by cadbusca.

Installation
------------
Copy the "apps" folder to the root of your SD card or USB drive and start
WiiMC+ from the Homebrew Channel.

Updating: copy the new "apps" folder over the old one. On a Mac, hold the
Option key (⌥) while dragging and choose "Merge": "Replace" would delete
your settings, lists and resume points. WiiMC+ lives in apps/wiimcplus, so it can
stay next to an old WiiMC in apps/wiimc.

The first time it starts, if it finds apps/wiimc on the same device, WiiMC+
copies the lists folder from it to apps/wiimcplus. To keep the Online Media
list of the old WiiMC, copy its onlinemedia.xml to apps/wiimcplus yourself.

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
* USB network adapter together with a hard disk powered only by USB: not
  supported when both are plugged in at start-up. The Wii's USB ports cannot
  power both: black screen after the channel's "Loading", or network and
  disk that do not work. Plug the hard disk in after WiiMC+ has started (it
  is found within a few seconds), or power it from a powered USB hub or its
  own power supply. USB sticks use little power and are fine. Wi-Fi works
  too, but the cable is much steadier.
* Black screen or problems with the theme? Hold B on the start screen:
  WiiMC+ goes back to the default theme and to the Wii's own video mode
  (576p off), and keeps them.
* If WiiMC+ ever stays black while starting, send boot_log_prev.txt from
  apps/wiimcplus (and wiimc_error_log.txt): it shows where it stopped.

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

lists/
    Your radio and TV lists (.m3u, .m3u8, .pls): they appear in Online
    Media > My Lists. A list of anime and video game radios is included.

themes/
    Themes on the SD card or USB drive, chosen in Settings > Look > Theme.
    The WiiMC Classic theme (the pictures of the old WiiMC) is included.

fonts/ (cyr.ttf, jp.ttf, cjk.ttf)
    Fonts for Cyrillic (cyr: the Russian, Ukrainian and Bulgarian menu and
    names), Japanese (jp) and Japanese, Chinese and Korean (cjk) names and
    titles, and for the Japanese menu (Exo 2 and Noto Sans CJK, SIL Open
    Font License, fonts/LICENSE-fonts.txt). WiiMC+ loads the smallest one
    that is needed, only when something on screen needs it. Without them
    those characters are not shown.

fonts/subtitles/
    Fonts for the subtitles, one for each alphabet (Latin, Cyrillic, Greek,
    Japanese, Simplified and Traditional Chinese, Korean, and a monospaced
    one for closed captions; Noto, SIL Open Font License). Read from the
    card only for the letters that are needed.

cacert.pem
    Certificates of the authorities that vouch for https sites (Mozilla's
    list, LICENSE-cacert.txt). Read at the first https connection. Without
    it https still works, but no site can be checked. To update it, replace
    it with a newer cacert.pem (for example from curl.se/ca/cacert.pem).
    Settings > Online Media and Radio > Check the Certificates: Off
    (default) opens a site whose certificate is not valid anyway, On
    refuses it.

Licenses
--------
WiiMC+ is free software under the GNU General Public License version 3
(LICENSE.txt). It includes MPlayer and FFmpeg (GPL) and, for SMB2/SMB3,
libsmb2 by Ronnie Sahlberg (GNU LGPL 2.1, LICENSE-libsmb2.txt) and, for
https, Mbed TLS (Apache License 2.0, LICENSE-mbedtls.txt).
