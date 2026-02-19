//
//  Mixer.app
// 
//  Copyright (c) 1998-2002 Per Liden
// 
//  This program is free software; you can redistribute it and/or modify
//  it under the terms of the GNU General Public License as published by
//  the Free Software Foundation; either version 2 of the License, or
//  (at your option) any later version.
//
//  This program is distributed in the hope that it will be useful,
//  but WITHOUT ANY WARRANTY; without even the implied warranty of
//  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
//  GNU General Public License for more details.
//
//  You should have received a copy of the GNU General Public License
//  along with this program; if not, write to the Free Software
//  Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, 
//  USA.
//

#include <X11/Xlib.h>
#include <sys/ioctl.h>
#include <iostream>
#include <fstream>
#include <cstdlib>
#include <cstring>
#include <csignal>
#include <fcntl.h>
#include <unistd.h>
#if defined(__OpenBSD__)
#include <poll.h>
#endif
#include "Xpm.h"
#include "Mixer.h"

#if defined(__OpenBSD__)
#include <sndio.h>
#elif defined(__Linux__)
#include <linux/soundcard.h>
#elif defined(__FreeBSD__)
#include <machine/soundcard.h>
#else
#include <sys/soundcard.h>
#endif

#include "pixmaps/main.xpm"
#include "pixmaps/button.xpm"
#include "pixmaps/mutebutton.xpm"
#include "pixmaps/redlight.xpm"

using namespace std;

static const int ButtonX[] = {6, 24, 42};
#if !defined(__OpenBSD__)
static const char* MixerDevices[] = { MIXERDEVICES };
#endif
#if defined(__OpenBSD__)
static const char* SourceNames[] = { "output", "input", "record", "master", "vol", "pcm", "cd", 0 };
#else
static const char* SourceNames[SOUND_MIXER_NRDEVICES] = SOUND_DEVICE_NAMES;
#endif

extern Mixer* app;

void catchBrokenPipe(int sig) 
{
   (void)sig;
   app->saveVolumeSettings();
   exit(0);
}

Mixer::~Mixer()
{
#if defined(__OpenBSD__)
   if (mSndioCtl) {
      sioctl_close(mSndioCtl);
      mSndioCtl = 0;
   }
#endif
}

