/****************************************************************************
 * WiiMC+ menu_calibrate.h
 * "Calibrate the TV": the questions in place of the old video items
 ***************************************************************************/
#ifndef _MENU_CALIBRATE_H_
#define _MENU_CALIBRATE_H_

enum { CAL_NEVER, CAL_DONE, CAL_CHANGED };

void CalibrateTV();        // the steps; the settings changed at the end
int CalibrationWiiNow();   // the Wii's setup now, in one number (calWii)
int CalibrationState();    // CAL_NEVER, CAL_DONE, CAL_CHANGED (another TV?)
void CalibrationLine(char *out, int len); // the strip at the top of Settings
void CalibrationTestPicture(bool bars);   // colour bars / test card, until A or B
void Choose576p();         // Settings > Screen > European Videos at 576p
bool Try576p();            // the 10 s test on the whole screen
// a change of the picture (GX and VI: Double Strike, Deflicker, width) made
// with the drawing of the menu stopped, never in the middle of a frame
void ScreenChange(void (*change)());

#endif
