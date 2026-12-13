========================================================================
Overlay for Gamer for Streamlabs
Keyboard, mouse and gamepad input overlay for Streamlabs Desktop
========================================================================

* ABOUT
This app brings the "Overlay for Gamer" input overlay to Streamlabs Desktop.
It draws the overlay and hands it to Streamlabs Desktop through Spout2, which
passes pictures between programs on the same PC. It never uses the internet.

Requires: Windows 10 / 11 (64-bit) and Streamlabs Desktop
(If you use OBS Studio, please use the OBS Studio plugin instead.)

------------------------------------------------------------------------
* INSTALLING
------------------------------------------------------------------------
[Installer (recommended)]
1. Double-click "overlay-for-gamer-streamlabs-<version>-setup.exe".
   If "Windows protected your PC" appears, choose "More info", then
   "Run anyway". It appears because this small project has no code signature.
2. Follow the steps on screen.

To update, run the new setup.exe. Your settings are kept.
To uninstall, use Windows "Settings" > "Apps".

[Zip file]
Extract the zip and double-click "OverlayForGamerStreamlabs.exe" in the
extracted folder. Do not move the files inside that folder.

------------------------------------------------------------------------
* HOW TO USE
------------------------------------------------------------------------
1. Start this app.
2. In Streamlabs Desktop, choose "Add Source" and add "Spout2 capture".
   The overlay appears with the default settings.
3. Choose a skin, color and size in this app. Changes show at once, also in
   the preview inside the app (the checkerboard marks transparent areas).

Keep this app running while you stream. Minimizing it is fine. Closing it
stops the overlay. Settings are saved automatically.

[Input history (for fighting games)]
1. Open the "Input History" tab of this app and turn on
   "Send this input history to Streamlabs".
2. In Streamlabs Desktop, add a second "Spout2 capture" source.
3. In the settings of that source, set "Spout Senders" to
   "Overlay for Gamer - History".

[Language and theme]
The "App Settings" tab has the language (Japanese / English) and the theme
(light / dark). Both follow Windows at first. The language also changes the
words in the input history picture, such as "LP".

[Changing the size]
Use "Scale (%)" in this app instead of dragging the frame in Streamlabs.
The overlay then stays sharp at any size.

------------------------------------------------------------------------
* ADDING SKINS (BOUGHT OR SELF-MADE)
------------------------------------------------------------------------
All skins made for the OBS Studio version work here.

1. Choose "Open Skins Folder" in this app.
   (%APPDATA%\obs-studio\plugin_config\overlay-for-gamer\skins\)
2. Put the whole skin folder into the folder that opens.
3. Choose "Reload Skin". The skin appears in the "Skin" list.

The OBS Studio plugin uses the same folder, so skins you already use there
are in the list without doing anything.

------------------------------------------------------------------------
* TROUBLESHOOTING
------------------------------------------------------------------------
- Nothing appears in Streamlabs
  -> Check that this app says "Sending". On a PC with two graphics cards, set
     this app and Streamlabs Desktop to the same one in Windows "Settings" >
     "Display" > "Graphics".
- It does not react in a game that runs as administrator
  -> Right-click this app and choose "Run as administrator" as well.
- My antivirus shows a warning
  -> This can happen because the app reads keyboard and mouse input. It does
     not record or send your input. Only while "Debug Log" is on are the keys
     you press written to the log (off by default; see "App Settings" >
     "Open Settings and Log Folder").

------------------------------------------------------------------------
* SOURCE CODE AND LICENSE
------------------------------------------------------------------------
Source code of this app:
  https://github.com/Bansho0000/OverlayforGamer-Streamlabs_Release
Source code of the overlay itself (overlay-for-gamer.dll):
  https://github.com/Bansho0000/OverlayforGamer_Release

GNU General Public License v2.0 or later (LICENSE.txt).
For the licenses and source code of the other included software, see
THIRD-PARTY.txt in the licenses folder.

Streamlabs and OBS Studio are trademarks of their respective owners. This app
is a personal project and is not affiliated with them.