Mixer::Mixer(int argc, char** argv) 
{
   XClassHint classHint;
   XSizeHints sizeHints;
   XWMHints   wmHints;
   Atom       deleteWindow;
   Xpm*       image;
   char*      displayName = NULL;

   mError = 0;
   mDisplay = 0;
   mRoot = 0;
   mAppWin = 0;
   mIconWin = 0;
   mButton[0] = 0;
   mButton[1] = 0;
   mButton[2] = 0;
   mInstanceName = INSTANCENAME;
#if defined(__OpenBSD__)
   mMixerDevice = SIO_DEVANY;
   mSndioCtl = 0;
   mVolumeSource[0] = 0;
   mVolumeSource[1] = 0;
   mVolumeSource[2] = 0;
   mSndioVolumeValid[0] = 0;
   mSndioVolumeValid[1] = 0;
   mSndioVolumeValid[2] = 0;
   mSndioVolumeScore[0] = -1;
   mSndioVolumeScore[1] = -1;
   mSndioVolumeScore[2] = -1;
   mSndioMuteValid[0] = 0;
   mSndioMuteValid[1] = 0;
   mSndioMuteValid[2] = 0;
   mSndioMuteScore[0] = -1;
   mSndioMuteScore[1] = -1;
   mSndioMuteScore[2] = -1;
#else
   mVolumeSource[0] = -1;
   mVolumeSource[1] = -1;
   mVolumeSource[2] = -1;
#endif
   mVolumeMute[0] = 0;
   mVolumeMute[1] = 0;
   mVolumeMute[2] = 0;
   mWheelButton = 1;
   mLabelText = 0;
   mSettingsFile = 0;

   // Parse command line
   if (argc>1) {
      for (int i=1; i<argc; i++) {
         // Display
         if (!strcmp(argv[i], "-d")) {
            checkArgument(argv, argc, i);
            displayName = argv[i+1];
            i++;
         }

         // Sound source
         else if (!strcmp(argv[i], "-1") || !strcmp(argv[i], "-2") || !strcmp(argv[i], "-3")) {
            checkArgument(argv, argc, i);
#if defined(__OpenBSD__)
            mVolumeSource[argv[i][1]-'1'] = argv[i+1];
#else
            for (int j=0; j<SOUND_MIXER_NRDEVICES; j++) {
               if (!strcasecmp(SourceNames[j], argv[i+1])) {
                  mVolumeSource[argv[i][1]-'1'] = j;
               }
            }

            if (mVolumeSource[argv[i][1]-'1'] == -1) {
               cerr << APPNAME << ": invalid sound source " << argv[i+1] << endl;
               tryHelp(argv[0]);
               exit(0);
            }
#endif
            i++;
         }

         // Wheel binding
         else if (!strcmp(argv[i], "-w")) {
            checkArgument(argv, argc, i);
            mWheelButton = atoi(argv[i+1]);

            if (mWheelButton < 1 || mWheelButton > 3) {
               cerr << APPNAME << ": invalid wheel binding, must be 1, 2 or 3, not " << argv[i+1] << endl;
               tryHelp(argv[0]);
               exit(0);
            }

            i++;
         }

         // Label text
         else if (!strcmp(argv[i], "-l")) {
            checkArgument(argv, argc, i);
            mLabelText = argv[i+1];
            i++;
         }

         // Load/Save settings (default file)
         else if (!strcmp(argv[i], "-s")) {
            char* home = getenv("HOME");
            if (home) {
               size_t settingsFileLen = strlen(home) + strlen(SETTINGS) + 1;
               mSettingsFile = new char[settingsFileLen];
               strlcpy(mSettingsFile, home, settingsFileLen);
               strlcat(mSettingsFile, SETTINGS, settingsFileLen);
            } else {
               cerr << APPNAME << ": $HOME not set, could not find saved settings" << endl;
            }
         }

         // Load/Save settings
         else if (!strcmp(argv[i], "-S")) {
            checkArgument(argv, argc, i);
            mSettingsFile = argv[i+1];
            i++;
         }

         // Mixer deice
         else if (!strcmp(argv[i], "-m")) {
            checkArgument(argv, argc, i);
            mMixerDevice = argv[i+1];
            i++;
         }

         // Instance name
         else if (!strcmp(argv[i], "-n")) {
            checkArgument(argv, argc, i);
            mInstanceName = argv[i+1];
            i++;
         }

         // Version
         else if (!strcmp(argv[i], "-v")) {
            cerr << APPNAME << " version " << VERSION << endl;
            exit(0);
         }

         // Help
         else if (!strcmp(argv[i], "-h") || !strcmp(argv[i], "--help")) {
            showHelp();
            exit(0);
         }

         // Unknown option
         else {
            cerr << APPNAME << ": invalid option '" << argv[i] << "'" << endl;
            tryHelp(argv[0]);
            exit(0);
         }
      }
   }

   // Set default if not specified in cmd-line
#if defined(__OpenBSD__)
   if (mVolumeSource[0] == 0) {
      mVolumeSource[0] = "output";
   }

   if (mVolumeSource[1] == 0) {
      mVolumeSource[1] = "input";
   }

   if (mVolumeSource[2] == 0) {
      mVolumeSource[2] = "output";
   }
#else
   if (mVolumeSource[0] == -1) {
      mVolumeSource[0] = SOUND_MIXER_VOLUME;
   }

   if (mVolumeSource[1] == -1) {
      mVolumeSource[1] = SOUND_MIXER_CD;
   }

   if (mVolumeSource[2] == -1) {
      mVolumeSource[2] = SOUND_MIXER_PCM;
   }
#endif

   findMixerDevice();

   // Open display
   if ((mDisplay = XOpenDisplay(displayName)) == NULL) {
      cerr << APPNAME << ": could not open display " << displayName << endl;
      exit(0);
   }
 
   // Get root window
   mRoot = RootWindow(mDisplay, DefaultScreen(mDisplay));

   // Create windows
   mAppWin = XCreateSimpleWindow(mDisplay, mRoot, 1, 1, 64, 64, 0, 0, 0);
   mIconWin = XCreateSimpleWindow(mDisplay, mAppWin, 0, 0, 64, 64, 0, 0, 0);

   // Set classhint
   classHint.res_name =  const_cast<char*>(mInstanceName);
   classHint.res_class = const_cast<char*>(CLASSNAME);
   XSetClassHint(mDisplay, mAppWin, &classHint);

   // Create delete atom
   deleteWindow = XInternAtom(mDisplay, "WM_DELETE_WINDOW", False);
   XSetWMProtocols(mDisplay, mAppWin, &deleteWindow, 1);
   XSetWMProtocols(mDisplay, mIconWin, &deleteWindow, 1);

   // Set windowname
   XStoreName(mDisplay, mAppWin, APPNAME);
   XSetIconName(mDisplay, mAppWin, APPNAME);

   // Set sizehints
   sizeHints.flags= USPosition;
   sizeHints.x = 0;
   sizeHints.y = 0;
   XSetWMNormalHints(mDisplay, mAppWin, &sizeHints);

   // Set wmhints
   wmHints.initial_state = WithdrawnState;
   wmHints.icon_window = mIconWin;
   wmHints.icon_x = 0;
   wmHints.icon_y = 0;
   wmHints.window_group = mAppWin;
   wmHints.flags = StateHint | IconWindowHint | IconPositionHint | WindowGroupHint;
   XSetWMHints(mDisplay, mAppWin, &wmHints);

   // Set command
   XSetCommand(mDisplay, mAppWin, argv, argc);

   // Set background image
   image = new Xpm(mDisplay, mRoot, main_xpm);
   if (mLabelText) {
      image->drawString(LABEL_X, LABEL_Y, mLabelText);
   }
   image->setWindowPixmapShaped(mIconWin);
   delete image;

   // Create buttons
   mButton[0] = XCreateSimpleWindow(mDisplay, mIconWin, ButtonX[0], BUTTON_MIN, 5, 5, 0, 0, 0);
   mButton[1] = XCreateSimpleWindow(mDisplay, mIconWin, ButtonX[1], BUTTON_MIN, 5, 5, 0, 0, 0);
   mButton[2] = XCreateSimpleWindow(mDisplay, mIconWin, ButtonX[2], BUTTON_MIN, 5, 5, 0, 0, 0);

   image = new Xpm(mDisplay, mRoot, button_xpm);
   image->setWindowPixmap(mButton[0]);
   image->setWindowPixmap(mButton[1]);
   image->setWindowPixmap(mButton[2]);
   delete image;

   XSelectInput(mDisplay, mButton[0], ButtonPressMask | ButtonReleaseMask | PointerMotionMask);
   XSelectInput(mDisplay, mButton[1], ButtonPressMask | ButtonReleaseMask | PointerMotionMask);
   XSelectInput(mDisplay, mButton[2], ButtonPressMask | ButtonReleaseMask | PointerMotionMask);
   XSelectInput(mDisplay, mIconWin, ButtonPressMask);

   XMapWindow(mDisplay, mButton[0]);
   XMapWindow(mDisplay, mButton[1]);
   XMapWindow(mDisplay, mButton[2]);

   XMapWindow(mDisplay, mIconWin);
   XMapWindow(mDisplay, mAppWin);
   XSync(mDisplay, False);

   // Catch broker pipe signal
   signal(SIGPIPE, catchBrokenPipe);

   // Check if error
   if (mError) {
      showErrorLed();
   } else {
      getVolume();
      loadVolumeSettings();
   }
}

