========================================================================
Overlay for Gamer for Streamlabs
Keyboard, mouse and gamepad input overlay for Streamlabs Desktop
========================================================================

* ABOUT
This app brings the "Overlay for Gamer" input overlay to Streamlabs Desktop.
It draws the overlay and hands it to Streamlabs Desktop through Spout2, which
passes pictures between programs on the same PC.
The app uses the internet only to look for and download new versions. You can
turn that off (see "UPDATES AND INTERNET ACCESS").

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

You can update from inside the app (see "UPDATES AND INTERNET ACCESS").
To uninstall, use Windows "Settings" > "Apps".

[Zip file]
Extract the zip and double-click "OverlayForGamerStreamlabs.exe" in the
extracted folder. Do not move the files inside that folder.
Keep the folder in a place where you can write files, such as the desktop. In
"Program Files" and similar places the app cannot update itself.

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
* CUSTOM LAYOUT (PLACE KEYS AND BUTTONS FREELY)
------------------------------------------------------------------------
You can place the keys, mouse buttons and gamepad buttons of the overlay
wherever you like.

[Making a layout (web editor)]
Open this page in a browser. No sign-in or installation is needed.
  https://bansho0000.github.io/OverlayforGamer-LayoutEditor/
  - Add parts, drag them into place and save a .ofg.json file with "Export".
  - Everything stays in your browser: no file and no key press is sent
    anywhere.

[Using it in this app]
1. On the "Input Overlay" tab, set "Display" to "Custom (free layout)".
2. Choose "Browse..." next to "Load from file (.ofg.json)" and open the
   exported file.
   (You can also start from a ready-made layout with "Load template".)
3. "Style" (Standard or Liquid Glass) and "Colour" switch to the look chosen in
   the web editor. Change them if you like, then choose "OK" at the bottom right. "OK" keeps the changes, "Cancel" goes back to how the tab
   was when you opened it. Switching tabs or closing the app without either
   keeps the changes.

[Fine-tuning positions in the preview]
1. Turn on "Edit mode".
2. In the preview inside this app, click a part to select it and drag it.
   Where the settings mention the "Interact" window, this app uses the
   preview instead.
   Parts hidden under others or very small parts can be chosen in "Selected
   element (ID)" and moved with the X and Y numbers.
3. Turn edit mode off and choose "OK" to keep the changes.
   "OK" opens the settings anew, so you can export right away.
   Save the result with "Browse..." next to "Export as (.ofg.json)" to open it
   in the web editor again.

* The edit frames and the "editing" sign are sent to Streamlabs too, so they
  appear in your stream and recordings. Stop both before you edit.
* Change the size with "Scale (%)" (the positions in the file stay the same).

------------------------------------------------------------------------
* ADDING SKINS (BOUGHT OR SELF-MADE)
------------------------------------------------------------------------
All skins made for the OBS Studio version work here.

1. Choose "Open Skins Folder" in this app.
   (%APPDATA%\obs-studio\plugin_config\overlay-for-gamer\skins\)
2. Put the whole skin folder into the folder that opens.
3. Choose "Reload Skin". The skin appears in the "Design" and "Skin" lists.
   For a skin pack, choose its name in "Design"; "Skin" then lists its shapes.

The OBS Studio plugin uses the same folder, so skins you already use there
are in the list without doing anything.

------------------------------------------------------------------------
* UPDATES AND INTERNET ACCESS
------------------------------------------------------------------------
When the app starts, it asks GitHub, where it is published, whether there is a
new version. It uses the internet only for this check, when you choose "Check
for Updates Now", and to download a new version.

It does not send your key presses, mouse input or personal data. GitHub sees
the name and version of this app and your IP address (the number of your
connection, which every website you visit sees too).

[How to update]
1. If there is a new version, "Version ... is available" appears near the top
   of the window. Choose "Update".
2. After the download the app closes by itself and opens again as the new
   version. Your settings are kept.

While the app is closed, the overlay is gone from your stream. If you are
streaming, choose "Later" and update after the stream. The app tells you again
the next time it starts.

You can also download the new setup.exe and run it yourself. Close this app
first. Your settings are kept.

[Changing how it updates, or turning it off]
Choose one under "Auto Update" in the "App Settings" tab:

- Notify me (update on button click)
  -> The default. Nothing is downloaded or updated until you choose "Update".
- Download and update automatically
  -> If there is a new version when the app starts, the app downloads it right
     away and restarts. The overlay disappears for a moment, so start the app
     before you go live.
- Off (no internet access)
  -> No checks and no downloads. The app does not use the internet at all.

------------------------------------------------------------------------
* TROUBLESHOOTING
------------------------------------------------------------------------
- Nothing appears in Streamlabs
  -> Check that this app says "Sending". On a PC with two graphics cards, set
     this app and Streamlabs Desktop to the same one in Windows "Settings" >
     "Display" > "Graphics".
- It does not react in a game that runs as administrator
  -> Right-click this app and choose "Run as administrator" as well.
- Updating does not work
  -> Check your internet connection, then choose "Check for Updates Now" in the
     "App Settings" tab. If it still fails, download the new version here and
     install it as described under "INSTALLING":
     https://github.com/Bansho0000/OverlayforGamer-Streamlabs_Release/releases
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
