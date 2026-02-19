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

#ifndef _MIXER_H_
#define _MIXER_H_

#include <X11/Xlib.h>
#if defined(__OpenBSD__)
#include <sndio.h>
#include <poll.h>
#endif

#define APPNAME		"Mixer.app"
#define VERSION		"1.8.0"
#define INSTANCENAME	"mixer_app"
#define CLASSNAME	"Mixer_app"
#define MIXERDEVICES	"/dev/sound/mixer", "/dev/sound/mixer1", "/dev/mixer", 0
#define SETTINGS        "/GNUstep/Defaults/Mixer"

#define LABEL_X		4
#define LABEL_Y		54
#define LABEL_FONT	"-*-helvetica-medium-r-*-*-8-*-*-*-*-*-*-*"

#define LED_X		57
#define LED_Y		59
#define BUTTON_MIN	45
#define BUTTON_MAX	6

class Mixer 
{
public:
   Mixer(int argc, char** argv);
   ~Mixer();
   void run();
   void saveVolumeSettings();

private:
   void tryHelp(const char* appname);
   void showHelp();
   void checkArgument(char** argv, int argc, int index);
   void showErrorLed();
   void findMixerDevice();
   void getVolume();
   void setVolume(int button, int volume);
   void mute(int button);
   void setMuteIndicator(int button);
   void setButtonPosition(int button, int relativePosition);
   void loadVolumeSettings();
#if defined(__OpenBSD__)
   void refreshSndioControls();
   void pumpSndioEvents(int timeoutMs);
   int matchSndioControl(const struct sioctl_desc* desc, const char* source) const;
   static void onSndioDesc(void* arg, struct sioctl_desc* desc, int val);
   static void onSndioVal(void* arg, unsigned int addr, unsigned int val);
#endif

   Display* mDisplay;
   Window   mRoot;
   Window   mAppWin;
   Window   mIconWin;
   Window   mButton[3];
   const char* mMixerDevice;
   const char* mInstanceName;
   const char* mLabelText;
   char*    mSettingsFile;
   int      mError;
#if defined(__OpenBSD__)
   const char* mVolumeSource[3];
   struct sioctl_hdl* mSndioCtl;
   unsigned int mSndioVolumeAddr[3];
   unsigned int mSndioVolumeMax[3];
   int      mSndioVolumeValid[3];
   int      mSndioVolumeScore[3];
   unsigned int mSndioMuteAddr[3];
   int      mSndioMuteValid[3];
   int      mSndioMuteScore[3];
#else
   int      mVolumeSource[3];
#endif
   int      mVolume[3];
   int      mVolumePos[3];
   int      mVolumeMute[3];
   int      mWheelButton;
};

#endif