void Mixer::tryHelp(const char* appname)
{
   cerr << "Try `" << appname << " --help' for more information" << endl;
}

void Mixer::showHelp() 
{
   cerr << APPNAME << " Copyright (c) 1998-2002 by Per Liden (per@fukt.bth.se)" << endl << endl
        << "options:" << endl
        << " -1 <source>     set sound source for control 1 (default is vol)" << endl
        << " -2 <source>     set sound source for control 2 (default is cd)" << endl
        << " -3 <source>     set sound source for control 3 (default is pcm)" << endl
        << " -w 1|2|3        bind a control button to the mouse wheel (default is 1)" << endl
        << " -l <text>       set label text" << endl
        << " -s              load/save volume settings using ~/GNUstep/Defaults/Mixer" << endl
        << " -S <file>       load/save volume settings using <file>" << endl
        << " -m <device>     set mixer device" << endl
        << " -n <name>       set client instance name" << endl
        << " -d <disp>       set display" << endl
        << " -v              print version and exit" << endl
        << " -h, --help      display this help and exit" << endl << endl
        << "sound sources:" << endl;
#if defined(__OpenBSD__)
   for (int i = 0; SourceNames[i]; i++) {
      cerr << " " << SourceNames[i];
      if (SourceNames[i + 1] == 0)
         cerr << "." << endl;
      else
         cerr << ",";
   }
#else
   for (int i = 0; i < SOUND_MIXER_NRDEVICES; i++) {
      cerr << " " << SourceNames[i];
      if (i > 0 && i % 10 == 0)
         cerr << "," << endl;
      else if (i == SOUND_MIXER_NRDEVICES - 1)
         cerr << "." << endl;
      else
         cerr << ",";
   }
#endif
}

void Mixer::checkArgument(char** argv, int argc, int index)
{
   if (argc-1 < index+1) {
      cerr << APPNAME << ": option '" << argv[index] << "' requires an argument" << endl;
      tryHelp(argv[0]);
      exit(0);
   }
}

void Mixer::showErrorLed() 
{
   Window led;
   Xpm*   image;

   led = XCreateSimpleWindow(mDisplay, mIconWin, LED_X, LED_Y, 3, 2, 0, 0, 0);

   // Set background image
   image = new Xpm(mDisplay, mRoot, redlight_xpm);
   image->setWindowPixmap(led);
   delete image;

   // Show window
   XMapWindow(mDisplay, led);
   mError = 1;
}

void Mixer::findMixerDevice()
{
#if defined(__OpenBSD__)
   if (mSndioCtl) {
      sioctl_close(mSndioCtl);
      mSndioCtl = 0;
   }

   mSndioCtl = sioctl_open(mMixerDevice, SIOCTL_READ | SIOCTL_WRITE, 0);
   if (mSndioCtl == 0) {
      cerr << APPNAME << ": unable to open sndio control device " << mMixerDevice << endl;
      mError = 1;
      return;
   }

   refreshSndioControls();
   if (mError) {
      return;
   }

   if (!sioctl_onval(mSndioCtl, onSndioVal, this)) {
      cerr << APPNAME << ": unable to monitor sndio control values on " << mMixerDevice << endl;
      mError = 1;
      return;
   }

   pumpSndioEvents(0);
#else
   for (int i = 0; MixerDevices[i]; i++) {
      mMixerDevice = MixerDevices[i];
      int fd = open(mMixerDevice, 0);
      if (fd != -1) {
         close(fd);
         return;
      }
   }

   cerr << APPNAME << ": unable to open mixer device, tried the following: ";
   for (int i = 0; MixerDevices[i]; i++)
      cerr << MixerDevices[i] << " ";
   cerr << endl;
#endif
}

#if defined(__OpenBSD__)
int Mixer::matchSndioControl(const struct sioctl_desc* desc, const char* source) const
{
   int score = 1;
   int wantsOutput = 0;
   int wantsInput = 0;

   if (source == 0 || source[0] == '\0') {
      return score;
   }

   if (!strcasecmp(source, "vol") || !strcasecmp(source, "master") || !strcasecmp(source, "output") || !strcasecmp(source, "pcm")) {
      wantsOutput = 1;
   }
   if (!strcasecmp(source, "cd") || !strcasecmp(source, "input") || !strcasecmp(source, "record")) {
      wantsInput = 1;
   }

   if (!strcasecmp(desc->group, source) || !strcasecmp(desc->node0.name, source) || !strcasecmp(desc->node1.name, source)) {
      score = 100;
   }

   if (wantsOutput) {
      if (!strcasecmp(desc->group, "output") || !strcasecmp(desc->node0.name, "output")) {
         score = score > 90 ? score : 90;
      }
      if (!strcasecmp(desc->node0.name, "master") || !strcasecmp(desc->node0.name, "spkr")) {
         score = score > 85 ? score : 85;
      }
   }

   if (wantsInput) {
      if (!strcasecmp(desc->group, "input") || !strcasecmp(desc->node0.name, "input") || !strcasecmp(desc->node0.name, "record")) {
         score = score > 90 ? score : 90;
      }
   }

   return score;
}

void Mixer::onSndioDesc(void* arg, struct sioctl_desc* desc, int val)
{
   Mixer* self = (Mixer*)arg;

   if (self == 0 || desc == 0 || desc->type == SIOCTL_NONE) {
      return;
   }

   if (desc->type != SIOCTL_NUM && desc->type != SIOCTL_VEC && desc->type != SIOCTL_SW) {
      return;
   }

   for (int i = 0; i < 3; i++) {
      int score = self->matchSndioControl(desc, self->mVolumeSource[i]);
      if (strcmp(desc->func, "level") == 0 && score > self->mSndioVolumeScore[i]) {
         unsigned int maxVal;
         unsigned int boundedVal;

         self->mSndioVolumeScore[i] = score;
         self->mSndioVolumeAddr[i] = desc->addr;
         maxVal = desc->maxval ? desc->maxval : 1;
         self->mSndioVolumeMax[i] = maxVal;
         self->mSndioVolumeValid[i] = 1;

         boundedVal = (unsigned int)val;
         if (boundedVal > maxVal) {
            boundedVal = maxVal;
         }
         self->mVolume[i] = (int)((boundedVal * 100) / maxVal);
      }

      if (strcmp(desc->func, "mute") == 0 && score > self->mSndioMuteScore[i]) {
         self->mSndioMuteScore[i] = score;
         self->mSndioMuteAddr[i] = desc->addr;
         self->mSndioMuteValid[i] = 1;
         self->mVolumeMute[i] = val ? 1 : 0;
      }
   }
}

void Mixer::onSndioVal(void* arg, unsigned int addr, unsigned int val)
{
   Mixer* self = (Mixer*)arg;

   if (self == 0) {
      return;
   }

   for (int i = 0; i < 3; i++) {
      if (!self->mSndioVolumeValid[i]) {
         continue;
      }

      if (self->mSndioVolumeAddr[i] == addr) {
         unsigned int boundedVal = val;
         unsigned int maxVal = self->mSndioVolumeMax[i] ? self->mSndioVolumeMax[i] : 1;
         if (boundedVal > maxVal) {
            boundedVal = maxVal;
         }
         self->mVolume[i] = (int)((boundedVal * 100) / maxVal);
      }

      if (self->mSndioMuteValid[i] && self->mSndioMuteAddr[i] == addr) {
         int muteState = val ? 1 : 0;
         if (self->mVolumeMute[i] != muteState) {
            self->mVolumeMute[i] = muteState;
            self->setMuteIndicator(i);
         }
      }
   }
}

void Mixer::pumpSndioEvents(int timeoutMs)
{
   int nfds;
   struct pollfd pfd[8];

   if (mSndioCtl == 0) {
      mError = 1;
      return;
   }

   nfds = sioctl_pollfd(mSndioCtl, pfd, POLLIN);
   if (nfds <= 0) {
      return;
   }

   if (poll(pfd, (nfds_t)nfds, timeoutMs) < 0) {
      mError = 1;
      return;
   }

   (void)sioctl_revents(mSndioCtl, pfd);

   if (sioctl_eof(mSndioCtl)) {
      mError = 1;
   }
}

void Mixer::refreshSndioControls()
{
   if (mSndioCtl == 0) {
      mError = 1;
      return;
   }

   for (int i = 0; i < 3; i++) {
      mSndioVolumeValid[i] = 0;
      mSndioVolumeScore[i] = -1;
      mSndioMuteValid[i] = 0;
      mSndioMuteScore[i] = -1;
   }

   if (!sioctl_ondesc(mSndioCtl, onSndioDesc, this)) {
      mError = 1;
      return;
   }

   for (int i = 0; i < 3; i++) {
      if (!mSndioVolumeValid[i]) {
         cerr << APPNAME << ": unable to map source '" << mVolumeSource[i] << "' to a sndio level control" << endl;
         mError = 1;
      }

      setMuteIndicator(i);
   }
}
#endif

void Mixer::loadVolumeSettings()
{
   if (mSettingsFile) {
      ifstream file(mSettingsFile);
      if (file) {
         // This could fail if the user has edited the file by hand and destroyed the structure
         char dummy[1024];
         file >> dummy; // {
         file >> dummy; // Volume1
         file >> dummy; // =
         file >> mVolumePos[0];
         file >> dummy; // ;

         file >> dummy; // Volume2
         file >> dummy; // =
         file >> mVolumePos[1];
         file >> dummy; // ;

         file >> dummy; // Volume3
         file >> dummy; // =
         file >> mVolumePos[2];

         file.close();
         setVolume(0, mVolumePos[0]);
         setVolume(1, mVolumePos[1]);
         setVolume(2, mVolumePos[2]);
      }
   }
}

void Mixer::saveVolumeSettings()
{
   if (mSettingsFile) {
      ofstream file(mSettingsFile);
      if (file) {
         // Files in ~/GNUstep/Defaults/ should follow the property list format
         file << "{" << endl 
              << "  Volume1 = " << mVolumePos[0] << ";" << endl
              << "  Volume2 = " << mVolumePos[1] << ";" << endl
              << "  Volume3 = " << mVolumePos[2] << ";" << endl
              << "}" << endl;
         file.close();
      } else {
         cerr << APPNAME << ": failed to save volume settings in " << mSettingsFile << endl;
      }
   }
}

void Mixer::getVolume() 
{
   static int lastVolume[3] = {1, 1, 1};
#if !defined(__OpenBSD__)
   int        fd;
#endif

   if (mError) {
      return;
   }

#if defined(__OpenBSD__)
   pumpSndioEvents(0);
   if (mError) {
      cerr << APPNAME << ": unable to read sndio control values from " << mMixerDevice << endl;
      showErrorLed();
      return;
   }
#else
   // Open device
   fd = open(mMixerDevice, 0);
   if (fd < 0) {
      showErrorLed();
      return;
   }

   // Read from device
   for (int i=0; i<3; i++) {
      if (ioctl(fd, MIXER_READ(mVolumeSource[i]), &mVolume[i]) < 0) {
         mError = 1;
      }

      mVolume[i] = mVolume[i] >> 8;
   }
#endif

   for (int i=0; i<3; i++) {
      if (lastVolume[i] != mVolume[i]) {
         int y;

         // Set button position
         if (mError) {
            y = BUTTON_MIN;
         } else {
            y = BUTTON_MIN - (mVolume[i] * (BUTTON_MIN - BUTTON_MAX)) / 100;
         }

         if (mVolumeMute[i] == 1) {
            if (y != BUTTON_MIN) {
               // Release mute if the volume was changed from another program
               mVolumePos[i] = y;  // Reset button position
               mute(i);		// Toggle mute
            } else {
               // Skip if muted
               continue;
            }
         }

         mVolumePos[i] = y;
         XMoveWindow(mDisplay, mButton[i], ButtonX[i], y);
         XFlush(mDisplay);
         lastVolume[i] = mVolume[i];
      }
   }

#if !defined(__OpenBSD__)
   // Close device
   close(fd);

   if (mError) {
      cerr << APPNAME << ": unable to read from " << mMixerDevice << endl;
      showErrorLed();
      return;
   }
#endif
}

void Mixer::setVolume(int button, int volume) 
{
#if !defined(__OpenBSD__)
   int fd;
#endif
   int volumePercent;

   if (mError) {
      return;
   }

#if !defined(__OpenBSD__)
   // Open device
   fd = open(mMixerDevice, 0);
#endif

   // Calculate volume
   volumePercent = 100 - (((volume - BUTTON_MAX) * 100) / (BUTTON_MIN - BUTTON_MAX));
   mVolume[button] = volumePercent;
#if defined(__OpenBSD__)
   if (mSndioCtl == 0 || !mSndioVolumeValid[button]) {
      mError = 1;
      return;
   }

   if (!sioctl_setval(mSndioCtl,
                      mSndioVolumeAddr[button],
                      (unsigned int)((volumePercent * (int)mSndioVolumeMax[button]) / 100))) {
      mError = 1;
      cerr << APPNAME << ": unable to write to sndio control " << mMixerDevice << endl;
      showErrorLed();
   }
#else
   mVolume[button] |= mVolume[button] << 8;

   // Write to device
   ioctl(fd, MIXER_WRITE(mVolumeSource[button]), &mVolume[button]);

   // Close devicw
   close(fd);
#endif
}

void Mixer::mute(int button) 
{
   if (mVolumeMute[button] == 0) {
      // Mute
      mVolumeMute[button] = 1;
#if defined(__OpenBSD__)
      if (mSndioCtl && mSndioMuteValid[button]) {
         if (!sioctl_setval(mSndioCtl, mSndioMuteAddr[button], 1)) {
            mError = 1;
            showErrorLed();
         }
      } else
#endif
      {
         setVolume(button, BUTTON_MIN);
      }
   } else {
      // Restore volume
      mVolumeMute[button] = 0;
#if defined(__OpenBSD__)
      if (mSndioCtl && mSndioMuteValid[button]) {
         if (!sioctl_setval(mSndioCtl, mSndioMuteAddr[button], 0)) {
            mError = 1;
            showErrorLed();
         }
      } else
#endif
      {
         setVolume(button, mVolumePos[button]);
      }
   }

   setMuteIndicator(button);
}

void Mixer::setMuteIndicator(int button)
{
   Xpm* image;

   if (!mDisplay || mButton[button] == 0) {
      return;
   }

   if (mVolumeMute[button]) {
      image = new Xpm(mDisplay, mRoot, mutebutton_xpm);
   } else {
      image = new Xpm(mDisplay, mRoot, button_xpm);
   }

   image->setWindowPixmap(mButton[button]);
   delete image;

   XClearWindow(mDisplay, mButton[button]);
}

void Mixer::setButtonPosition(int button, int relativePosition) 
{
   int y;
    
   // Calc new button position
   y = mVolumePos[button] + relativePosition;

   if (y > BUTTON_MIN) {
      y = BUTTON_MIN;
   } else if (y < BUTTON_MAX) {
      y = BUTTON_MAX;
   }
    
   // Set button position and volume
   XMoveWindow(mDisplay, mButton[button], ButtonX[button], y);

   mVolumePos[button] = y;
    
   // Don't really set volume if muted
   if (mVolumeMute[button] == 0) {
      setVolume(button, y);
   }
}

void Mixer::run() 
{
   XEvent event;
   int    buttonDown = 0;
   int    buttonDownPosition = 0;

   // Start handling events
   while(1) {
      while(XPending(mDisplay) || buttonDown) {
         XNextEvent(mDisplay, &event);
	    
         switch(event.type) {
         case ButtonPress:
            if (event.xbutton.button == Button4 || event.xbutton.button == Button5) {
               // Wheel scroll
               setButtonPosition(mWheelButton - 1, event.xbutton.button == Button5? 3: -3);
            } else if (event.xbutton.button == Button1 && event.xbutton.window != mIconWin) {
               // Volume change
               buttonDown = 1;
               buttonDownPosition = event.xbutton.y;
            } else if (event.xbutton.button == Button3 && buttonDown == 0 && event.xbutton.window != mIconWin) {
               // Mute
               for (int i=0; i<3; i++) {
                  if (mButton[i] == event.xbutton.window) {
                     mute(i);
                     break;
                  }
               }
            }
            break;
		
         case ButtonRelease:
            if (event.xbutton.button == Button1) {
               buttonDown = 0;
            }
            break;
		
         case MotionNotify:
            if (buttonDown) {
               // Find button
               for (int i=0; i<3; i++) {
                  if (mButton[i] == event.xmotion.window) {
                     setButtonPosition(i, event.xmotion.y - buttonDownPosition);
                     break;
                  }
               }
            }
            break;
         }
      }

      // Idle for a moment
      usleep(50000);

      // Update volume status
      getVolume();
      XSync(mDisplay, False);
   }
}

